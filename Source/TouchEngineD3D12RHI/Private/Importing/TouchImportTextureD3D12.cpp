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

#include "Importing/TouchImportTextureD3D12.h"

#include "D3D12TouchUtils.h"
#include "ID3D12DynamicRHI.h"
#include "Logging.h"
#include "TouchTextureImporterD3D12.h"
#include "Tasks/Task.h"
#include "TouchEngine/TED3D.h"
#include "Util/TouchEngineStatsGroup.h"

namespace UE::TouchEngine::D3DX12
{
	TSharedPtr<FTouchImportTextureD3D12> FTouchImportTextureD3D12::CreateTexture_RenderThread(ID3D12Device* Device, const TED3DSharedTexture* Shared, TSharedRef<FTouchFenceCache> FenceCache)
	{
		DECLARE_SCOPE_CYCLE_COUNTER(TEXT("      III.A.2.a [RT] Link Texture Import - CreateTexture"), STAT_TE_III_A_2_a_D3D, STATGROUP_TouchEngine);
		const HANDLE Handle = TED3DSharedTextureGetHandle(Shared);
		check(TED3DSharedTextureGetHandleType(Shared) == TED3DHandleTypeD3D12ResourceNT);
		Microsoft::WRL::ComPtr<ID3D12Resource> Resource;
		{
			DECLARE_SCOPE_CYCLE_COUNTER(TEXT("        III.A.2.a.1 [RT] Link Texture Import - CreateTexture - OpenSharedHandle"), STAT_TE_III_A_2_a_1_D3D, STATGROUP_TouchEngine);
			const HRESULT SharedHandleResult = Device->OpenSharedHandle(Handle, IID_PPV_ARGS(&Resource));
			if (FAILED(SharedHandleResult))
			{
				return nullptr;
			}
		}

		// The format TouchEngine gives is typed, while the resource can be typeless (B8G8R8A8_TYPELESS for example). The Unreal texture
		// we copy into is created from TouchEngine's format (FTouchTextureImporterD3D12::GetTextureMetaData), so use it here too:
		// with the resource's format, a typeless one gave a different or unknown EPixelFormat, and lost the sRGB flag.
		const DXGI_FORMAT TouchFormat = TED3DSharedTextureGetFormat(Shared);
		const DXGI_FORMAT DXFormat = TouchFormat != DXGI_FORMAT_UNKNOWN ? TouchFormat : Resource->GetDesc().Format;

		FTextureRHIRef SrcRHI;
		{
			DECLARE_SCOPE_CYCLE_COUNTER(TEXT("        III.A.2.a.2 [RT] Link Texture Import - CreateTexture - RHICreateTexture2DFromResource"), STAT_TE_III_A_2_a_2_D3D, STATGROUP_TouchEngine);
			bool IsSRGB;
			const EPixelFormat Format = ConvertD3FormatToPixelFormat(DXFormat, IsSRGB);
			if (Format == PF_Unknown)
			{
				UE_LOG(LogTouchEngineD3D12RHI, Error, TEXT("TouchEngine output texture has the DXGI format %d, which is not supported"), static_cast<int32>(DXFormat));
				return nullptr;
			}
			ID3D12DynamicRHI* DynamicRHI = static_cast<ID3D12DynamicRHI*>(GDynamicRHI);
			ETextureCreateFlags Flags = TexCreate_Shared;
			if (IsSRGB)
			{
				Flags |= ETextureCreateFlags::SRGB;
			}
			SrcRHI = DynamicRHI->RHICreateTexture2DFromResource(Format, Flags, FClearValueBinding::None, Resource.Get()).GetReference();
		}
		
		const TSharedPtr<FTouchFenceCache::FFenceData> ReleaseMutexSemaphore = FenceCache->GetOrCreateOwnedFence_AnyThread();
		if (!ReleaseMutexSemaphore)
		{
			return nullptr;
		}

		return MakeShared<FTouchImportTextureD3D12>(
			SrcRHI,
			MoveTemp(Resource),
			DXFormat,
			MoveTemp(FenceCache),
			ReleaseMutexSemaphore.ToSharedRef()
		);
	}

	FTouchImportTextureD3D12::FTouchImportTextureD3D12(
		const FTextureRHIRef& TextureRHI,
		Microsoft::WRL::ComPtr<ID3D12Resource> SourceResource,
		DXGI_FORMAT InFormat,
		TSharedRef<FTouchFenceCache> FenceCache,
		TSharedRef<FTouchFenceCache::FFenceData> ReleaseMutexSemaphore
		)
		: DestTextureRHI(TextureRHI)
		, SourceResource(MoveTemp(SourceResource))
		, Format(InFormat)
		, FenceCache(MoveTemp(FenceCache))
		, ReleaseMutexSemaphore(MoveTemp(ReleaseMutexSemaphore))
	{}

	FTextureMetaData FTouchImportTextureD3D12::GetTextureMetaData() const
	{
		const D3D12_RESOURCE_DESC TextureDesc = SourceResource->GetDesc();
		FTextureMetaData Result;
		Result.SizeX = TextureDesc.Width;
		Result.SizeY = TextureDesc.Height;
		Result.PixelFormat = ConvertD3FormatToPixelFormat(Format, Result.IsSRGB);
		return Result;
	}

