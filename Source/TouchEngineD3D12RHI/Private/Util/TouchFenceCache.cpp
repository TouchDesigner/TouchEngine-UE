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

#include "TouchFenceCache.h"

#include "Logging.h"
#include "Containers/Ticker.h"
#include "Engine/TEDebug.h"
#include "Tasks/Task.h"
#include "TouchEngine/TED3D.h"

namespace UE::TouchEngine::D3DX12
{
	DECLARE_DWORD_ACCUMULATOR_STAT(TEXT("FenceCache - No SharedFence"), STAT_TE_FenceCache_SharedFence, STATGROUP_TouchEngine)
	DECLARE_DWORD_ACCUMULATOR_STAT(TEXT("FenceCache - No OwnedFence"), STAT_TE_FenceCache_OwnedFence, STATGROUP_TouchEngine)
	
	FTouchFenceCache::FTouchFenceCache(ID3D12Device* Device)
		: Device(Device)
	{}

	FTouchFenceCache::~FTouchFenceCache()
	{
		{
			FScopeLock Lock(&SharedFencesMutex);
			for(TTuple<void*, FSharedFenceData>& FenceData : SharedFences)
			{
				// Fences that TouchEngine has not released yet must not call back into this destroyed object
				if (FenceData.Value.TouchFence)
				{
					TED3DSharedFenceSetCallback(FenceData.Value.TouchFence.get(), nullptr, nullptr);
					FenceData.Value.TouchFence.reset();
				}
			}
			SharedFences.Empty();
		}
		{
			FScopeLock Lock(&OwnedFencesMutex);
			for(const TTuple<void*, TSharedRef<FOwnedFenceData>>& OwnedFenceData : OwnedFences)
			{
				if (OwnedFenceData.Value->GetFenceData()->TouchFence)
				{
					TED3DSharedFenceSetCallback(OwnedFenceData.Value->GetFenceData()->TouchFence.get(), nullptr, nullptr);
					OwnedFenceData.Value->GetFenceData()->TouchFence.reset();
				}
			}
			OwnedFences.Empty();
		}
		{
			FScopeLock Lock(&ReadyForUsageMutex);
			TSharedPtr<FOwnedFenceData> OwnedFenceData;
			while (ReadyForUsage.Dequeue(OwnedFenceData))
			{
				if (OwnedFenceData && OwnedFenceData->GetFenceData()->TouchFence)
				{
					TED3DSharedFenceSetCallback(OwnedFenceData->GetFenceData()->TouchFence.get(), nullptr, nullptr);
					OwnedFenceData->GetFenceData()->TouchFence.reset();
				}
			}
		}
		SET_DWORD_STAT(STAT_TE_FenceCache_SharedFence, 0)
		SET_DWORD_STAT(STAT_TE_FenceCache_OwnedFence, 0)
	}

	FTouchFenceCache::TComPtr<ID3D12Fence> FTouchFenceCache::GetOrCreateSharedFence(const TouchObject<TESemaphore>& Semaphore)
	{
		if (!ensureMsgf(!bIsGettingDestroyed, TEXT("FTouchFenceCache::GetOrCreateSharedFence was called while the FTouchFenceCache was getting destroyed")))
		{
			return nullptr;
		}
		
		if (!Semaphore || TESemaphoreGetType(Semaphore) != TESemaphoreTypeD3DFence)
		{
			UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("[GetOrCreateSharedFence] TouchEngine gave a semaphore that is not a D3D fence (%p)"), Semaphore.get());
			return nullptr;
		}
		FScopeLock Lock(&SharedFencesMutex);
		
		const HANDLE Handle = TED3DSharedFenceGetHandle(static_cast<TED3DSharedFence*>(Semaphore.get()));
		if (const TComPtr<ID3D12Fence> Existing = GetSharedFence(Handle))
		{
			return Existing;
		}
		
		TComPtr<ID3D12Fence> Fence;
		const HRESULT Result = Device->OpenSharedHandle(Handle, IID_PPV_ARGS(&Fence));
		if (FAILED(Result))
		{
			return nullptr;
		}
		INC_DWORD_STAT(STAT_TE_FenceCache_SharedFence);
		
