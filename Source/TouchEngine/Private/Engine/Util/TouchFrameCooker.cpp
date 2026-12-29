/* Shared Use License: This file is owned by Derivative Inc. (Derivative)
* and can only be used, and/or modified for use, in conjunction with
* Derivative's TouchDesigner software, and only if you are a licensee who has
* accepted Derivative's TouchDesigner license or assignment agreement
* (which also govern the use of this file). You may share or redistribute
* a modified version of this file provided the following conditions are met:
*
* 1. The shared file or redistribution must retain the information set out
* above and this list of conditions.
* 2. Derivative's name (Derivative Inc.) or its trademarks may not be used
* to endorse or promote products derived from this file without specific
* prior written permission from Derivative.
*/

#include "TouchFrameCooker.h"

#include "Logging.h"
#include "Engine/TEDebug.h"
#include "Engine/Util/CookFrameData.h"
#include "Engine/Util/TouchErrorLog.h"
#include "Engine/Util/TouchVariableManager.h"
#include "Rendering/TouchResourceProvider.h"
#include "Rendering/Importing/TouchTextureImporter.h"
#include "TouchEngine/TEInstance.h"
#include "TouchEngine/TEResult.h"
#include "Util/TouchEngineStatsGroup.h"
#include "Util/TouchHelpers.h"

namespace UE::TouchEngine
{
	FTouchFrameCooker::FTouchFrameCooker(TouchObject<TEInstance> InTouchEngineInstance, FTouchVariableManager& InVariableManager, FTouchResourceProvider& InResourceProvider)
	: TouchEngineInstance(MoveTemp(InTouchEngineInstance))
	, VariableManager(InVariableManager)
	, ResourceProvider(InResourceProvider)
	{
		check(this->TouchEngineInstance);
	}

	FTouchFrameCooker::~FTouchFrameCooker()
	{
		UE_LOG(LogTouchEngine, Verbose, TEXT("Shutting down ~FTouchFrameCooker"));
		
		// Set TouchEngineInstance to nullptr in case any of the callbacks triggers below cause a CookFrame_GameThread call
		TouchEngineInstance.set(nullptr);

		CancelCurrentAndNextCooks();
	}

	TFuture<FCookFrameResult> FTouchFrameCooker::CookFrame_GameThread(FCookFrameRequest&& CookFrameRequest, int32 InputBufferLimit)
	{
		check(IsInGameThread());

		const bool bIsInDestructor = TouchEngineInstance.get() == nullptr;
		if (bIsInDestructor)
		{
			return MakeFulfilledPromise<FCookFrameResult>(FCookFrameResult::FromCookFrameRequest(CookFrameRequest, ECookFrameResult::BadRequest, FrameLastUpdated)).GetFuture();
		}
		
		FPendingFrameCook PendingCook { MoveTemp(CookFrameRequest) };
		TFuture<FCookFrameResult> Future = PendingCook.PendingCookPromise.GetFuture().Next([WeakThis = AsWeak()](FCookFrameResult Result)
		{
			// Here we mark each input texture as not being used by the current cook so they can be reused
			if (TSharedPtr<FTouchFrameCooker> This = WeakThis.Pin())
			{
				FScopeLock Lock(&This->PendingFrameMutex);
				// Only for the cook in progress: queued cooks that are discarded or cancelled also end here, and must not release the textures
				// TouchEngine may still be reading for the cook in progress. Their own inputs were never sent, or were merged into the next cook.
				if (This->InProgressFrameCook && This->InProgressFrameCook->FrameData.FrameID == Result.FrameData.FrameID)
				{
					for (const TPair<FString, FTouchEngineDynamicVariableStruct>& Var : This->InProgressFrameCook->VariablesToSend)
					{
						const FTouchEngineDynamicVariableStruct& DynVar = Var.Value;
						if (DynVar.VarType != EVarType::Texture)
						{
							continue;
						}
						if (TSharedPtr<FExportedTouchTexture> Texture = DynVar.GetExportedTexture())
						{
							Texture->bIsUsedInCurrentCook = false;
						}
					}
					This->InProgressFrameCook->VariablesToSend.Reset();
				}
			}
			return Result;
		});

		{
			FScopeLock Lock(&PendingFrameMutex);
			EnqueueCookFrame(MoveTemp(PendingCook), InputBufferLimit);
			++NextFrameID; // We increase the next cook number as soon as we have enqueued the previous set of inputs.
			ExecuteNextPendingCookFrame_GameThread(Lock);
		}
		
		return  Future;
	}