	bool FTouchImportTextureD3D12::IsCurrentCopyDone()
	{
		return (ReleaseMutexSemaphore->NativeFence.Get() && ReleaseMutexSemaphore->NativeFence->GetCompletedValue() >= ReleaseMutexSemaphore->LastValue);
	}

	bool FTouchImportTextureD3D12::AcquireMutex(const FTouchCopyTextureArgs& CopyArgs, const TouchObject<TESemaphore>& Semaphore, uint64 WaitValue)
	{
		if (const TComPtr<ID3D12Fence> Fence = FenceCache->GetOrCreateSharedFence(Semaphore))
		{
			// Through the command list, like the exporter, so that the GPU waits after the commands recorded before (ID3D12CommandQueue::Wait from the
			// render thread was queued ahead of the commands not submitted yet). TouchEngine can be waiting for one of them before it signals this
			// fence, for example our release of this texture after the previous copy: queued ahead of it, the wait never ended.
			CopyArgs.RHICmdList.EnqueueLambda([Fence, WaitValue](FRHICommandListImmediate& RHICommandList)
			{
				// The fence is signalled by TouchEngine (another process), not by an Unreal CPU-side submit,
				// so there is nothing to gate submission on: pass nullptr for bHasSignalled (UE 5.9+).
				GetID3D12DynamicRHI()->RHIWaitManualFence(RHICommandList, Fence.Get(), WaitValue, nullptr);
			});
			return true;
		}

		UE_LOG(LogTouchEngineD3D12RHI, Warning, TEXT("FTouchPlatformTextureD3D12: Failed to wait on ID3D12Fence"));
		return false;
	}

	void FTouchImportTextureD3D12::ReleaseMutex_RenderThread(const FTouchCopyTextureArgs& CopyArgs, const TouchObject<TESemaphore>& Semaphore, FTextureRHIRef& SourceTexture)
	{
		// Above every value already signalled or queued for this fence, which other textures can share (see FTouchFenceCache): a lower value
		// would make the fence go back, or be reached before this copy is done. Captured now, as the next import can change LastValue first.
		FTouchFenceCache::FFenceData& FenceData = ReleaseMutexSemaphore.Get();
		const uint64 CompletedValue = FenceData.NativeFence->GetCompletedValue();
		if (CompletedValue != TNumericLimits<uint64>::Max()) // returned after a device removal
		{
			FenceData.LastValue = FMath::Max(FenceData.LastValue, CompletedValue);
		}
		const uint64 SignalValue = ++FenceData.LastValue;

		CopyArgs.RHICmdList.EnqueueLambda([CopyArgs, Fence = ReleaseMutexSemaphore.ToSharedPtr(), SignalValue, SourceTexture, DestTexture = CopyArgs.TargetRHI](FRHICommandListImmediate& RHICommandList)
		{
			ID3D12DynamicRHI* RHI = GetID3D12DynamicRHI();
			if (Fence && Fence->NativeFence.Get() && RHI)
			{
				UE_LOG(LogTouchEngineD3D12RHI, Verbose, TEXT("ReleaseMutex_RenderThread  => NativeFence Valid? %s , Address: %p, SignalValue: %llu"), Fence->NativeFence.Get() ? TEXT("Non Null") : TEXT("NULL"), Fence->NativeFence.GetAddressOf(), SignalValue);
				RHI->RHISignalManualFence(RHICommandList, Fence->NativeFence.Get(), SignalValue);
				TEInstanceAddTextureTransfer(CopyArgs.RequestParams.Instance, CopyArgs.RequestParams.TETexture.get(), Fence->TouchFence, SignalValue);
			}
		});
		
	}

	void FTouchImportTextureD3D12::CopyTexture_RenderThread(FRHICommandListImmediate& RHICmdList, const FTextureRHIRef SrcTexture, const FTextureRHIRef DstTexture, TSharedRef<FTouchTextureImporter> Importer)
	{
		if (!SrcTexture.IsValid() || !DstTexture.IsValid() || SrcTexture->GetFormat() != DstTexture->GetFormat() || SrcTexture->GetSizeXY() != DstTexture->GetSizeXY())
		{
			// Skipped rather than a crash: the caller still gives the texture back to TouchEngine. Logged once, as it happens every frame.
			static std::atomic<bool> bLogged = false;
			UE_CLOG(!bLogged.exchange(true), LogTouchEngineD3D12RHI, Error, TEXT("Unable to copy a TouchEngine output: the source (%s) and destination (%s) textures do not match"),
				SrcTexture.IsValid() ? GetPixelFormatString(SrcTexture->GetFormat()) : TEXT("null"),
				DstTexture.IsValid() ? GetPixelFormatString(DstTexture->GetFormat()) : TEXT("null"));
			return;
		}
		
		RHICmdList.Transition(FRHITransitionInfo(SrcTexture, ERHIAccess::Unknown, ERHIAccess::CopySrc));
		RHICmdList.Transition(FRHITransitionInfo(DstTexture, ERHIAccess::Unknown, ERHIAccess::CopyDest));
		RHICmdList.CopyTexture(SrcTexture, DstTexture, FRHICopyTextureInfo());
		// Both back to a read state, as Epic's TextureShare plugin does: TouchEngine gets its texture back after this
		RHICmdList.Transition({
			FRHITransitionInfo(SrcTexture, ERHIAccess::CopySrc, ERHIAccess::SRVMask),
			FRHITransitionInfo(DstTexture, ERHIAccess::CopyDest, ERHIAccess::SRVMask)
		});
	}
}
