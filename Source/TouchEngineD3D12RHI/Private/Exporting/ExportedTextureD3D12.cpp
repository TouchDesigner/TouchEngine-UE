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

#include "ExportedTextureD3D12.h"

#include "RenderingThread.h"
#include "ID3D12DynamicRHI.h"
#include "RHI.h"
#include "TextureResource.h"
#include "TouchEngineDynamicVariableStruct.h"
#include "TouchTextureExporterD3D12.h"
#include "Engine/TEDebug.h"
#include "TouchEngine/Public/Logging.h"

#include "Util/TouchEngineStatsGroup.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include "d3d12.h"
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

#include "D3D12TouchUtils.h"
#include "Logging.h"
#include "TextureShareD3D12PlatformWindows.h"

#include "Engine/Texture.h"
#include "Engine/Texture2D.h"

#include "TouchEngine/TED3D.h"

// macro to deal with COM calls inside a function that returns {} on failure
#define CHECK_HR_DEFAULT(COM_call)\
	{\
		HRESULT Res = COM_call;\
		if (FAILED(Res))\
		{\
			UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("`" #COM_call "` failed: 0x%X - %s"), Res, *GetComErrorDescription(Res)); \
			return false;\
		}\
	}

namespace UE::TouchEngine::D3DX12
{
	
	TSharedPtr<FExportedTextureD3D12> FExportedTextureD3D12::Create(const TSharedRef<FTouchTextureExporterD3D12>& InExporter, UTexture* InTexture)
	{
		if (!IsValid(InTexture))
		{
			return nullptr;
		}

		const TSharedPtr<FTouchFenceCache::FFenceData> CopyCompletedFence = InExporter->GetOrCreateOwnedFence_AnyThread();
		if (!CopyCompletedFence)
		{
			UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("Unable to get a fence to export texture '%s'"), *InTexture->GetName());
			return nullptr;
		}

		TSharedRef<FExportedTextureD3D12> ExportedTexture = MakeShared<FExportedTextureD3D12>(InExporter, CopyCompletedFence.ToSharedRef());

		FTextureResource* SourceTextureResource = InTexture->GetResource();
		
		ENQUEUE_RENDER_COMMAND(ExportedTextureD3D12CreateTexture)([SourceTextureResource, WeakThis = ExportedTexture->AsWeak()](FRHICommandListImmediate& RHICmdList) mutable
		{
			TSharedPtr<FExportedTextureD3D12> This = StaticCastSharedPtr<FExportedTextureD3D12>(WeakThis.Pin());
			if (!This)
			{
				return;
			}
			
			if (!SourceTextureResource)
			{
				UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("Texture '%s' has no resource"), *This->DebugName);
				return;
			}
			const FTextureRHIRef& SourceTextureRHI = SourceTextureResource->GetTextureRHI();
			if (!SourceTextureRHI.IsValid())
			{
				UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("Failed to retrieve RHI of texture '%s'"), *This->DebugName);
				return;
			}
			
			DECLARE_SCOPE_CYCLE_COUNTER(TEXT("      I.B.1.a [GT] Cook Frame - D3D12::CreateTexture"), STAT_TE_I_B_1_a_D3D, STATGROUP_TouchEngine);
			
			const FRHITextureDesc& ExistingTextureDesc = SourceTextureRHI->GetDesc();

			FRHITextureCreateDesc TextureDesc = FRHITextureCreateDesc::Create2D(
				*FString::Printf(TEXT("ExportedTextureD3D12 %s"), *This->DebugName),
				ExistingTextureDesc.Extent.X, ExistingTextureDesc.Extent.Y,
				ExistingTextureDesc.Format
			)
				.SetNumMips(ExistingTextureDesc.NumMips)
				.SetNumSamples(ExistingTextureDesc.NumSamples)
				.SetFlags(TexCreate_Shared | TexCreate_External);

			// D3D12 cannot create a render target in a format that does not support it, such as the block compressed formats Unreal uses for
			// imported textures by default (DXT1, DXT5, BC7...). Asking for one is a fatal RHI error, and copying into the texture does not need it.
			if (EnumHasAnyFlags(GPixelFormats[ExistingTextureDesc.Format].Capabilities, EPixelFormatCapabilities::RenderTarget))
			{
				TextureDesc.AddFlags(ETextureCreateFlags::RenderTargetable);
			}
			
			if (EnumHasAnyFlags(ExistingTextureDesc.Flags, ETextureCreateFlags::SRGB))
			{
				TextureDesc.AddFlags(ETextureCreateFlags::SRGB);
			}

			FTextureRHIRef NewRHI = RHICmdList.CreateTexture(TextureDesc);
			This->SetTextureRHI_RenderThread(NewRHI);
		});
		
		return ExportedTexture;
	}

	bool FExportedTextureD3D12::ShareTexture_RenderThread(const TSharedRef<FTextureShareD3D12SharedResourceSecurityAttributes>& SharedResourceSecurityAttributes)
	{
		DECLARE_SCOPE_CYCLE_COUNTER(TEXT("      I.B.1.s [GT] Cook Frame - D3D12::ShareTexture"), STAT_TE_I_B_1_s_D3D, STATGROUP_TouchEngine);

		if (GetTouchRepresentation_RenderThread())
		{
			// Already shared: the shared resource never changes, and TouchEngine recommends to keep the TETexture for as long as the resource is
			// reused, as it keeps its own objects for it. The new content is announced by TEInstanceAddTextureTransfer and TEInstanceLinkSetTextureValue.
			return true;
		}

		/** Used to handle the ID of the resource */
		const FGuid ResourceId = FGuid::NewGuid();
		const FString ResourceIdString = ResourceId.ToString(EGuidFormats::DigitsWithHyphensInBraces);

		HANDLE SharingHandle;
		{
			DECLARE_SCOPE_CYCLE_COUNTER(TEXT("      I.B.1.t [GT] Cook Frame - D3D12::ShareTexture - CreateSharedHandle"), STAT_TE_I_B_1_t_D3D, STATGROUP_TouchEngine);
			ID3D12Resource* ResolvedTexture = static_cast<ID3D12Resource*>(GetSharedTextureRHI_RenderThread()->GetTexture2D()->GetNativeResource());
			ID3D12Device* Device = static_cast<ID3D12Device*>(GDynamicRHI->RHIGetNativeDevice());
			{
				CHECK_HR_DEFAULT(Device->CreateSharedHandle(ResolvedTexture, *SharedResourceSecurityAttributes.Get(), GENERIC_ALL, *ResourceIdString, &SharingHandle))
			};
		}

		TED3DSharedTexture* SharedTexture;
		{
			DECLARE_SCOPE_CYCLE_COUNTER(TEXT("      I.B.1.u [GT] Cook Frame - D3D12::ShareTexture - TED3DSharedTextureCreate"), STAT_TE_I_B_1_u_D3D, STATGROUP_TouchEngine);
			SharedTexture = TED3DSharedTextureCreate(
				SharingHandle,
				TED3DHandleTypeD3D12ResourceNT,
				ToTypedDXGIFormat(GetSharedTextureRHI_RenderThread()->GetFormat(), EnumHasAnyFlags(GetSharedTextureRHI_RenderThread()->GetFlags(), ETextureCreateFlags::SRGB)),
				GetSharedTextureRHI_RenderThread()->GetSizeX(),
				GetSharedTextureRHI_RenderThread()->GetSizeY(),
				TETextureOriginTopLeft,
				kTETextureComponentMapIdentity,
				nullptr,
				nullptr
			);
			const void* NullPointer = nullptr;
			UE_LOG(LogTouchEngineTECalls, Log, TEXT("  TED3DSharedTextureCreate(textureHandle: '%p' [UE: '%s'], type: '%d', format: '%d', width: '%d', height: '%d', origin: '%s', map: '%s', callback: '%p', info: '%p') [Thread: '%s']  =>  Returned '%p'"),
				SharingHandle,
				*DebugName,
				TED3DHandleTypeD3D12ResourceNT,
				ToTypedDXGIFormat(GetSharedTextureRHI_RenderThread()->GetFormat(), EnumHasAnyFlags(GetSharedTextureRHI_RenderThread()->GetFlags(), ETextureCreateFlags::SRGB)),
				GetSharedTextureRHI_RenderThread()->GetSizeX(),
				GetSharedTextureRHI_RenderThread()->GetSizeY(),
				TEXT("TETextureOriginTopLeft"),
				*FString::Printf(TEXT("[r: %d, g: %d, b: %d, a: %d]"), kTETextureComponentMapIdentity.r, kTETextureComponentMapIdentity.g, kTETextureComponentMapIdentity.b, kTETextureComponentMapIdentity.a),
				NullPointer,
				NullPointer,
				*GetCurrentThreadStr(),
				SharedTexture
			)
		}

		// TouchEngine duplicates NT handles (see TED3DSharedTextureCreate in TED3D.h), so ours must be closed on both paths.
		// Leaving it open leaks one handle per export and keeps the GPU resource alive.
		CloseHandle(SharingHandle);

		if (!SharedTexture)
		{
			UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("TED3DSharedTextureCreate failed"));
			return false;
		}

		TouchObject<TED3DSharedTexture> TouchRepresentation;
		TouchRepresentation.take(SharedTexture);
		// TouchEngine passes this handle (its duplicate of ours) to TouchTextureCallback, to tell the representations apart
		void* EventHandle = TED3DSharedTextureGetHandle(SharedTexture);

		{
			DECLARE_SCOPE_CYCLE_COUNTER(TEXT("      I.B.1.v [GT] Cook Frame - D3D12::ShareTexture - TED3DSharedTextureSetCallback"), STAT_TE_I_B_1_u_D3D, STATGROUP_TouchEngine);
			SetTouchRepresentation_RenderThread(MoveTemp(TouchRepresentation), EventHandle,
				[this](const TouchObject<TETexture>& Texture)
				{
					TED3DSharedTexture* Casted = static_cast<TED3DSharedTexture*>(Texture.get());
					UE_LOG(LogTouchEngineD3D12RHI, VeryVerbose, TEXT("TED3DSharedTextureSetCallback( TETexture: %p, callback, FExportedTouchTexture: %p)"), Casted, this)
					TED3DSharedTextureSetCallback(Casted, TouchTextureCallback, this);
				});
		}
		return true;
	}

	FExportedTextureD3D12::FExportedTextureD3D12(const TSharedRef<FTouchTextureExporterD3D12>& InExporter, const TSharedRef<FTouchFenceCache::FFenceData>& InCopyCompletedFence)
		: WeakExporter(InExporter), CopyCompletedFence(InCopyCompletedFence)
	{}

	bool FExportedTextureD3D12::EnqueueTextureCopy(UTexture* SrcTexture)
	{
		if (!IsValid(SrcTexture))
		{
			return false;
		}
		
		// Captured now, on the thread that called GetTextureBackFromTE, rather than read later on the render thread
		ENQUEUE_RENDER_COMMAND(ExportedTouchTextureCopy)([SourceTextureResource = SrcTexture->GetResource(), WeakThis = SharedThis(this).ToWeakPtr(), WeakExporter = WeakExporter, TransferFromTE = GetTETextureTransferBackToUE()](FRHICommandListImmediate& RHICmdList)
		{
			const TSharedPtr<FExportedTextureD3D12> This = WeakThis.Pin();
			const TSharedPtr<FTouchTextureExporterD3D12> Exporter = StaticCastSharedPtr<FTouchTextureExporterD3D12>(WeakExporter.Pin());
			if (!This || !Exporter)
			{
				return;
			}
			if (!SourceTextureResource || !SourceTextureResource->GetTextureRHI() || !This->GetSharedTextureRHI_RenderThread())
			{
				UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("Unable to copy the texture to export to '%s': a texture has no RHI"), *This->DebugName);
				return;
			}
			FRHITexture* SourceRHI = SourceTextureResource->GetTextureRHI();
			FRHITexture* SharedRHI = This->GetSharedTextureRHI_RenderThread();
			// The pool matched the texture on the game thread. Texture streaming can have changed its render thread RHI since, and copying
			// a texture of another size or format is invalid: skip this copy (TouchEngine keeps the previous content).
			if (SourceRHI->GetDesc().Extent != SharedRHI->GetDesc().Extent || SourceRHI->GetFormat() != SharedRHI->GetFormat())
			{
				UE_LOG(LogTouchEngineD3D12RHI, Warning, TEXT("Skipped the copy of the texture to export to '%s': its size or format changed (texture streaming?)"), *This->DebugName);
				return;
			}
			
			if (TransferFromTE.Result == TEResultSuccess)
			{
				if (const Microsoft::WRL::ComPtr<ID3D12Fence> NativeFence = Exporter->GetOrCreateSharedFence(TransferFromTE.Semaphore))
				{
					RHICmdList.EnqueueLambda([NativeFence = NativeFence, WaitValue = TransferFromTE.WaitValue](FRHICommandListImmediate& RHICommandList)
					{
						// The fence is signalled by TouchEngine (another process), not by an Unreal CPU-side submit,
						// so there is nothing to gate submission on: pass nullptr for bHasSignalled (UE 5.9+).
						GetID3D12DynamicRHI()->RHIWaitManualFence(RHICommandList, NativeFence.Get(), WaitValue, nullptr);
					});
				}
			}

			RHICmdList.Transition(FRHITransitionInfo(SourceRHI, ERHIAccess::Unknown, ERHIAccess::CopySrc));
			RHICmdList.Transition(FRHITransitionInfo(SharedRHI, ERHIAccess::Unknown, ERHIAccess::CopyDest));
			RHICmdList.CopyTexture(SourceRHI, SharedRHI, FRHICopyTextureInfo());
			// Back to a read state, as Epic's TextureShare plugin does for its cross-process textures: the source for the rest of the frame,
			// and the shared texture for TouchEngine, which reads it from another process
			RHICmdList.Transition({
				FRHITransitionInfo(SourceRHI, ERHIAccess::CopySrc, ERHIAccess::SRVMask),
				FRHITransitionInfo(SharedRHI, ERHIAccess::CopyDest, ERHIAccess::SRVMask)
			});

			++This->CopyCompletedFence->LastValue;
			RHICmdList.EnqueueLambda([Fence = This->CopyCompletedFence->NativeFence, SignalValue = This->CopyCompletedFence->LastValue](FRHICommandListImmediate& RHICommandList)
			{
				// this is an async function, will not yet be signalled when this lambda is exited
				GetID3D12DynamicRHI()->RHISignalManualFence(RHICommandList, Fence.Get(), SignalValue);
			});
		});
		
		return true;
	}

	void FExportedTextureD3D12::TouchTextureCallback(void* Handle, TEObjectEvent Event, void* Info)
	{
		FExportedTextureD3D12* ExportedTexture = static_cast<FExportedTextureD3D12*>(Info);
		ExportedTexture->OnTouchTextureUseUpdate(Handle, Event, Info);
	}
}