	void FTouchFrameCooker::OnFrameFinishedCooking_AnyThread(TEResult Result, bool bInWasFrameDropped, double CookStartTime, double CookEndTime)
	{
		ECookFrameResult CookResult;
		switch (Result)
		{
		case TEResultSuccess: CookResult = ECookFrameResult::Success; break;
		case TEResultCancelled: CookResult = ECookFrameResult::Cancelled; break;
		default:
			const TESeverity Severity = TEResultGetSeverity(Result);
			CookResult = Severity == TESeverityError ? ECookFrameResult::InternalTouchEngineError : ECookFrameResult::Success; //todo: check with TD team
		}
		
		FScopeLock Lock(&PendingFrameMutex);
		if (!InProgressCookResult)
		{
			// The cook was already finished, for example by CancelCurrentFrame_GameThread before the frame was sent to TouchEngine
			UE_LOG(LogTouchEngine, Log, TEXT("[OnFrameFinishedCooking_AnyThread[%s]] No cook result is pending, the event (%s) is ignored"), *GetCurrentThreadStr(), *TEResultToString(Result));
			return;
		}
		
		{
			InProgressCookResult->bWasFrameDropped = bInWasFrameDropped && FrameLastUpdated > -1; // if it is the first frame, we cannot consider it dropped
			if (CookResult == ECookFrameResult::Success && !InProgressCookResult->bWasFrameDropped) // if the cook was successful and the frame not dropped, we update the FrameLastUpdated
			{
				FrameLastUpdated = InProgressCookResult->FrameData.FrameID;
			}
			InProgressCookResult->FrameLastUpdated = FrameLastUpdated; // Same as the other result paths: the last frame that cooked successfully
			if (InProgressCookResult->Result == ECookFrameResult::Count) // The default Value is Count, so if it has been changed, we keep the overriden value 
			{
				InProgressCookResult->Result = CookResult;
			}
			InProgressCookResult->TouchEngineInternalResult = Result;
			InProgressCookResult->TECookStartTime = CookStartTime;
			InProgressCookResult->TECookEndTime = CookEndTime;
		}
		
		// TouchEngine has finished this frame, whatever the result, so finish it here. Cancelling it instead (TEInstanceCancelFrame) fails
		// once nothing is cooking, and then no event ever finished the frame: every following cook waited behind it.
		FinishCurrentCookFrame_AnyThread();
		if (CookResult != ECookFrameResult::Success && CookResult != ECookFrameResult::Cancelled)
		{
			CancelPendingCooks();
		}
	}

	void FTouchFrameCooker::CancelCurrentAndNextCooks(ECookFrameResult CookFrameResult)
	{
		// Not under PendingFrameMutex: cancelling the current frame calls TouchEngine (see PendingFrameMutex)
		CancelCurrentFrame_GameThread(-1, CookFrameResult);
		CancelPendingCooks();
	}

	void FTouchFrameCooker::CancelPendingCooks()
	{
		FScopeLock Lock(&PendingFrameMutex);
		while (!PendingCookQueue.IsEmpty())
		{
			FPendingFrameCook NextFrameCook = PendingCookQueue.Pop();
			NextFrameCook.PendingCookPromise.SetValue(FCookFrameResult::FromCookFrameRequest(NextFrameCook, ECookFrameResult::Cancelled, FrameLastUpdated));
		}
	}

