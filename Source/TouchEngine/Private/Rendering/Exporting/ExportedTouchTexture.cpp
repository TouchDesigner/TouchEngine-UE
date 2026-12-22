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

#include "Rendering/Exporting/ExportedTouchTexture.h"

#include "Logging.h"
#include "Engine/TEDebug.h"
#include "Rendering/TouchResourceProvider.h"
#include "TouchEngine/TEInstance.h"
#include "Util/TouchHelpers.h"

namespace UE::TouchEngine
{
	FExportedTouchTexture::~FExportedTouchTexture()
	{
		// We must wait for TouchEngine to stop using the texture - FExportedTouchTexture::Release implements that logic.
		const bool bDestroyedBeforeTouchRelease = bIsInUseByTouchEngine;
		ensure(!bDestroyedBeforeTouchRelease);
		UE_CLOG(bDestroyedBeforeTouchRelease, LogTouchEngine, Error, TEXT("You didn't let the destruction be handled by FExportedTouchTexture::Release. We are causing undefined behavior for TouchEngine..."));

		FScopeLock Lock(&TouchEngineMutex);
		if (!ensureMsgf(!ReleasePromise.IsSet(), TEXT("FExportedTouchTexture being destroyed before receiving a TEObjectEventRelease event")))
		{
			// we are not supposed to delete the texture manually but to wait for the TEObjectEventRelease event
			UE_LOG(LogTouchEngine, Error, TEXT("[~FExportedTouchTexture] The FExportedTouchTexture was destroyed before receiving a TEObjectEventRelease event."));
			ReleasePromise->SetValue({});
			ReleasePromise.Reset();
		}
		if (!ensureMsgf(bReceivedReleaseEvent, TEXT("FExportedTouchTexture is being destroyed but we haven't received the TEObjectEventRelease")))
		{
			UE_LOG(LogTouchEngine, Error, TEXT("[~FExportedTouchTexture] The FExportedTouchTexture was destroyed before receiving a TEObjectEventRelease event."));
		}
		bDestroyed = true;
	}

	bool FExportedTouchTexture::CanFitTexture(UTexture* TextureToFit) const
	{
		if (!ensure(bIsCreatedOnRenderThread))
		{
			return false;
		}

		const FTextureRHIRef TextureToFitRHI = FTouchResourceProvider::GetStableRHIFromTexture(TextureToFit);
		return ensure(TextureToFitRHI)
			&& TextureToFitRHI->GetSizeXY() == GetSharedTextureRHI_RenderThread()->GetSizeXY()
			&& TextureToFitRHI->GetFormat() == GetSharedTextureRHI_RenderThread()->GetFormat()
			&& TextureToFitRHI->GetNumMips() == GetSharedTextureRHI_RenderThread()->GetNumMips()
			&& TextureToFitRHI->GetNumSamples() == GetSharedTextureRHI_RenderThread()->GetNumSamples()
			&& EnumHasAnyFlags(TextureToFitRHI->GetFlags(), ETextureCreateFlags::SRGB) == EnumHasAnyFlags(GetSharedTextureRHI_RenderThread()->GetFlags(), ETextureCreateFlags::SRGB);
	}

	bool FExportedTouchTexture::EnqueueTextureCopy(UTexture* SrcTexture)
	{
		if (!IsValid(SrcTexture))
		{
			return false;
		}
		
		ENQUEUE_RENDER_COMMAND(ExportedTouchTextureCopy)([SourceTextureResource = SrcTexture->GetResource(), WeakThis = AsWeak()](FRHICommandListImmediate& RHICmdList)
		{
			const TSharedPtr<FExportedTouchTexture> This = WeakThis.Pin();
			if (!This || !SourceTextureResource || !SourceTextureResource->GetTextureRHI() || !This->GetSharedTextureRHI_RenderThread())
			{
				return;
			}

			FRHITexture* SourceRHI = SourceTextureResource->GetTextureRHI();
			FRHITexture* SharedRHI = This->GetSharedTextureRHI_RenderThread();
			// Texture streaming can change the render thread RHI after the pool matched the texture on the game thread
			if (SourceRHI->GetDesc().Extent != SharedRHI->GetDesc().Extent || SourceRHI->GetFormat() != SharedRHI->GetFormat())
			{
				return;
			}

			RHICmdList.Transition(FRHITransitionInfo(SourceRHI, ERHIAccess::Unknown, ERHIAccess::CopySrc));
			RHICmdList.Transition(FRHITransitionInfo(SharedRHI, ERHIAccess::Unknown, ERHIAccess::CopyDest));
			RHICmdList.CopyTexture(SourceRHI, SharedRHI, FRHICopyTextureInfo());
			RHICmdList.Transition({
				FRHITransitionInfo(SourceRHI, ERHIAccess::CopySrc, ERHIAccess::SRVMask),
				FRHITransitionInfo(SharedRHI, ERHIAccess::CopyDest, ERHIAccess::SRVMask)
			});
		});
		
		return true;
	}