		TED3DSharedFenceSetCallback(static_cast<TED3DSharedFence*>(Semaphore.get()), SharedFenceCallback, this);
		TouchObject<TED3DSharedFence> FenceObject;
		FenceObject.set(static_cast<TED3DSharedFence*>(Semaphore.get()));
		SharedFences.Add(Handle, { Fence, FenceObject });
		return Fence;
	}

	FTouchFenceCache::TComPtr<ID3D12Fence> FTouchFenceCache::GetSharedFence(HANDLE Handle) const
	{
		if (!ensureMsgf(!bIsGettingDestroyed, TEXT("FTouchFenceCache::GetSharedFence was called while the FTouchFenceCache was getting destroyed")))
		{
			return nullptr;
		}

		FScopeLock Lock(&SharedFencesMutex);
		const FSharedFenceData* FenceData = SharedFences.Find(Handle);
		return FenceData && ensure(FenceData->NativeFence)
			? FenceData->NativeFence
			: TComPtr<ID3D12Fence>{ nullptr };
	}

	TSharedPtr<FTouchFenceCache::FFenceData> FTouchFenceCache::GetOrCreateOwnedFence_AnyThread(bool bForceNewFence)
	{
		if (!ensureMsgf(!bIsGettingDestroyed, TEXT("FTouchFenceCache::GetOrCreateOwnedFence_AnyThread was called while the FTouchFenceCache was getting destroyed")))
		{
			return nullptr;
		}

		TSharedPtr<FOwnedFenceData> OwnedData;
		{
			if (!bForceNewFence)
			{
				FScopeLock Lock(&ReadyForUsageMutex);
				ReadyForUsage.Dequeue(OwnedData);
			}
			if (OwnedData)
			{
				// Mark it as used by Unreal again, otherwise TouchEngine's next EndUse would put it back in the pool while it is still in use here
				OwnedData->MarkReused();
				// Never lower LastValue: a signal can still be queued above the completed value, and the next wait must be above it.
				// GetCompletedValue returns UINT64_MAX after a device removal, which the next +1 would wrap.
				const uint64 CompletedValue = OwnedData->GetFenceData()->NativeFence->GetCompletedValue();
				if (CompletedValue != TNumericLimits<uint64>::Max())
				{
					OwnedData->GetFenceData()->LastValue = FMath::Max(OwnedData->GetFenceData()->LastValue, CompletedValue);
				}
				UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("Reusing owned fence `%s` of inital value: `%llu` (GetCompletedValue returned: `%llu`)"),
					*OwnedData->GetFenceData()->DebugName, OwnedData->GetFenceData()->LastValue, OwnedData->GetFenceData()->NativeFence->GetCompletedValue());
			}
			else
			{
				OwnedData = CreateOwnedFence_AnyThread();
				if (!OwnedData)
				{
					UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("Failed to create a D3D12 fence to share with TouchEngine"));
					return nullptr;
				}
				UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("Creating new owned fence `%s` of inital value: `%llu` (GetCompletedValue returned: `%llu`)"),
					*OwnedData->GetFenceData()->DebugName, OwnedData->GetFenceData()->LastValue, OwnedData->GetFenceData()->NativeFence->GetCompletedValue());
			}
		}

		return MakeShareable<FFenceData>(&OwnedData->GetFenceData().Get(), [WeakThis = AsWeak(), OwnedData](FFenceData*)
		{
			// True only if this call is what made the fence free (TouchEngine's EndUse may arrive before or after this), so it is queued once
			if (OwnedData->ReleasedByUnreal())
			{
				const TSharedPtr<FTouchFenceCache> PinThis = WeakThis.Pin();
				if (PinThis)
				{
					FScopeLock Lock(&PinThis->ReadyForUsageMutex);
					PinThis->ReadyForUsage.Enqueue(OwnedData);
				}
			}
		});
	}

	TFuture<FTouchSuspendResult> FTouchFenceCache::ReleaseFences()
	{
		check(!bIsGettingDestroyed);
		bIsGettingDestroyed = true;
		// The Release events below can complete the future, whose continuations can drop the other references to this object
		const TSharedRef<FTouchFenceCache> KeepThisAlive = AsShared();
		
		TFuture<FTouchSuspendResult> Future;
		{
			FScopeLock Lock(&ReleaseFencesPromiseMutex);
			check(!ReleaseFencesPromise.IsSet());
			ReleaseFencesPromise.Emplace();
			Future = ReleaseFencesPromise->GetFuture();
		}

		// Now force the release of the fences from our side. Our references are moved out under the locks and released outside them,
		// because TouchEngine can send the Release events from inside TERelease, and the callbacks take these locks.
		TArray<TouchObject<TED3DSharedFence>> FencesToRelease;
		{
			FScopeLock Lock(&SharedFencesMutex);
			for (TTuple<HANDLE, FSharedFenceData>& FenceData : SharedFences)
			{
				FencesToRelease.Emplace(MoveTemp(FenceData.Value.TouchFence)); // the Release event removes the entry
			}
		}
		{
			FScopeLock Lock(&OwnedFencesMutex);
			for (const TTuple<void*, TSharedRef<FOwnedFenceData>>& OwnedFenceData : OwnedFences)
			{
				FencesToRelease.Emplace(MoveTemp(OwnedFenceData.Value->GetFenceData()->TouchFence));
			}
		}
		{
			// Every owned fence is also in OwnedFences, so its reference was taken above
			FScopeLock Lock(&ReadyForUsageMutex);
			ReadyForUsage.Empty();
		}
		FencesToRelease.Empty();

		// Complete now if every fence was already released, or if the Release events above were sent synchronously
		TryCompleteReleaseFences(true);
		
		// TouchEngine sends Release once it has dropped its own references, after the instance is gone. If an event never comes, do not
		// keep the resource provider alive forever. Our references to the fences are gone, so their callbacks cannot be cleared: on timeout,
		// TryCompleteReleaseFences keeps this object alive for them.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis = AsWeak()](float)
		{
			if (const TSharedPtr<FTouchFenceCache> This = WeakThis.Pin())
			{
				This->TryCompleteReleaseFences(false);
			}
			return false; // once
		}), ReleaseFencesTimeoutSeconds);
		
		return Future;
	}

	void FTouchFenceCache::TryCompleteReleaseFences(bool bOnlyIfAllReleased)
	{
		TOptional<TPromise<FTouchSuspendResult>> Promise;
		{
			FScopeLock Lock(&ReleaseFencesPromiseMutex);
			if (!ReleaseFencesPromise.IsSet())
			{
				return; // not releasing, or already completed
			}
			if (!AreAllFencesReleased(!bOnlyIfAllReleased))
			{
				if (bOnlyIfAllReleased)
				{
					return;
				}
				UE_LOG(LogTouchEngineD3D12RHI, Warning, TEXT("[FTouchFenceCache::ReleaseFences] TouchEngine did not release every fence within %.0f seconds: finishing the shutdown anyway. The fence cache is kept in memory, as TouchEngine can still call it."), ReleaseFencesTimeoutSeconds);
				KeepAliveForTouchEngineCallbacks = AsShared();
			}
			Promise = MoveTemp(ReleaseFencesPromise);
			ReleaseFencesPromise.Reset();
		}
		
		// Not inline: this can run inside a TouchEngine callback or inside ReleaseFences, and the continuations destroy the resource provider
		UE::Tasks::Launch(UE_SOURCE_LOCATION, [Promise = MoveTemp(*Promise)]() mutable
		{
			Promise.SetValue(FTouchSuspendResult{});
		});
	}

	TSharedPtr<FTouchFenceCache::FOwnedFenceData> FTouchFenceCache::CreateOwnedFence_AnyThread()
	{
		if (!ensureMsgf(!bIsGettingDestroyed, TEXT("FTouchFenceCache::CreateOwnedFence_AnyThread was called while the FTouchFenceCache was getting destroyed")))
		{
			return nullptr;
		}

		Microsoft::WRL::ComPtr<ID3D12Fence> FenceNative;
		constexpr uint64 InitialValue = 0;
		HRESULT ErrorResultCode = Device->CreateFence(InitialValue, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(&FenceNative));
		if (FAILED(ErrorResultCode))
		{
			return nullptr;
		}

		HANDLE SharedFenceHandle;
		ErrorResultCode = Device->CreateSharedHandle(FenceNative.Get(), nullptr, GENERIC_ALL, nullptr, &SharedFenceHandle);
		if (FAILED(ErrorResultCode))
		{
			return nullptr;
		}

		TouchObject<TED3DSharedFence> FenceTE;
		UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("About to create Fence %s  %p..."), *FString::Printf(TEXT("__fence_%llu"), LastCreatedID.load() + 1), SharedFenceHandle)
		FenceTE.take(TED3DSharedFenceCreate(SharedFenceHandle, OwnedFenceCallback, this));
		// TouchEngine duplicates the handle, so close it now
		CloseHandle(SharedFenceHandle);
		if (!FenceTE)
		{
			return nullptr;
		}
		
		INC_DWORD_STAT(STAT_TE_FenceCache_OwnedFence);
		const TSharedPtr<FFenceData> FenceData = MakeShared<FFenceData>(FSharedFenceData{ FenceNative , FenceTE });
		const TSharedRef<FOwnedFenceData> OwnedData = MakeShared<FOwnedFenceData>(FenceData.ToSharedRef());
		
		{
			HANDLE NewFenceHandle = TED3DSharedFenceGetHandle(FenceTE);
			FenceData->DebugName = FString::Printf(TEXT("__fence_%llu"), ++LastCreatedID);
			UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("Creating Fence %s   Old Handle: %p  New Handle: %p"), *FenceData->DebugName, SharedFenceHandle, NewFenceHandle)
			FScopeLock Lock(&OwnedFencesMutex);
			if (!ensure(!OwnedFences.Find(NewFenceHandle)))
			{
				UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("Fence '%s' Already exist for this handle: %p"), *OwnedFences.Find(NewFenceHandle)->Get().GetFenceData()->DebugName, SharedFenceHandle)
			}
			OwnedFences.Add(NewFenceHandle, OwnedData);
		}
		
		return OwnedData;
	}

	FTouchFenceCache::FOwnedFenceData::~FOwnedFenceData()
	{
		DEC_DWORD_STAT(STAT_TE_FenceCache_OwnedFence);
		if (FenceData->NativeFence)
		{
			UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("Releasing NativeFence '%s' with value completedvalue %lld, and LastValue %lld.  Usage: %s"),
				*FenceData->DebugName, FenceData->NativeFence->GetCompletedValue(), FenceData->LastValue, Usage ? *TEObjectEventToString(Usage.GetValue()) : TEXT("<not set>"))
			// Do not call NativeFence->Release() here: NativeFence is a ComPtr holding the only reference, and it releases it when FenceData is destroyed.
			// Releasing it here as well released the fence twice, the second time on a destroyed object.
		}
	}

	bool FTouchFenceCache::FOwnedFenceData::TryClaimForReuse_Locked()
	{
		// After TEObjectEventRelease, TouchEngine has destroyed its side of the fence (only happens at shutdown), so it cannot be handed out again
		const bool bUsedByTouchEngine = Usage && (Usage.GetValue() == TEObjectEventBeginUse || Usage.GetValue() == TEObjectEventRelease);
		if (bUsedByUnreal || bUsedByTouchEngine || bQueuedForReuse)
		{
			return false;
		}
		bQueuedForReuse = true;
		return true;
	}

	bool FTouchFenceCache::FOwnedFenceData::ReleasedByUnreal()
	{
		FScopeLock Lock(&StateMutex);
		bUsedByUnreal = false;
		return TryClaimForReuse_Locked();
	}

	bool FTouchFenceCache::FOwnedFenceData::UpdateTouchUsage(TEObjectEvent NewUsage)
	{
		FScopeLock Lock(&StateMutex);
		UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("[UpdateTouchUsage] '%s' usage => %s"), *FenceData->DebugName, *TEObjectEventToString(NewUsage));
		Usage = NewUsage;
		return TryClaimForReuse_Locked();
	}

	void FTouchFenceCache::FOwnedFenceData::MarkReused()
	{
		FScopeLock Lock(&StateMutex);
		bUsedByUnreal = true;
		bQueuedForReuse = false;
	}

	TOptional<TEObjectEvent> FTouchFenceCache::FOwnedFenceData::GetTouchUsage() const
	{
		FScopeLock Lock(&StateMutex);
		return Usage;
	}

	void FTouchFenceCache::OnFenceReleasedByTouchEngine()
	{
		TryCompleteReleaseFences(true);
	}

	bool FTouchFenceCache::AreAllFencesReleased(bool bLogRemaining)
	{
		TArray<FString> Remaining;
		{
			FScopeLock SharedFenceLock(&SharedFencesMutex);
			for (const TTuple<HANDLE, FSharedFenceData>& Fence : SharedFences)
			{
				Remaining.Add(FString::Printf(TEXT("SharedFence '%s' %p"), *Fence.Value.DebugName, Fence.Key));
			}
		}
		{
			FScopeLock OwnedFenceLock(&OwnedFencesMutex);
			for (const TTuple<void*, TSharedRef<FOwnedFenceData>>& OwnedFenceData : OwnedFences)
			{
				// Every owned fence gets a Release event once its last reference is dropped, even one TouchEngine never used
				const TOptional<TEObjectEvent> Usage = OwnedFenceData.Value->GetTouchUsage();
				if (!Usage || Usage.GetValue() != TEObjectEventRelease)
				{
					Remaining.Add(FString::Printf(TEXT("OwnedFence '%s' %p (usage: %s)"), *OwnedFenceData.Value->GetFenceData()->DebugName, OwnedFenceData.Key,
						Usage ? *TEObjectEventToString(Usage.GetValue()) : TEXT("<not set>")));
				}
			}
		}
		
		if (!Remaining.IsEmpty())
		{
			const FString RemainingList = FString::Join(Remaining, TEXT(", "));
			if (bLogRemaining)
			{
				UE_LOG(LogTouchEngineD3D12RHI, Warning, TEXT("[AreAllFencesReleased] %d fences not released by TouchEngine: %s"), Remaining.Num(), *RemainingList);
			}
			else
			{
				UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("[AreAllFencesReleased] %d fences remaining: %s"), Remaining.Num(), *RemainingList);
			}
		}
		return Remaining.IsEmpty();
	}

	void FTouchFenceCache::SharedFenceCallback(HANDLE Handle, TEObjectEvent Event, void* Info)
	{
		if (Event == TEObjectEventRelease)
		{
			DEC_DWORD_STAT(STAT_TE_FenceCache_SharedFence);
			FTouchFenceCache* This = static_cast<FTouchFenceCache*>(Info);
			FSharedFenceData SharedFence;
			{
				FScopeLock Lock(&This->SharedFencesMutex);
				This->SharedFences.RemoveAndCopyValue(Handle, SharedFence);
				UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("Releasing SharedFence Handle %p '%s'"), Handle, *SharedFence.DebugName);
			}
			This->OnFenceReleasedByTouchEngine();
		}
	}

	void FTouchFenceCache::OwnedFenceCallback(HANDLE Handle, TEObjectEvent Event, void* Info)
	{
		FTouchFenceCache* This = static_cast<FTouchFenceCache*>(Info);
		check(This);
		TSharedPtr<FOwnedFenceData> Owned;
		{
			// Not held below: OnFenceReleasedByTouchEngine takes the locks in the order ReleaseFencesPromiseMutex, SharedFencesMutex, OwnedFencesMutex
			FScopeLock OwnedFencesLock(&This->OwnedFencesMutex);
			if (const TSharedRef<FOwnedFenceData>* Found = This->OwnedFences.Find(Handle))
			{
				Owned = *Found;
			}
		}
		if (!Owned)
		{
			return;
		}
		
		if (Owned->UpdateTouchUsage(Event) && !This->bIsGettingDestroyed)
		{
			FScopeLock Lock(&This->ReadyForUsageMutex);
			This->ReadyForUsage.Enqueue(Owned);
		}
		if (Event == TEObjectEventRelease)
		{
			UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("Releasing OwnedFence Handle %p '%s'"), Handle, *Owned->GetFenceData()->DebugName);
			This->OnFenceReleasedByTouchEngine();
		}
	}
}
