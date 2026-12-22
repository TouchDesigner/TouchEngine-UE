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
#include "Async/Future.h"
#include "Misc/Optional.h"
#include "Rendering/TouchSuspendResult.h"

#include <atomic>

namespace UE::TouchEngine
{
	/**
	 * Helps you track latent tasks. Provides a Suspend function which executes the returned future when all running tasks are done.
	 * Thread-safe: tasks can start and finish on any thread, and Suspend can run while they do.
	 */
	class FTaskSuspender
	{
	public:

		using FTaskTracker = TSharedPtr<void>;

		/**
		 * Increments the task count, and decrements it when the returned tracker is destroyed.
		 * @return A null tracker once Suspend has been called: the caller must not start the task.
		 * Check the result instead of calling IsSuspended first, which can change in between.
		 */
		FTaskTracker StartTask()
		{
			FScopeLock Lock(&PromiseMutex);
			if (bWasSuspended)
			{
				return nullptr;
			}
			++NumberTasks;
			// The object is only there so the tracker tests as valid: the deleter never deletes it
			return MakeShareable<void>(static_cast<void*>(this), [this](void*)
			{
				FinishTask();
			});
		}

		/** @return A future that completes once every task started before this call has finished. Call it once. */
		TFuture<FTouchSuspendResult> Suspend()
		{
			FScopeLock Lock(&PromiseMutex);
			check(!bWasSuspended);
			bWasSuspended = true;

			if (NumberTasks == 0)
			{
				return MakeFulfilledPromise<FTouchSuspendResult>(FTouchSuspendResult{}).GetFuture();
			}

			SuspensionPromise.Emplace();
			return SuspensionPromise->GetFuture();
		}

		bool IsSuspended() const
		{
			return bWasSuspended;
		}

	private:

		void FinishTask()
		{
			TOptional<TPromise<FTouchSuspendResult>> PromiseToFulfil;
			{
				FScopeLock Lock(&PromiseMutex);
				check(NumberTasks > 0);
				--NumberTasks;
				if (NumberTasks == 0 && SuspensionPromise.IsSet())
				{
					PromiseToFulfil = MoveTemp(SuspensionPromise);
					SuspensionPromise.Reset();
				}
			}
			// Outside the lock, and nothing of this object is used after: the continuations run inline and can destroy the owner
			if (PromiseToFulfil.IsSet())
			{
				PromiseToFulfil->SetValue(FTouchSuspendResult{});
			}
		}

		/** Guarded by PromiseMutex */
		uint32 NumberTasks = 0;
		mutable FCriticalSection PromiseMutex;

		/** Written under PromiseMutex, read without it */
		std::atomic<bool> bWasSuspended = false;
		/** Guarded by PromiseMutex */
		TOptional<TPromise<FTouchSuspendResult>> SuspensionPromise;
	};
}