	bool FTouchFrameCooker::CancelCurrentFrame_GameThread(int64 FrameID, ECookFrameResult CookFrameResult)
	{
		TouchObject<TEInstance> InstanceToCancel;
		int64 CancelledFrameID;
		{
			FScopeLock Lock(&PendingFrameMutex);
			if (!InProgressFrameCook || (InProgressFrameCook->FrameData.FrameID != FrameID && FrameID >= 0))
			{
				return false;
			}
			CancelledFrameID = InProgressFrameCook->FrameData.FrameID;

			//if we still have a cook result, that means that we haven't set the promise yet, so we check if this is the frame we are supposed to cancel
			if (InProgressCookResult)
			{
				InProgressCookResult->Result = CookFrameResult; // We set the result we want which will not be overriden. It also stops a cook that was not sent yet from being sent.
			}

			// Without an instance (being destroyed), TouchEngine cannot cancel or finish the frame: finish it manually here
			if (!InProgressFrameCook->bWasJobSentToTouchEngine || !TouchEngineInstance)
			{
				const int64_t EngineTime = ceil((InProgressFrameCook->FrameTimeInSeconds - FirstFrameStartTime) * InProgressFrameCook->TimeScale);
				const int64 TimeScale = InProgressFrameCook->TimeScale;

				OnFrameFinishedCooking_AnyThread(TEResultCancelled, true, static_cast<double>(EngineTime) / TimeScale, static_cast<double>(EngineTime) / TimeScale);
				return true;
			}
			InstanceToCancel = TouchEngineInstance;
		}

		// Called without PendingFrameMutex (see its comment). The next cook cannot start meanwhile: it waits for the game thread to process
		// the result of this one, so the frame cancelled is this cook's frame.
		UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceCancelFrame(TEInstance: '%p') [Thread: '%s', CookingFrame '%lld']"),
			InstanceToCancel.get(),
			*GetCurrentThreadStr(),
			CancelledFrameID
		);
		const TEResult CancelResult = TEInstanceCancelFrame(InstanceToCancel); // OnFrameFinishedCooking_AnyThread can be called before it returns
		UE_CLOG(CancelResult != TEResultSuccess, LogTouchEngineTECalls, Warning, TEXT("...Called TEInstanceCancelFrame for frame %lld returned '%s'"), CancelledFrameID, *TEResultToString(CancelResult));
		if (CancelResult != TEResultSuccess)
		{
			FScopeLock Lock(&PendingFrameMutex);
			if (InProgressCookResult && InProgressFrameCook && InProgressFrameCook->FrameData.FrameID == CancelledFrameID && InProgressFrameCook->bIsStartingFrame)
			{
				// TEInstanceStartFrameAtTime has not returned yet, so TouchEngine has no frame to cancel: the cook sends the cancel once the frame has started.
				// If the frame has started in between, it is not cancelled, and completes with the result set above.
				InProgressFrameCook->bCancelOnceStarted = true;
			}
			// Otherwise TouchEngine has already finished the frame, and its TEEventFrameDidFinish (sent for every frame that started) is on its way.
			// It completes the cook with the result set above. Finishing the cook here instead would let that event complete the next cook,
			// which can start as soon as this one is finished.
		}

