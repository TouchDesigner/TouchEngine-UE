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
#include "Blueprint/TouchEngineInputFrameData.h"
#include "Engine/Util/CookFrameData.h"
#include "TouchEngineTestListener.generated.h"

/** Records what On End Frame gives, for the automation tests: a dynamic delegate can only call a function of a UObject */
UCLASS(Transient, NotBlueprintable, HideDropdown)
class UTouchEngineTestListener : public UObject
{
	GENERATED_BODY()

public:
	struct FEndedFrame
	{
		bool bIsSuccessful;
		ECookFrameResult Result;
		FTouchEngineOutputFrameData Data;
	};
	TArray<FEndedFrame> Frames;

	int32 Count(const ECookFrameResult Result) const
	{
		return Frames.FilterByPredicate([Result](const FEndedFrame& Frame) { return Frame.Result == Result; }).Num();
	}

	/** Has to be bound to On End Frame of the component. The event is protected as it is only meant for Blueprints, so it is found by name. */
	void Bind(UObject* Component)
	{
		FScriptDelegate Delegate;
		Delegate.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(UTouchEngineTestListener, OnEndFrame));
		FindFProperty<FMulticastDelegateProperty>(Component->GetClass(), TEXT("OnEndFrame"))->AddDelegate(MoveTemp(Delegate), Component);
	}

private:
	UFUNCTION()
	void OnEndFrame(bool IsSuccessful, ECookFrameResult Result, const FTouchEngineOutputFrameData& FrameData)
	{
		Frames.Add({ IsSuccessful, Result, FrameData });
	}
};
