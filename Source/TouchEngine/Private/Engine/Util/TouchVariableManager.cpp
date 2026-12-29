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

#include "Engine/Util/TouchVariableManager.h"

#include "Logging.h"
#include "Engine/Util/TouchErrorLog.h"
#include "Engine/Util/TouchUTF8String.h"
#include "Rendering/TouchResourceProvider.h"
#include "Rendering/Exporting/TouchExportParams.h"

#include "Engine/TEDebug.h"
#include "Util/TouchHelpers.h"
#include "Engine/Texture.h"

namespace UE::TouchEngine
{
	FTouchVariableManager::FTouchVariableManager(
		TouchObject<TEInstance> TouchEngineInstance,
		TSharedPtr<FTouchResourceProvider> ResourceProvider,
		const TSharedPtr<FTouchErrorLog>& ErrorLog
	)
		: TouchEngineInstance(MoveTemp(TouchEngineInstance))
		  , ResourceProvider(MoveTemp(ResourceProvider))
		  , ErrorLog(ErrorLog)
	{
	}

	FTouchVariableManager::~FTouchVariableManager()
	{
		UE_LOG(LogTouchEngine, Verbose, TEXT("Shutting down ~FTouchVariableManager"));
		// ~FTouchResourceProvider will now proceed to cancel all pending tasks.
	}

	void FTouchVariableManager::AllocateLinkedTop(const FName ParamName)
	{
		FScopeLock Lock(&TOPOutputsLock);
		TOPOutputs.FindOrAdd(ParamName);
	}

	UTexture2D* FTouchVariableManager::UpdateLinkedTOP(const FName ParamName, UTexture2D* Texture)
	{
		FScopeLock Lock(&TOPOutputsLock);
		UTexture2D* ExistingTextureToBePooled = nullptr;
		if (UTexture2D** ExistingTexturePtr = TOPOutputs.Find(ParamName))
		{
			ExistingTextureToBePooled = *ExistingTexturePtr;
		}
		TOPOutputs.FindOrAdd(ParamName) = Texture;
		return ExistingTextureToBePooled;
	}
	