		return true;
	}

	bool FTouchFrameCooker::CheckIfCookTimedOut_GameThread(double CookTimeoutInSeconds, double FirstCookTimeoutInSeconds)
	{
		int64 FrameID;
		{
			FScopeLock Lock(&PendingFrameMutex);
			// Nothing to do without a cook, once TouchEngine has finished it, or if it was already cancelled and TouchEngine is still busy with it
			if (!InProgressFrameCook || !InProgressCookResult || InProgressCookResult->Result != ECookFrameResult::Count)
			{
				return false;
			}
			FrameID = InProgressFrameCook->FrameData.FrameID;
			if (FPlatformTime::Seconds() - InProgressFrameCook->JobStartTime < GetTimeoutOfCook(FrameID, CookTimeoutInSeconds, FirstCookTimeoutInSeconds))
			{
				return false;
			}
		}
		// Not under PendingFrameMutex: cancelling calls TouchEngine. CancelCurrentFrame_GameThread checks the frame again.
		CancelCurrentFrame_GameThread(FrameID, ECookFrameResult::TouchEngineCookTimeout);
		return true;
	}

	void FTouchFrameCooker::ProcessLinkTextureValueChanged_AnyThread(TEInstance* CallingInstance, const char* Identifier)
	{
		using namespace UE::TouchEngine;

		DECLARE_SCOPE_CYCLE_COUNTER(TEXT("  III.A [AT] ProcessLink"), STAT_TE_III_A, STATGROUP_TouchEngine);
		// Not under PendingFrameMutex (see its comment): the instance is the one TouchEngine is calling back, which is alive during the
		// callback, and the frame data is the copy kept for the callbacks
		if (!CallingInstance)
		{
			return;
		}
		TouchObject<TEInstance> Instance;
		Instance.set(CallingInstance);
		FTouchEngineInputFrameData FrameData;
		{
			FScopeLock Lock(&CookingFrameDataMutex);
			FrameData = CookingFrameData;
		}
		
		// Stash the state, we don't do any actual renderer work from this thread
		TouchObject<TETexture> Texture = nullptr;
		const TEResult Result = TEInstanceLinkGetTextureValue(Instance, Identifier, TELinkValueCurrent, Texture.take());
		if (Result != TEResultSuccess)
		{
			return;
		}

		// Do not create any more values until we've processed this one (better performance)
		TEInstanceLinkSetInterest(Instance, Identifier, TELinkInterestSubsequentValues);

		const FName ParamId(UTF8_TO_TCHAR(Identifier));
		VariableManager.AllocateLinkedTop(ParamId); // Avoid system querying this param from generating an output error

		const FTouchImportParameters LinkParams{ Instance, ParamId, Texture, FrameData };
		
		// below calls FTouchTextureImporter::ImportTexture_AnyThread for DX12
		const TSharedRef<FTouchFrameCooker> This = SharedThis(this);
		ResourceProvider.ImportTextureToUnrealEngine_AnyThread(LinkParams, This)
			.Next([ParamId, &VariableManager = VariableManager, FrameID = LinkParams.FrameData.FrameID](const FTouchTextureImportResult& TouchLinkResult)
			{
				// InProgressCookResult is not available anymore at that point
				UTexture2D* ExistingTextureToBePooled = nullptr;
				if (TouchLinkResult.ResultType == EImportResultType::Success)
				{
					UTexture2D* Texture = TouchLinkResult.ConvertedTextureObject.GetValue();
					UE_LOG(LogTouchEngine, Verbose, TEXT("[ImportTextureToUnrealEngine_AnyThread.Next[%s]] Calling `UpdateLinkedTOP` for Identifier `%s` for frame %lld"),
						*GetCurrentThreadStr(), *ParamId.ToString(), FrameID)
					ExistingTextureToBePooled = VariableManager.UpdateLinkedTOP(ParamId, Texture);
				}

				if (TouchLinkResult.PreviousTextureToBePooledPromise)
				{
					TouchLinkResult.PreviousTextureToBePooledPromise->SetValue(ExistingTextureToBePooled);
				}
			});
	}

	void FTouchFrameCooker::ResetTouchEngineInstance()
	{
		TouchObject<TEInstance> InstanceToRelease;
		{
			FScopeLock Lock(&PendingFrameMutex);
			InstanceToRelease = MoveTemp(TouchEngineInstance);
		}
		// Released outside the lock, as releasing the instance can send callbacks
	}

	void FTouchFrameCooker::EnqueueCookFrame(FPendingFrameCook&& CookRequest, int32 InputBufferLimit)
	{
		InputBufferLimit = FMath::Max(1, InputBufferLimit);
		UE_LOG(LogTouchEngine, Log, TEXT("[EnqueueCookFrame[%s]] Enqueuing Cook for frame %lld (%d cooks currently in the queue, InputBufferLimit is %d )"),
			*GetCurrentThreadStr(), CookRequest.FrameData.FrameID, PendingCookQueue.Num(), InputBufferLimit)
		
		// here we remove one more item than the buffer limit as we are going to add the given CookRequest
		while (!PendingCookQueue.IsEmpty() && PendingCookQueue.Num() >= InputBufferLimit)
		{
			FPendingFrameCook CookToCancel = PendingCookQueue.Pop();
			UE_LOG(LogTouchEngine, Log, TEXT("[EnqueueCookFrame[%s]]   Cancelling Cook for frame %lld (%d cooks currently in the queue, InputBufferLimit is %d )"),
				*GetCurrentThreadStr(), CookToCancel.FrameData.FrameID, PendingCookQueue.Num(), InputBufferLimit)

			// Before dropping the inputs, we are trying to merge them with the next set of inputs,
			// which will end up sending them to TE unless they are being set by the next set of inputs
			FPendingFrameCook& NextFutureCook = PendingCookQueue.IsEmpty() ? CookRequest : PendingCookQueue.Last();
			for (TPair<FString, FTouchEngineDynamicVariableStruct>& Variable : CookToCancel.VariablesToSend)
			{
				NextFutureCook.VariablesToSend.FindOrAdd(Variable.Key, MoveTemp(Variable.Value));
			}
			
			CookToCancel.PendingCookPromise.SetValue(FCookFrameResult::FromCookFrameRequest(CookToCancel, ECookFrameResult::InputsDiscarded, FrameLastUpdated));
		}
		
		PendingCookQueue.Insert(MoveTemp(CookRequest), 0); // We enqueue at the start so we can easily use Pop to get the last element
	}

	bool FTouchFrameCooker::ExecuteNextPendingCookFrame_GameThread()
	{
		FScopeLock Lock(&PendingFrameMutex);
		return ExecuteNextPendingCookFrame_GameThread(Lock);
	}

	bool FTouchFrameCooker::ExecuteNextPendingCookFrame_GameThread(FScopeLock& PendingFrameMutexLock)
	{
		if (InProgressFrameCook || PendingCookQueue.IsEmpty())
		{
			return false;
		}
		
		DECLARE_SCOPE_CYCLE_COUNTER(TEXT("  I.B [GT] Cook Frame"), STAT_TE_I_B, STATGROUP_TouchEngine);
		FPendingFrameCook CookRequest = PendingCookQueue.Pop();
		CookRequest.JobStartTime = FPlatformTime::Seconds(); // The time spent queued behind earlier cooks doesn't count towards the timeout

		UE_LOG(LogTouchEngine, Log, TEXT("  --------- [FTouchFrameCooker::ExecuteCurrentCookFrame[%s]] Executing the cook for the frame %lld [Requested during frame %lld, Queue: %d cooks waiting] ---------"),
		       *GetCurrentThreadStr(), CookRequest.FrameData.FrameID, GetNextFrameID() - 1, PendingCookQueue.Num())

		// 1. First, we prepare the inputs to send
		TPromise<bool> InputsSentPromise;
		TFuture<bool> InputsSentFuture = InputsSentPromise.GetFuture();
		// just a shared object that calls a promise when destroyed
		TSharedPtr<void> InputsSentTracker = MakeShareable<void>(nullptr, [InputsSentPromise = MoveTemp(InputsSentPromise)](auto) mutable
			{
				InputsSentPromise.SetValue(true);
			});
		{
			ResourceProvider.PrepareForNewCook(CookRequest.FrameData);
			UE_LOG(LogTouchEngine, Verbose, TEXT("[ExecuteCurrentCookFrame[%s]] Calling `VariablesToSend.SendInputs` for frame %lld"),
			       *GetCurrentThreadStr(), CookRequest.FrameData.FrameID)
			for (TPair<FString, FTouchEngineDynamicVariableStruct>& Variable : CookRequest.VariablesToSend)
			{
				// Some inputs like textures cannot be sent right away as they need to be sent from a different thread.
				Variable.Value.SendInput(VariableManager, CookRequest.FrameData)
					.Next([InputsSentTracker](bool bResult) // The task token will be auto deleted after this promise is done
					{
						return bResult;
					});
			}
		}

		InProgressCookResult.Reset();
		InProgressCookResult = FCookFrameResult();
		InProgressCookResult->FrameData = CookRequest.FrameData;

		InProgressFrameCook = MoveTemp(CookRequest);
		SetCookingFrameData(InProgressFrameCook->FrameData);

		InputsSentFuture.Next([WeakThis = AsWeak(), FrameData = InProgressCookResult->FrameData](auto) mutable // This can execute on AnyThread
		{
			UE_LOG(LogTouchEngine, Verbose, TEXT("[ExecuteCurrentCookFrame[%s]] InputsSentFuture.Next => Ready to Start Frame %lld"), *GetCurrentThreadStr(), FrameData.FrameID)
			TSharedPtr<FTouchFrameCooker> This = WeakThis.Pin();
			if (!This)
			{
				return;
			}
			This->ResourceProvider.FinalizeExportsToTouchEngine_AnyThread(FrameData);

			TEResult Result = static_cast<TEResult>(0);
			// A copy, used after the lock is released: the game thread can reset the cooker's instance meanwhile
			TouchObject<TEInstance> Instance;
			{
				FScopeLock Lock(&This->PendingFrameMutex);
				if (!This->InProgressFrameCook.IsSet() || This->InProgressFrameCook->FrameData.FrameID != FrameData.FrameID
					|| !This->InProgressCookResult.IsSet() || This->InProgressCookResult->Result != ECookFrameResult::Count) // if the cook was cancelled or we somehow started a different frame
				{
					return;
				}
				Instance = This->TouchEngineInstance;
				if (!Instance)
				{
					return;
				}
				This->InProgressFrameCook->JobStartTime = FPlatformTime::Seconds();
				This->InProgressFrameCook->bWasJobSentToTouchEngine = true;
				This->InProgressFrameCook->bIsStartingFrame = true;

				switch (This->TimeMode)
				{
				case TETimeInternal:
					{
						Lock.Unlock(); // This is unlocked before calling TEInstanceStartFrameAtTime in case for whatever reason it finishes cooking the frame instantly. That would cause a deadlock.

						UE_LOG(LogTouchEngineTECalls, Log, TEXT("==== Calling TEInstanceStartFrameAtTime(TEInstance: '%p', time_value: '%d',  time_scale '%d', discontinuity 'false') [Thread: '%s', TimeMode: 'TETimeInternal', CookingFrame '%lld']"),
							Instance.get(),
							0,
							0,
							*GetCurrentThreadStr(),
							FrameData.FrameID
						)
						Result = TEInstanceStartFrameAtTime(Instance, 0, 0, false);
						UE_CLOG(Result != TEResultSuccess, LogTouchEngine, Error, TEXT("TEInstanceStartFrameAtTime[%s] (TETimeInternal) for frame `%lld`:  Time: %d  TimeScale: %d => %s (`%hs`)"), *GetCurrentThreadStr(), FrameData.FrameID, 0, 0, *TEResultToString(Result), TEResultGetDescription(Result));
						break;
					}
				case TETimeExternal:
					{
						if (This->FirstFrameStartTime == -1)
						{
							This->FirstFrameStartTime = This->InProgressFrameCook->FrameTimeInSeconds;
						}
						const int64_t EngineTime = ceil((This->InProgressFrameCook->FrameTimeInSeconds - This->FirstFrameStartTime) * This->InProgressFrameCook->TimeScale);
						int64 TimeScale = This->InProgressFrameCook->TimeScale;
						Lock.Unlock(); // This is unlocked before calling TEInstanceStartFrameAtTime in case for whatever reason it finishes cooking the frame instantly. That would cause a deadlock.

						UE_LOG(LogTouchEngineTECalls, Log, TEXT("==== Calling TEInstanceStartFrameAtTime(TEInstance: '%p', time_value: '%lld',  time_scale '%lld', discontinuity 'false') [Thread: '%s', TimeMode: 'TETimeExternal', CookingFrame '%lld']"),
							Instance.get(),
							EngineTime,
							TimeScale,
							*GetCurrentThreadStr(),
							FrameData.FrameID
						)
						Result = TEInstanceStartFrameAtTime(Instance, EngineTime, TimeScale, false);
						UE_CLOG(Result != TEResultSuccess, LogTouchEngine, Error, TEXT("TEInstanceStartFrameAtTime[%s] (TETimeExternal) for frame `%lld`:  Time: %lld  TimeScale: %lld => %s (`%hs`)"), *GetCurrentThreadStr(), FrameData.FrameID, EngineTime, TimeScale, *TEResultToString(Result), TEResultGetDescription(Result));
						break;
					}
				default:
					This->InProgressFrameCook->bWasJobSentToTouchEngine = false;
					This->InProgressFrameCook->bIsStartingFrame = false;
				}
			}

			const bool bSuccess = Result == TEResultSuccess;
			bool bSendCancel = false;
			{
				FScopeLock Lock(&This->PendingFrameMutex);
				const bool bIsSameFrame = This->InProgressFrameCook.IsSet() && This->InProgressFrameCook->FrameData.FrameID == FrameData.FrameID;
				bool bCancelNow = false;
				if (bIsSameFrame)
				{
					This->InProgressFrameCook->bIsStartingFrame = false;
					bCancelNow = This->InProgressFrameCook->bCancelOnceStarted;
					This->InProgressFrameCook->bCancelOnceStarted = false;
				}

				if (!bSuccess) //if we are successful, FTouchEngine::TouchEventCallback_AnyThread will be called with the event TEEventFrameDidFinish, and OnFrameFinishedCooking_AnyThread will be called
				{
					if (bIsSameFrame && This->InProgressCookResult.IsSet()) // could have been cancelled meanwhile
					{
						This->InProgressCookResult->Result = ECookFrameResult::FailedToStartCook;
						This->FinishCurrentCookFrame_AnyThread();
					}
				}
				else if (bCancelNow && This->InProgressCookResult.IsSet())
				{
					bSendCancel = true;
				}
			}

			if (bSendCancel)
			{
				// A cancel arrived while the frame was starting. Sent without PendingFrameMutex (see its comment): the next cook cannot start before
				// the game thread has processed the result of this one. If TouchEngine has already finished the frame, its event completes the cook as usual.
				const TEResult CancelResult = TEInstanceCancelFrame(Instance);
				UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceCancelFrame(TEInstance: '%p') after the frame started [Thread: '%s', CookingFrame '%lld'] => '%s'"),
					Instance.get(),
					*GetCurrentThreadStr(),
					FrameData.FrameID,
					*TEResultToString(CancelResult)
				);
			}
		});
		
		// This is unlocked before calling TEInstanceStartFrameAtTime in case for whatever reason it finishes cooking the frame instantly. That would cause a deadlock.
		PendingFrameMutexLock.Unlock();
		InputsSentTracker = nullptr; // We can now call TEInstanceStartFrameAtTime if ready 

		return true;
	}

	void FTouchFrameCooker::FinishCurrentCookFrame_AnyThread()
	{
		FScopeLock Lock(&PendingFrameMutex);
		if (InProgressFrameCook.IsSet())
		{
			UE_LOG(LogTouchEngine, Log, TEXT(" === FinishCurrentCookFrame_AnyThread[%s] : =>  %s"), *GetCurrentThreadStr(), *UEnum::GetValueAsString(InProgressCookResult->Result))
			InProgressCookResult->OnReadyToStartNextCook = MakeShared<TPromise<void>>();
			InProgressCookResult->OnReadyToStartNextCook->GetFuture().Next([WeakThis = AsWeak(), FrameData = InProgressCookResult->FrameData]()
			{
				if (const TSharedPtr<FTouchFrameCooker> SharedThis = WeakThis.Pin())
				{
					FScopeLock Lock(&SharedThis->PendingFrameMutex);
					SharedThis->InProgressFrameCook.Reset();
					SharedThis->SetCookingFrameData(FTouchEngineInputFrameData());
					SharedThis->InProgressCookResult.Reset();
					SharedThis->ResourceProvider.GetTextureImporter().TexturePoolMaintenance(FrameData);
				}
			});
			FCookFrameResult CookResult = MoveTemp(InProgressCookResult.GetValue());
			InProgressCookResult.Reset(); // to be sure not to try to set it again if we cancel
			InProgressFrameCook->PendingCookPromise.SetValue(MoveTemp(CookResult));
		}
		else
		{
			InProgressFrameCook.Reset();
			SetCookingFrameData(FTouchEngineInputFrameData());
			InProgressCookResult.Reset();
		}
	}

	void FTouchFrameCooker::SetCookingFrameData(const FTouchEngineInputFrameData& FrameData)
	{
		FScopeLock Lock(&CookingFrameDataMutex);
		CookingFrameData = FrameData;
	}
}