	TFuture<FExportedTouchTexture::FOnTouchReleaseTexture> FExportedTouchTexture::Release()
	{
		// Without the lock: dropping our reference can send the Release event of the current representation right away
		TouchRepresentation_RenderThread.reset();
		// The texture is not reused anymore. Its last transfer holds a TouchEngine semaphore, which the fence cache waits for at shutdown.
		TETextureTransfer = {};

		FScopeLock Lock(&TouchEngineMutex);
		// Done once TouchEngine has released every representation. A texture that was never shared has none, and gets no event.
		if (LiveRepresentations.IsEmpty())
		{
			bReceivedReleaseEvent = true;
			return MakeFulfilledPromise<FOnTouchReleaseTexture>(FOnTouchReleaseTexture{}).GetFuture();
		}
		
		checkf(!ReleasePromise.IsSet(), TEXT("Release called twice."));
		ReleasePromise.Emplace();
		return ReleasePromise->GetFuture();
	}

	void FExportedTouchTexture::GetTextureBackFromTE(const TouchObject<TEInstance>& Instance)
	{
		// This can run more than once before the texture is reused: when TouchEngine has no newer transfer, keep the one we have,
		// so the next copy still waits for it. Waiting again on a value that was already reached costs nothing.
		const TouchObject<TETexture> TouchTexture = GetTouchRepresentation_RenderThread();
		
		if (TouchTexture && Instance && TEInstanceHasTextureTransfer(Instance, TouchTexture)) // If this is a pre-existing texture
		{
			TETextureTransfer = {};
			// A regular TEInstanceGetTextureTransfer is enough here, because the contents of the texture can be discarded
			TETextureTransfer.Result = TEInstanceGetTextureTransfer(Instance, TouchTexture, TETextureTransfer.Semaphore.take(), &TETextureTransfer.WaitValue); // request an ownership transfer from TE to UE, will be processed below
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TEInstanceGetTextureTransfer(TEInstance: '%p', texture: '%p' ['%s'], semaphore&: '%p', waitValue&: '%lld') [Thread: '%s']  =>  Returned '%s'"),
				Instance.get(),
				TouchTexture.get(),
				*DebugName,
				TETextureTransfer.Semaphore.get(),
				TETextureTransfer.WaitValue,
				*GetCurrentThreadStr(),
				*TEResultToString(TETextureTransfer.Result)
			)
			if (TETextureTransfer.Result != TEResultSuccess && TETextureTransfer.Result != TEResultNoMatchingEntity) //TEResultNoMatchingEntity would be raised if there is no texture transfer waiting
			{
				UE_LOG(LogTouchEngine, Error, TEXT("[GetTextureBackFromTE[%s]] TEInstanceGetTextureTransfer returned `%s`."), *GetCurrentThreadStr(), *TEResultToString(TETextureTransfer.Result));
			}

			if (TETextureTransfer.Semaphore)
			{
				SetSemaphoreCallbackForTextureTransferFromTE(TETextureTransfer.Semaphore);
			}
		}
	}

	void FExportedTouchTexture::SetTextureRHI_RenderThread(const FTextureRHIRef& SharedTextureRHI)
	{
		SharedTextureRHI_RenderThread = SharedTextureRHI;
		bIsCreatedOnRenderThread = true;
	}

	void FExportedTouchTexture::SetTouchRepresentation_RenderThread(TouchObject<TETexture>&& InTouchRepresentation, void* EventHandle, const TFunctionRef<void(const TouchObject<TETexture>&)>& InRegisterTouchCallback)
	{
		{
			FScopeLock Lock(&TouchEngineMutex);
			++LiveRepresentations.FindOrAdd(EventHandle);
			bReceivedReleaseEvent = false;
		}
		// Without the lock: replacing it drops our reference to the previous representation, which can send its Release event right away
		TouchRepresentation_RenderThread = MoveTemp(InTouchRepresentation);
		InRegisterTouchCallback(TouchRepresentation_RenderThread);
	}

	void FExportedTouchTexture::OnTouchTextureUseUpdate(void* Handle, TEObjectEvent Event, void* Info)
	{
		if (!ensureMsgf(!bDestroyed, TEXT("FExportedTouchTexture is already destroyed but still receiving TEObjectEvent")))
		{
			return;
		}

		UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TextureCallback(textureHandle: '%p' [TE: '%p', UE: '%s'], event: '%s', info: '%p') [Thread: '%s']"),
			Handle,
			TouchRepresentation_RenderThread.get(),
			*DebugName,
			*TEObjectEventToString(Event),
			Info,
			*GetCurrentThreadStr()
		)
		
		// Decrements the count of Key, and removes it when it reaches 0. Returns true if it was removed.
		auto DecrementCount = [](TMap<void*, int32>& Counts, void* Key)
		{
			int32* Count = Counts.Find(Key);
			if (Count && --*Count <= 0)
			{
				Counts.Remove(Key);
				return true;
			}
			return false;
		};
		
		// The events of every representation come here (see LiveRepresentations): track them per representation
		switch (Event)
		{
		case TEObjectEventBeginUse:
			{
				FScopeLock Lock(&TouchEngineMutex);
				++RepresentationsInUse.FindOrAdd(Handle);
				bWasEverUsedByTouchEngine = true;
				bIsInUseByTouchEngine = true;
				break;
			}
		case TEObjectEventRelease:
			{
				TOptional<TPromise<FOnTouchReleaseTexture>> Promise;
				{
					FScopeLock Lock(&TouchEngineMutex);
					// The callback receives the handle of TED3DSharedTextureGetHandle, as the importer and the fence cache also rely on.
					// Without a match, the release would never complete: make it visible.
					UE_CLOG(!LiveRepresentations.Contains(Handle), LogTouchEngine, Warning, TEXT("[FExportedTouchTexture] Release event for an unknown representation (handle %p) of texture '%s'"), Handle, *DebugName);
					if (DecrementCount(LiveRepresentations, Handle))
					{
						// A released representation is not in use anymore, even if TouchEngine sent no EndUse
						RepresentationsInUse.Remove(Handle);
					}
					bIsInUseByTouchEngine = !RepresentationsInUse.IsEmpty();
					if (LiveRepresentations.IsEmpty())
					{
						bReceivedReleaseEvent = true;
						// we want to reset first the ReleasePromise as SetValue might end up calling the destructor which will want to acquire a lock, so we are moving it to a temporary object.
						Promise = MoveTemp(ReleasePromise);
						ReleasePromise.Reset();
					}
				}
				if (Promise.IsSet())
				{
					Promise->SetValue({});
				}
				break;
			}
		case TEObjectEventEndUse:
			{
				FScopeLock Lock(&TouchEngineMutex);
				DecrementCount(RepresentationsInUse, Handle);
				bIsInUseByTouchEngine = !RepresentationsInUse.IsEmpty();
				break;
			}
		default: checkNoEntry();
			break;
		}
	}

	void FExportedTouchTexture::OnSemaphoreUsageChangedForTextureTransferFromTE(void* Semaphore, TEObjectEvent Event, void* Info)
	{
		const FExportedTouchTexture* This = static_cast<FExportedTouchTexture*>(Info);
		UE_LOG(LogTouchEngine, Verbose, TEXT("[FExportedTouchTexture::OnSemaphoreUsageChangedForTextureTransferFromTE[%s]] Event `%s` for semaphore '%p' from texture `%s`"), *GetCurrentThreadStr(), *TEObjectEventToString(Event), Semaphore, *(This ? This->DebugName : TEXT("")))
	}
}