	FTouchEngineCHOP FTouchVariableManager::GetCHOPOutput(const FString& Identifier)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeFloatBuffer, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetCHOPOutput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			TouchObject<TEFloatBuffer> Buf = nullptr;
			const TEResult Result = TEInstanceLinkGetFloatBufferValue(TouchEngineInstance, IdentifierAsCStr, TELinkValueCurrent, Buf.take());
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkGetFloatBufferValue(TEInstance: '%p', identifier: '%hs', which: 'TELinkValueCurrent', value: '%p') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Buf.get(),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);
			
			if (Result == TEResultSuccess)
			{
				FTouchEngineCHOP& Output = CHOPOutputs.FindOrAdd(Identifier);

				const int32_t ChannelCount = TEFloatBufferGetChannelCount(Buf);
				const uint32_t NumSamples = TEFloatBufferGetValueCount(Buf);
				const float* const* Channels = TEFloatBufferGetValues(Buf);
				const char* const* ChannelNames = TEFloatBufferGetChannelNames(Buf);
				Output.Channels.Empty(ChannelCount);

				// The link has no buffer before its first value (0 channels), and a buffer can have no values, or channels without names
				for (int32 i = 0; Channels && i < ChannelCount; i++)
				{
					FTouchEngineCHOPChannel& Channel = Output.Channels.AddDefaulted_GetRef();
					if (Channels[i])
					{
						Channel.Values = TArray<float>(Channels[i], static_cast<int32>(NumSamples));
					}
					if (ChannelNames && ChannelNames[i])
					{
						Channel.Name = UTF8_TO_TCHAR(ChannelNames[i]);
					}
				}
				return Output;
			}
			else
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetCHOPOutput));
			}
		}
		return FTouchEngineCHOP{};
	}

	UTexture2D* FTouchVariableManager::GetTOPOutput(const FString& Identifier)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeTexture, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetTOPOutput)))
		{
			FScopeLock Lock(&TOPOutputsLock);

			const FName ParamName(Identifier);
			if (UTexture2D** Top = TOPOutputs.Find(ParamName))
			{
				return *Top;
			}
			ErrorLog->AddError(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetTOPOutput),
				TEXT("No texture received for the variable."));
		}
		return nullptr;
	}

	FTouchDATFull FTouchVariableManager::GetTableOutput(const FString& Identifier) const
	{
		FTouchDATFull DATFull;
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeStringData, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetTableOutput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			// A DAT output holds a TETable, or a TEString for a DAT that is not a table (a Text DAT for example). TEInstanceLinkGetTableValue gives nothing for those.
			TouchObject<TEObject> Object;
			const TEResult Result = TEInstanceLinkGetObjectValue(TouchEngineInstance, IdentifierAsCStr, TELinkValueCurrent, Object.take());
			const TEObjectType ObjectType = Object ? TEGetType(Object) : TEObjectTypeUnknown;
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkGetObjectValue(TEInstance: '%p', identifier: '%hs', which: 'TELinkValueCurrent', value: '%p' [type: %d]) [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Object.get(),
				static_cast<int32>(ObjectType),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result == TEResultSuccess && ObjectType == TEObjectTypeTable)
			{
				DATFull.TableData.set(static_cast<TETable*>(Object.get()));
			}
			else if (Result == TEResultSuccess && ObjectType == TEObjectTypeString)
			{
				// The whole text in a single cell, as the parser does for the default value of a DAT input
				DATFull.TableData = TouchObject<TETable>::make_take(TETableCreate());
				TETableResize(DATFull.TableData, 1, 1);
				TETableSetStringValue(DATFull.TableData, 0, 0, static_cast<const TEString*>(Object.get())->string);
			}

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetTableOutput));
			}
		}

		return DATFull;
	}

	TArray<FString> FTouchVariableManager::GetCHOPChannelNames(const FString& Identifier) const
	{
		if (const FTouchEngineCHOP* FullChop = CHOPOutputs.Find(Identifier))
		{
			TArray<FString> RetVal;
			RetVal.Reserve(FullChop->Channels.Num());
			for (int32 i = 0; i < FullChop->Channels.Num(); i++)
			{
				RetVal.Add(FullChop->Channels[i].Name);
			}
			return RetVal;
		}

		return TArray<FString>();
	}

	bool FTouchVariableManager::GetBooleanOutput(const FString& Identifier)
	{
		bool c = {};
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeBoolean, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetBooleanOutput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			const TEResult Result = TEInstanceLinkGetBooleanValue(TouchEngineInstance, IdentifierAsCStr, TELinkValueCurrent, &c);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkGetBooleanValue(TEInstance: '%p', identifier: '%hs', which: 'TELinkValueCurrent', value: '%p') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				&c,
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);
			
			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetBooleanOutput));
			}
		}

		return c;
	}

	double FTouchVariableManager::GetDoubleOutput(const FString& Identifier)
	{
		double c = {};
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeDouble, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetDoubleOutput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			const TEResult Result = TEInstanceLinkGetDoubleValue(TouchEngineInstance, IdentifierAsCStr, TELinkValueCurrent, &c, 1);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkGetDoubleValue(TEInstance: '%p', identifier: '%hs', which: 'TELinkValueCurrent', value: '%p', count: '1') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				&c,
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetDoubleOutput));
			}
		}

		return c;
	}

	int32_t FTouchVariableManager::GetIntegerOutput(const FString& Identifier)
	{
		int32_t c = {};
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeInt, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetIntegerOutput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			const TEResult Result = TEInstanceLinkGetIntValue(TouchEngineInstance, IdentifierAsCStr, TELinkValueCurrent, &c, 1);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkGetIntValue(TEInstance: '%p', identifier: '%hs', which: 'TELinkValueCurrent', value: '%p', count: '1') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				&c,
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetIntegerOutput));
			}
		}

		return c;
	}

	TArray<double> FTouchVariableManager::GetDoubleArrayOutput(const FString& Identifier)
	{
		TArray<double> Values;
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeDouble, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetDoubleArrayOutput)) && LinkInfo->count > 0)
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();

			Values.SetNumZeroed(LinkInfo->count);
			const TEResult Result = TEInstanceLinkGetDoubleValue(TouchEngineInstance, IdentifierAsCStr, TELinkValueCurrent, Values.GetData(), Values.Num());
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkGetDoubleValue(TEInstance: '%p', identifier: '%hs', which: 'TELinkValueCurrent', value: '%p', count: '%d') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Values.GetData(),
				Values.Num(),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetDoubleArrayOutput));
			}
		}

		return Values;
	}

	TArray<int32_t> FTouchVariableManager::GetIntegerArrayOutput(const FString& Identifier)
	{
		TArray<int32_t> Values;
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeInt, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetIntegerArrayOutput)) && LinkInfo->count > 0)
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();

			Values.SetNumZeroed(LinkInfo->count);
			const TEResult Result = TEInstanceLinkGetIntValue(TouchEngineInstance, IdentifierAsCStr, TELinkValueCurrent, Values.GetData(), Values.Num());
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkGetIntValue(TEInstance: '%p', identifier: '%hs', which: 'TELinkValueCurrent', value: '%p', count: '%d') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Values.GetData(),
				Values.Num(),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetIntegerArrayOutput));
			}
		}

		return Values;
	}

	TouchObject<TEString> FTouchVariableManager::GetStringOutput(const FString& Identifier)
	{
		TouchObject<TEString> c = {};
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeOutput, TELinkTypeString, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetStringOutput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			const TEResult Result = TEInstanceLinkGetStringValue(TouchEngineInstance, IdentifierAsCStr, TELinkValueCurrent, c.take());
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkGetStringValue(TEInstance: '%p', identifier: '%hs', which: 'TELinkValueCurrent', string: '%p') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				c.get(),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, GetStringOutput));
			}
		}

		return c;
	}
	

	bool FTouchVariableManager::HasInputValue(const FString& Identifier) const
	{
		check(IsInGameThread());
		const FTouchUTF8String IdentifierUTF8(Identifier);
		TouchObject<TEObject> Object;
		return TEInstanceLinkGetObjectValue(TouchEngineInstance, IdentifierUTF8.Get(), TELinkValueCurrent, Object.take()) == TEResultSuccess && Object;
	}

	void FTouchVariableManager::SetCHOPInputSingleSample(const FString& Identifier, const FTouchEngineCHOPChannel& CHOPChannel)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeInput, TELinkTypeFloatBuffer, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetCHOPInputSingleSample)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			// Each value is a channel with a single sample, so TEFloatBufferSetValues needs one pointer per channel
			const int32 ChannelCount = CHOPChannel.Values.Num();
			if (ChannelCount == 0)
			{
				return;
			}
			TArray<const float*> DataPointers;
			DataPointers.Reserve(ChannelCount);
			for (int32 Index = 0; Index < ChannelCount; ++Index)
			{
				DataPointers.Add(&CHOPChannel.Values[Index]);
			}

			const TouchObject<TEFloatBuffer> Buf = TouchObject<TEFloatBuffer>::make_take(TEFloatBufferCreate(-1.f, ChannelCount, 1, nullptr));
			const void* NullPointer = nullptr;
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEFloatBufferCreate(rate: '%f', channels: '%d', capacity: '%d', names: '%p') [Thread: '%s'] => Returned: '%p'"),
				-1.f,
				ChannelCount,
				1,
				NullPointer,
				*GetCurrentThreadStr(),
				Buf.get()
			);

			TEResult Result = TEFloatBufferSetValues(Buf, DataPointers.GetData(), 1);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEFloatBufferSetValues(TEFloatBuffer: '%p', values: '%p', count: '1') [Thread: '%s'] => Returned: '%s'"),
				Buf.get(),
				DataPointers.GetData(),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);
			
			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetCHOPInputSingleSample));
				return;
			}
			
			// Not TEInstanceLinkAddFloatBuffer, which queues time-dependent buffers
			Result = TEInstanceLinkSetFloatBufferValue(TouchEngineInstance, IdentifierAsCStr, Buf);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetFloatBufferValue(TEInstance: '%p', identifier: '%hs', TEFloatBuffer: '%p') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Buf.get(),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetCHOPInputSingleSample),
					TEXT("Unable to set the buffer."));
			}
		}

	}

	void FTouchVariableManager::SetCHOPInput(const FString& Identifier, const FTouchEngineCHOP& CHOP)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeInput, TELinkTypeFloatBuffer, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetCHOPInput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			int32 Capacity = CHOP.Channels.IsEmpty() ? 0 : CHOP.Channels[0].Values.Num();

			bool bAreAllChannelNamesEmpty = true;
			TArray<TUniquePtr<FTouchUTF8String>> ChannelNamesUTF8; // Keeps the names alive until the buffer is created, which copies them
			TArray<const char*> ChannelNames;
			TArray<const float*> DataPointers;
			ChannelNamesUTF8.Reserve(CHOP.Channels.Num());
			ChannelNames.Reserve(CHOP.Channels.Num());
			DataPointers.Reserve(CHOP.Channels.Num());
			
			for (int i = 0; i < CHOP.Channels.Num(); i++)
			{
				if (CHOP.Channels[i].Values.Num() != Capacity) //CHOP is not valid
				{
					Capacity = -1;
					break;
				}
				const FString& ChannelName = CHOP.Channels[i].Name;
				bAreAllChannelNamesEmpty &= ChannelName.IsEmpty();
			
				const TUniquePtr<FTouchUTF8String>& ChannelNameUTF8 = ChannelNamesUTF8.Add_GetRef(MakeUnique<FTouchUTF8String>(ChannelName));
				ChannelNames.Emplace(ChannelName.IsEmpty() ? nullptr : ChannelNameUTF8->Get());

				DataPointers.Add(CHOP.Channels[i].Values.GetData());
			}

			if (Capacity == -1)
			{
				ErrorLog->AddError(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetCHOPInput),
						TEXT("The given CHOP is not valid."));
				return;
			}

			const TouchObject<TEFloatBuffer> Buffer = TouchObject<TEFloatBuffer>::make_take(TEFloatBufferCreate(-1.f, CHOP.Channels.Num(), Capacity, bAreAllChannelNamesEmpty ? nullptr : ChannelNames.GetData()));
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEFloatBufferCreate(rate: '%f', channels: '%d', capacity: '%d', names: '%p') [Thread: '%s'] => Returned: '%p'"),
				-1.f,
				CHOP.Channels.Num(),
				Capacity,
				bAreAllChannelNamesEmpty ? nullptr : ChannelNames.GetData(),
				*GetCurrentThreadStr(),
				Buffer.get()
			);
			TEResult Result = TEFloatBufferSetValues(Buffer, DataPointers.GetData(), Capacity);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEFloatBufferSetValues(TEFloatBuffer: '%p', values: '%p', count: '%d') [Thread: '%s'] => Returned: '%s'"),
				Buffer.get(),
				DataPointers.GetData(),
				Capacity,
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetCHOPInput));
				return;
			}
			
			// The buffer is not time-dependent: it replaces the value of the input. TEInstanceLinkAddFloatBuffer is only for time-dependent buffers, which it queues.
			Result = TEInstanceLinkSetFloatBufferValue(TouchEngineInstance, IdentifierAsCStr, Buffer);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetFloatBufferValue(TEInstance: '%p', identifier: '%hs', TEFloatBuffer: '%p') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Buffer.get(),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetCHOPInput),
					TEXT("Unable to set the buffer."));
			}
		}
	}

	TFuture<bool> FTouchVariableManager::SetTOPInput(const FString& Identifier, const TSharedPtr<FExportedTouchTexture>& Texture, const FTouchEngineInputFrameData& FrameData)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (!GetLinkInfo(Identifier, LinkInfo, TEScopeInput, TELinkTypeTexture, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetTOPInput)))
		{
			return MakeFulfilledPromise<bool>(false).GetFuture();
		}
		
		// Fast path
		const FTouchUTF8String IdentifierUTF8(Identifier);
		const char* IdentifierAsCStr = IdentifierUTF8.Get();
		if (!Texture)
		{
			const void* NullPointer = nullptr;
			const TEResult Result = TEInstanceLinkSetTextureValue(TouchEngineInstance, IdentifierAsCStr, nullptr, ResourceProvider->GetContext());
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetTextureValue(TEInstance: '%p', identifier: '%hs', texture: '%p' ['%s'], context: '%p') [Thread: '%s', Frame: '%lld']  =>  '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				NullPointer,
				TEXT("null"),
				ResourceProvider->GetContext(),
				*GetCurrentThreadStr(),
				FrameData.FrameID,
				*TEResultToString(Result)
			)
			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetTOPInput));
			}
			{
				// TouchEngine no longer uses the previous texture of this input, so we do not need to keep it alive
				FScopeLock Lock(&TOPInputsLock);
				TOPInputs.Remove(FName(Identifier));
			}
			return MakeFulfilledPromise<bool>(Result == TEResultSuccess).GetFuture();
		}

		TPromise<bool> Promise;
		TFuture<bool> Future = Promise.GetFuture();

		const FTouchExportParameters ExportParams {TouchEngineInstance, *Identifier, Texture.ToSharedRef(), FrameData};
		ResourceProvider->ExportTextureToTouchEngine_AnyThread(ExportParams)
			.Next([Promise = MoveTemp(Promise), WeakThis = AsWeak(), Identifier, ExportParams](TouchObject<TETexture> ExportedTexture) mutable
			{
				TSharedPtr<FTouchVariableManager> This = WeakThis.Pin();
				if (!This)
				{
					Promise.SetValue(false);
					return;
				}

				UE_LOG(LogTouchEngine, Verbose, TEXT("[SetTOPInput[%s]] ResourceProvider->ExportTextureToTouchEngine_AnyThread.Next => returned texture '%s' for input '%s' on frame %lld"), *GetCurrentThreadStr(), *ExportParams.TextureToBeExported->DebugName, *Identifier, ExportParams.FrameData.FrameID)

				const FTouchUTF8String IdentifierUTF8(Identifier);
				const char* IdentifierAsCStr = IdentifierUTF8.Get();
				
				TEResult Result;
				{
					// Held during the calls: this runs on the render thread, while the game thread can unload the tox file or destroy the instance.
					// A texture given to the instance, or kept in TOPInputs, after ClearSavedData would never be released.
					FScopeLock Lock(&This->SetTextureLock);
					if (This->bAreTOPInputsClosed)
					{
						UE_LOG(LogTouchEngine, Verbose, TEXT("[SetTOPInput[%s]] TouchEngine is being unloaded: texture '%s' is not sent to input '%s'"), *GetCurrentThreadStr(), *ExportParams.TextureToBeExported->DebugName, *Identifier)
						Lock.Unlock();
						Promise.SetValue(false);
						return;
					}

					if (!ExportedTexture)
					{
						// Setting a null texture would clear the input. It keeps the texture it had instead. The exporter logged the reason.
						Lock.Unlock();
						This->ErrorLog->AddError(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetTOPInput),
							TEXT("The texture could not be exported to TouchEngine, so the input keeps its previous texture. See the Output Log for the reason."));
						Promise.SetValue(false);
						return;
					}
					
					// Logging before the call as the call will generate some texture callbacks and we want to keep the log consistent with the code
					UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetTextureValue(TEInstance: '%p', identifier: '%hs', texture: '%p' ['%s'], context: '%p') [Thread: '%s', Frame: '%lld']"),
						This->TouchEngineInstance.get(),
						IdentifierAsCStr,
						ExportedTexture.get(),
						*ExportParams.TextureToBeExported->DebugName ,
						This->ResourceProvider->GetContext(),
						*GetCurrentThreadStr(),
						ExportParams.FrameData.FrameID
					)
					Result = TEInstanceLinkSetTextureValue(This->TouchEngineInstance, IdentifierAsCStr, ExportedTexture, This->ResourceProvider->GetContext());
					
					const TEResult SetInterestResult = TEInstanceLinkSetInterest(This->TouchEngineInstance, IdentifierAsCStr, TELinkInterestNoValues);
					UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetInterest(TEInstance: '%p', identifier: '%hs', interest: 'TELinkInterestNoValues') [Thread: '%s', Frame: '%lld']  =>  '%s'"),
						This->TouchEngineInstance.get(),
						IdentifierAsCStr,
						*GetCurrentThreadStr(),
						ExportParams.FrameData.FrameID,
						*TEResultToString(SetInterestResult)
					)
					
					if (Result == TEResultSuccess)
					{
						// Used to clear the input texture values when cancelling. See ClearSavedData. todo: do we actually need to keep the TETexture all this time?
						FScopeLock InputsLock(&This->TOPInputsLock);
						This->TOPInputs.Add(FName(Identifier), ExportedTexture);
					}
				}
				
				if (Result != TEResultSuccess)
				{
					UE_LOG(LogTouchEngineTECalls, Error, TEXT("  TEInstanceLinkSetTextureValue(TEInstance: '%p', identifier: '%hs', texture: '%p' ['%s'], context: '%p') [Thread: '%s', Frame: '%lld']  =>  returned '%s'"),
						ExportParams.Instance.get(),
						IdentifierAsCStr,
						ExportedTexture.get(),
						*ExportParams.TextureToBeExported->DebugName ,
						This->ResourceProvider->GetContext(),
						*GetCurrentThreadStr(),
						ExportParams.FrameData.FrameID,
						*TEResultToString(Result)
					)
					This->ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetTOPInput));
				}
				Promise.SetValue(Result == TEResultSuccess);
			});
		
		return Future;
	}

	void FTouchVariableManager::SetBooleanInput(const FString& Identifier, const bool& Op)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeInput, TELinkTypeBoolean, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetBooleanInput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();

			const TEResult Result = TEInstanceLinkSetBooleanValue(TouchEngineInstance, IdentifierAsCStr, Op);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetBooleanValue(TEInstance: '%p', identifier: '%hs', value: '%s') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Op ? TEXT("True") : TEXT("False"),
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetBooleanInput));
			}
		}
	}

	void FTouchVariableManager::SetDoubleInput(const FString& Identifier, const TArray<double>& Op)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeInput, TELinkTypeDouble, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetDoubleInput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			
			if (Op.Num() > LinkInfo->count)
			{
				ErrorLog->AddCountMismatchWarning(LinkInfo, Op.Num(), Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetDoubleInput));
			}
			else if (Op.Num() < LinkInfo->count)
			{
				ErrorLog->AddCountMismatchError(LinkInfo, Op.Num(), Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetDoubleInput));
				return;
			}
			
			const TEResult Result = TEInstanceLinkSetDoubleValue(TouchEngineInstance, IdentifierAsCStr, Op.GetData(), LinkInfo->count);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetDoubleValue(TEInstance: '%p', identifier: '%hs', value: '%p', count: '%d') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Op.GetData(),
				LinkInfo->count,
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetDoubleInput));
			}
		}
	}

	void FTouchVariableManager::SetIntegerInput(const FString& Identifier, const TArray<int32_t>& Op)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeInput, TELinkTypeInt, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetIntegerInput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();

			if (Op.Num() > LinkInfo->count)
			{
				ErrorLog->AddCountMismatchWarning(LinkInfo, Op.Num(), Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetIntegerInput));
			}
			else if (Op.Num() < LinkInfo->count)
			{
				ErrorLog->AddCountMismatchError(LinkInfo, Op.Num(), Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetIntegerInput));
				return;
			}

			const TEResult Result = TEInstanceLinkSetIntValue(TouchEngineInstance, IdentifierAsCStr, Op.GetData(), LinkInfo->count);
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetIntValue(TEInstance: '%p', identifier: '%hs', value: '%p', count: '%d') [Thread: '%s'] => Returned: '%s'"),
				TouchEngineInstance.get(),
				IdentifierAsCStr,
				Op.GetData(),
				LinkInfo->count,
				*GetCurrentThreadStr(),
				*TEResultToString(Result)
			);

			if (Result != TEResultSuccess)
			{
				ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetIntegerInput));
			}
		}
	}

	void FTouchVariableManager::SetStringInput(const FString& Identifier, const char*& Op)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeInput, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetStringInput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			if (LinkInfo->type == TELinkTypeString)
			{
				const TEResult Result = TEInstanceLinkSetStringValue(TouchEngineInstance, IdentifierAsCStr, Op);
				UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetStringValue(TEInstance: '%p', identifier: '%hs', value: '%p') [Thread: '%s'] => Returned: '%s'"),
					TouchEngineInstance.get(),
					IdentifierAsCStr,
					Op,
					*GetCurrentThreadStr(),
					*TEResultToString(Result)
				);

				if (Result != TEResultSuccess)
				{
					ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetStringInput),
						TEXT("Tried to set a String."));
				}
			}
			else if (LinkInfo->type == TELinkTypeStringData)
			{
				const TouchObject<TETable> Table = TouchObject<TETable>::make_take(TETableCreate());
				TETableResize(Table, 1, 1);
				UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TETableResize(TETable: '%p', rows: '1', columns: '1') [Thread: '%s']"),
					Table.get(),
					*GetCurrentThreadStr()
				);
				TEResult Result = TETableSetStringValue(Table, 0, 0, Op);
				UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TETableSetStringValue(TETable: '%p', row: '0', column: '0', value: '%p') [Thread: '%s'] => Returned: '%s'"),
					Table.get(),
					Op,
					*GetCurrentThreadStr(),
					*TEResultToString(Result)
				);
				
				if (Result != TEResultSuccess)
				{
					ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetStringInput),
						TEXT("Tried to set a String value in a Table."));
				}
				
				Result = TEInstanceLinkSetTableValue(TouchEngineInstance, IdentifierAsCStr, Table);
				UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetTableValue(TEInstance: '%p', identifier: '%hs', TETable: '%p') [Thread: '%s'] => Returned: '%s'"),
					TouchEngineInstance.get(),
					IdentifierAsCStr,
					Table.get(),
					*GetCurrentThreadStr(),
					*TEResultToString(Result)
				);
				
				if (Result != TEResultSuccess)
				{
					ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetStringInput),
						TEXT("Tried to set a Table Value."));
				}
			}
			else
			{
				ErrorLog->AddTypeMismatchError(LinkInfo, TELinkTypeString, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetStringInput));
			}
		}
	}

	void FTouchVariableManager::SetTableInput(const FString& Identifier, const FTouchDATFull& Op)
	{
		TouchObject<TELinkInfo> LinkInfo;
		if (GetLinkInfo(Identifier, LinkInfo, TEScopeInput, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetTableInput)))
		{
			const FTouchUTF8String IdentifierUTF8(Identifier);
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			if (LinkInfo->type == TELinkTypeString)
			{
				const char* String = TETableGetStringValue(Op.TableData, 0, 0);
				UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TETableGetStringValue(TETable: '%p', row: '0', column: '0') [Thread: '%s'] => Returned: '%p'"),
					Op.TableData.get(),
					*GetCurrentThreadStr(),
					String
				);
				const TEResult Result = TEInstanceLinkSetStringValue(TouchEngineInstance, IdentifierAsCStr, String);
				UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetStringValue(TEInstance: '%p', identifier: '%hs', value: '%p') [Thread: '%s'] => Returned: '%s'"),
					TouchEngineInstance.get(),
					IdentifierAsCStr,
					String,
					*GetCurrentThreadStr(),
					*TEResultToString(Result)
				);

				if (Result != TEResultSuccess)
				{
					ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetTableInput),
						TEXT("Tried to set a String."));
				}
			}
			else if (LinkInfo->type == TELinkTypeStringData)
			{
				const TEResult Result = TEInstanceLinkSetTableValue(TouchEngineInstance, IdentifierAsCStr, Op.TableData);
				UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceLinkSetTableValue(TEInstance: '%p', identifier: '%hs', TETable: '%p') [Thread: '%s'] => Returned: '%s'"),
					TouchEngineInstance.get(),
					IdentifierAsCStr,
					Op.TableData.get(),
					*GetCurrentThreadStr(),
					*TEResultToString(Result)
				);
				
				if (Result != TEResultSuccess)
				{
					ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkSetValueError, Result, Identifier, GET_FUNCTION_NAME_CHECKED(FTouchVariableManager, SetTableInput),
						TEXT("Tried to set a Table Value."));
				}
			}
			else
			{
				ErrorLog->AddError(FString("setTableInput(): Input named: ") + FString(Identifier) + " is not a table input.");
			}
		}
	}
	

	void FTouchVariableManager::SetFrameLastUpdatedForParameter(const FString& Identifier, int64 FrameID)
	{
		// Called from the TouchEngine thread (LinkValue callback) while the game thread reads the map
		FScopeLock Lock(&LastFrameParameterUpdatedLock);
		LastFrameParameterUpdated.Add(Identifier, FrameID);
	}

	int64 FTouchVariableManager::GetFrameLastUpdatedForParameter(const FString& Identifier)
	{
		FScopeLock Lock(&LastFrameParameterUpdatedLock);
		const int64* FrameID = LastFrameParameterUpdated.Find(Identifier);
		return FrameID ? *FrameID : -1;
	}

	void FTouchVariableManager::ClearSavedData()
	{
		{
			// Waits for a texture being set right now. The ones still being exported on the render thread are not set after this.
			FScopeLock Lock(&SetTextureLock);
			bAreTOPInputsClosed = true;
		}
		
		TArray<FName> InputKeys;
		{
			FScopeLock ILock(&TOPInputsLock);
			TOPInputs.GenerateKeyArray(InputKeys);
			TOPInputs.Empty(); // we need to make sure we do not hold TETextures references which would stop them from being released by TouchEngine
		}
		
		for (FName Identifier :InputKeys)
		{
			const FTouchUTF8String IdentifierUTF8(Identifier.ToString());
			const char* IdentifierAsCStr = IdentifierUTF8.Get();
			TEInstanceLinkSetTextureValue(TouchEngineInstance, IdentifierAsCStr, nullptr, ResourceProvider->GetContext()); // 
		}
	}

	bool FTouchVariableManager::GetLinkInfo(const FString& Identifier, TouchObject<TELinkInfo>& LinkInfo, TEScope ExpectedScope, TELinkType ExpectedType, const FName& FunctionName) const
	{
		check(IsInGameThread());
		const FTouchUTF8String IdentifierUTF8(Identifier);
		const char* IdentifierAsCStr = IdentifierUTF8.Get();
		const TEResult Result = TEInstanceLinkGetInfo(TouchEngineInstance, IdentifierAsCStr, LinkInfo.take());
		if (Result == TEResultSuccess && LinkInfo->scope == ExpectedScope && LinkInfo->type == ExpectedType)
		{
			return true;
		}
		else if (Result != TEResultSuccess)
		{
			ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetInfoError, Result, Identifier, FunctionName);
		}
		else if (LinkInfo->scope != ExpectedScope)
		{
			ErrorLog->AddScopeMismatchError(LinkInfo, ExpectedScope, Identifier, FunctionName);
		}
		else if (LinkInfo->type != ExpectedType)
		{
			ErrorLog->AddTypeMismatchError(LinkInfo, ExpectedType, Identifier, FunctionName);
		}
		return false;
	}

	bool FTouchVariableManager::GetLinkInfo(const FString& Identifier, TouchObject<TELinkInfo>& LinkInfo, TEScope ExpectedScope, const FName& FunctionName) const
	{
		check(IsInGameThread());
		const FTouchUTF8String IdentifierUTF8(Identifier);
		const char* IdentifierAsCStr = IdentifierUTF8.Get();
		const TEResult Result = TEInstanceLinkGetInfo(TouchEngineInstance, IdentifierAsCStr, LinkInfo.take());
		if (Result == TEResultSuccess && LinkInfo->scope == ExpectedScope)
		{
			return true;
		}
		else if (Result != TEResultSuccess)
		{
			ErrorLog->AddResult(FTouchErrorLog::EErrorType::TEInstanceLinkGetInfoError, Result, Identifier, FunctionName);
		}
		else if (LinkInfo->scope != ExpectedScope)
		{
			ErrorLog->AddScopeMismatchError(LinkInfo, ExpectedScope, Identifier, FunctionName);
		}
		return false;
	}
}
