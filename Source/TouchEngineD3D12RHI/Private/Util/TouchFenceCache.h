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

#pragma once

#include "CoreMinimal.h"
#include "Rendering/Importing/TouchTextureImporter.h"
#include "Containers/Queue.h"
#include "Util/TouchEngineStatsGroup.h"

#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include <wrl/client.h>
#include "d3d12.h"
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

#include <atomic>

namespace UE::TouchEngine::D3DX12
{
	class FTouchFenceCache : public TSharedFromThis<FTouchFenceCache>
	{
	public:
		
		template<typename T>
		using TComPtr = Microsoft::WRL::ComPtr<T>;
		
		struct FFenceData
		{
			TComPtr<ID3D12Fence> NativeFence;
			TouchObject<TED3DSharedFence> TouchFence;
			uint64 LastValue;
			FString DebugName;
		};

		FTouchFenceCache(ID3D12Device* Device);
		~FTouchFenceCache();

		/**
		 * Gets or associates a (new) ID3D12Fence with the semaphore's handle.
		 * 
		 * The primary use case is for reusing fences for semaphores retrieved by TEInstanceGetTextureTransfer.
		 */
		TComPtr<ID3D12Fence> GetOrCreateSharedFence(const TouchObject<TESemaphore>& Semaphore);
		TComPtr<ID3D12Fence> GetSharedFence(HANDLE Handle) const;

		/**
		 * Gets or reuses a DX12 fence object that can be passed to TE. Once this pointer is reset and TE has seized using the semaphore,
		 * it is returned to the pool of available fences.
		 *
		 * The primary use case is for passing to TEInstanceAddTextureTransfer.
		 */
		TSharedPtr<FFenceData> GetOrCreateOwnedFence_AnyThread(bool bForceNewFence = false);
		
		/**
		 * To be called before destruction, once nothing uses the fences anymore (the exporter and the importer are suspended), to ensure
		 * that all the fences have fired their callbacks before we destroy this class.
		 * The future completes once TouchEngine has released every fence, or after ReleaseFencesTimeoutSeconds. It never completes
		 * inside a TouchEngine callback or while this class holds a lock: its continuations can destroy this object.
		 */
		TFuture<FTouchSuspendResult> ReleaseFences();

	private:

		struct FSharedFenceData : FFenceData
		{};

		class FOwnedFenceData
		{
			TSharedRef<FFenceData> FenceData;

			/** Guards the state below: TouchEngine callbacks and the thread dropping Unreal's last reference both update it. Never held while taking another lock. */
			mutable FCriticalSection StateMutex;
			TOptional<TEObjectEvent> Usage;
			bool bUsedByUnreal = true;
			/** True while the fence is in ReadyForUsage, so that it is never queued, and so never handed out, twice. */
			bool bQueuedForReuse = false;

			/** Claims the fence for ReadyForUsage if neither Unreal nor TouchEngine uses it and it is not queued yet. StateMutex must be held. */
			bool TryClaimForReuse_Locked();

		public:

			FOwnedFenceData(TSharedRef<FFenceData> FenceData)
				: FenceData(MoveTemp(FenceData))
			{}
			~FOwnedFenceData();

			/** Unreal dropped its last reference to the fence. Returns true if the caller must now add the fence to ReadyForUsage. */
			bool ReleasedByUnreal();
			/** TouchEngine sent an event for the fence. Returns true if the caller must now add the fence to ReadyForUsage. */
			bool UpdateTouchUsage(TEObjectEvent NewUsage);
			/** The fence was taken out of ReadyForUsage and is about to be handed to a new Unreal user. */
			void MarkReused();
			TOptional<TEObjectEvent> GetTouchUsage() const;

			TSharedRef<FFenceData> GetFenceData() const { return FenceData; }
			TSharedRef<FFenceData>& GetFenceData() { return FenceData; } 
		};
		
		ID3D12Device* Device;
		
		mutable FCriticalSection SharedFencesMutex; // mutable for const functions
		/** Created using GetOrCreateSharedFence */
		TMap<HANDLE, FSharedFenceData> SharedFences;

		/** Only used for debug names */
		std::atomic<uint64> LastCreatedID = 0;

		/** Created using CreateUnrealOwnedFence */
		TMap<HANDLE, TSharedRef<FOwnedFenceData>> OwnedFences;
		FCriticalSection OwnedFencesMutex;
		/**
		 * When a fence is ready to be reused, it will be enqueued here.
		 * Not capped: every owned fence stays alive in OwnedFences until shutdown anyway, so a cap only stopped fences from being reused,
		 * and new ones were created instead. Uncapped, the pool never holds more fences than were in use at the same time.
		 */
		TQueue<TSharedPtr<FOwnedFenceData>> ReadyForUsage;
		FCriticalSection ReadyForUsageMutex;
		
		TSharedPtr<FOwnedFenceData> CreateOwnedFence_AnyThread();
		
		static void	SharedFenceCallback(HANDLE Handle, TEObjectEvent Event, void* TE_NULLABLE Info);
		static void	OwnedFenceCallback(HANDLE Handle, TEObjectEvent Event, void* TE_NULLABLE Info);
		
		/** Called when a fence receives the event TEObjectEventRelease from TouchEngine. Must be called without holding any lock of this class. */
		void OnFenceReleasedByTouchEngine();
		/**
		 * True once TouchEngine has released every fence: shared fences are removed on their Release event, and owned fences record it.
		 * Takes SharedFencesMutex, then OwnedFencesMutex. Lock order: ReleaseFencesPromiseMutex, SharedFencesMutex, OwnedFencesMutex.
		 */
		bool AreAllFencesReleased(bool bLogRemaining = false);
		/** Completes ReleaseFencesPromise on a background task, if it is still pending and bOnlyIfAllReleased allows it */
		void TryCompleteReleaseFences(bool bOnlyIfAllReleased);

		/** How long ReleaseFences waits for TouchEngine to release the fences, before it completes anyway */
		static constexpr float ReleaseFencesTimeoutSeconds = 10.f;

		FCriticalSection ReleaseFencesPromiseMutex;
		/** Set by ReleaseFences, and moved out (so completed once) when the fences are released or after the timeout */
		TOptional<TPromise<FTouchSuspendResult>> ReleaseFencesPromise;

		std::atomic<bool> bIsGettingDestroyed = false;

		/**
		 * Set when ReleaseFences times out. TouchEngine still holds some fences, whose callbacks point to this object, and our references to them
		 * are gone, so the callbacks cannot be cleared: this object is kept alive (leaked) so that those callbacks stay safe.
		 */
		TSharedPtr<FTouchFenceCache> KeepAliveForTouchEngineCallbacks;
	};

}

