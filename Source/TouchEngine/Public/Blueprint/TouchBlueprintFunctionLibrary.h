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
#include "Engine/TouchVariables.h"
#include "Engine/Util/TouchErrorLog.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TouchBlueprintFunctionLibrary.generated.h"

struct FTouchEngineDynamicVariableStruct;
class UTexture;
class UTexture2D;
class UDEPRECATED_TouchEngineCHOPMinimal;
class UTouchEngineComponentBase;
class UTouchEngineDAT;
class UTouchEngineInfo;

/**
 * The Blueprint functions that work with the values of TouchEngine: CHOPs and textures.
 * It also has the functions that the Get and Set TouchEngine Parameter, Input and Output nodes call, one for each type of value.
 */
UCLASS()
class TOUCHENGINE_API UTouchBlueprintFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// Returns a pointer to the appropriate setter UFunction based on type name, struct name, and if the value is an array
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static UFunction* FindSetterByType(FName InType, bool IsArray, FName StructName);

	// Returns a pointer to the appropriate getter UFunction based on type name, struct name, and if the value is an array
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static UFunction* FindGetterByType(FName InType, bool IsArray, FName StructName);

	// Returns a pointer to the appropriate input getter UFunction based on type name, struct name, and if the value is an array
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static UFunction* FindInputGetterByType(FName InType, bool IsArray, FName StructName);


	// Setters for TouchEngine dynamic variables accessed through the Set TouchEngine Parameter and Set TouchEngine Input K2 Nodes.
	// They return false, and log why, if there is no variable of that name or if it is of another type.
	// Prefix is "p/" for a parameter, "i/" for an input and "o/" for an output. It is ignored if VarName already starts with one of them.

	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetFloatByName(UTouchEngineComponentBase* Target, FString VarName, float Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetFloatArrayByName(UTouchEngineComponentBase* Target, FString VarName, TArray<float> Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetIntByName(UTouchEngineComponentBase* Target, FString VarName, int32 Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetInt64ByName(UTouchEngineComponentBase* Target, FString VarName, int64 Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetIntArrayByName(UTouchEngineComponentBase* Target, FString VarName, TArray<int> Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetBoolByName(UTouchEngineComponentBase* Target, FString VarName, bool Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetNameByName(UTouchEngineComponentBase* Target, FString VarName, FName Value, FString Prefix);
	/**
	 * Set a texture by Name 
	 * @param Target The Component holding the input
	 * @param VarName The name of the Texture input
	 * @param Value The Value of the texture input
	 * @param Prefix 
	 */
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetTextureByName(UTouchEngineComponentBase* Target, FString VarName, UTexture* Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetClassByName(UTouchEngineComponentBase* Target, FString VarName, class UClass* Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetByteByName(UTouchEngineComponentBase* Target, FString VarName, uint8 Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetStringByName(UTouchEngineComponentBase* Target, FString VarName, FString Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetStringArrayByName(UTouchEngineComponentBase* Target, FString VarName, TArray<FString> Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetTextByName(UTouchEngineComponentBase* Target, FString VarName, FText Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetColorByName(UTouchEngineComponentBase* Target, FString VarName, FColor Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetLinearColorByName(UTouchEngineComponentBase* Target, FString VarName, FLinearColor Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetVectorByName(UTouchEngineComponentBase* Target, FString VarName, FVector Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetVector2DByName(UTouchEngineComponentBase* Target, FString VarName, FVector2D Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetVector4ByName(UTouchEngineComponentBase* Target, FString VarName, FVector4 Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetEnumByName(UTouchEngineComponentBase* Target, FString VarName, uint8 Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetChopByName(UTouchEngineComponentBase* Target, FString VarName, const FTouchEngineCHOP& Value, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool SetChopChannelByName(UTouchEngineComponentBase* Target, FString VarName, const FTouchEngineCHOPChannel& Value, FString Prefix);

	// Getters for TouchEngine dynamic variables accessed through the Get TouchEngine Output K2 Node.
	// They also return false when TouchEngine has not given a value to the output yet, which is not logged.

	/**
	 * @param Value A texture valid for this frame and only until it is updated in a future cook. If you want to keep the texture for longer, see `Keep Frame Texture` 
	 */
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetTextureByName(UTouchEngineComponentBase* Target, FString VarName, UPARAM(DisplayName = "Frame Texture") UTexture*& Value, int64& FrameLastUpdated, FString Prefix);
	/**
	 * @param Value A texture valid for this frame and only until it is updated in a future cook. If you want to keep the texture for longer, see `Keep Frame Texture` 
	 */
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetTexture2DByName(UTouchEngineComponentBase* Target, FString VarName, UPARAM(DisplayName = "Frame Texture") UTexture2D*& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetStringArrayByName(UTouchEngineComponentBase* Target, FString VarName, UTouchEngineDAT*& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetFloatArrayByName(UTouchEngineComponentBase* Target, FString VarName, TArray<float>& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetStringByName(UTouchEngineComponentBase* Target, FString VarName, FString& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetFloatByName(UTouchEngineComponentBase* Target, FString VarName, float& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetCHOPByName(UTouchEngineComponentBase* Target, FString VarName, FTouchEngineCHOP& Value, int64& FrameLastUpdated, FString Prefix);


	// Get the latest value given to a parameter or an input. Accessed through the Get TouchEngine Parameter and Get TouchEngine Input K2 Nodes

	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetFloatInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, float& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetFloatArrayInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, TArray<float>& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetDoubleArrayInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, TArray<double>& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetIntInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, int32& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetInt64InputLatestByName(UTouchEngineComponentBase* Target, FString VarName, int64& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetIntArrayInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, TArray<int>& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetBoolInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, bool& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetNameInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FName& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetTextureInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, UTexture*& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetTexture2DInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, UTexture2D*& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetClassInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, class UClass*& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetByteInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, uint8& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetStringInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FString& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetStringArrayInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, TArray<FString>& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetTextInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FText& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetColorInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FColor& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetLinearColorInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FLinearColor& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetVectorInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FVector& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetVector4InputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FVector4& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetVector2DInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FVector2D& Value, int64& FrameLastUpdated, FString Prefix);
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetEnumInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, uint8& Value, int64& FrameLastUpdated, FString Prefix);
	/** The CHOP last given to a CHOP input, with the channel names it was given. */
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetCHOPInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FTouchEngineCHOP& Value, int64& FrameLastUpdated, FString Prefix);
	/** The first channel of the CHOP last given to a CHOP input, the counterpart of setting the input from a single channel. False if it has no channel. */
	UFUNCTION(meta = (BlueprintInternalUseOnly = "true"), BlueprintCallable, Category = "TouchEngine")
	static bool GetCHOPChannelInputLatestByName(UTouchEngineComponentBase* Target, FString VarName, FTouchEngineCHOPChannel& Value, int64& FrameLastUpdated, FString Prefix);

	/**
	 * Force the recreation of the internal Texture Samplers based on the current value of the Texture Filter, AddressX, AddressY, AddressZ, and MipBias.
	 * This can be called on any type of textures (even the ones not created by TouchEngine), but it might not work on all types if they have specific implementations.
	 * @param Texture The texture to update, for example one returned by Get TouchEngine Output after its Filter was changed
	 * @return true if the operation was successful (the Texture and its resource were valid)
	 */
	UFUNCTION(BlueprintCallable, Category = "TouchEngine|TOP", meta=(Keywords="Sampler Filter"))
	static bool RefreshTextureSampler(UTexture* Texture);

	// Converters

	/**
	 * Helper function that converts a CHOP to a debug string.
	 * Useful for debugging but can be performance heavy for CHOPs with a lot of Channels and/or Samples.
	 * Shouldn't be used outside of the debugging context.
	 * @param InChop The CHOP to describe
	 * @return The name and the values of each channel
	 */
	UFUNCTION(BlueprintPure, meta = (DisplayName = "CHOP To Debug String", CompactNodeTitle = "->", BlueprintAutocast), Category = "TouchEngine|Debug")
	static FString Conv_TouchEngineCHOPToString(const FTouchEngineCHOP& InChop);
	/**
	 * Helper function that converts a CHOP Channel to a debug string.
	 * Useful for debugging but can be performance heavy for CHOPs with a lot of Channels and/or Samples.
	 * Shouldn't be used outside of the debugging context.
	 * @param InChopChannel The channel to describe
	 * @return The name and the values of the channel
	 */
	UFUNCTION(BlueprintPure, meta = (DisplayName = "CHOP Channel To Debug String", CompactNodeTitle = "->", BlueprintAutocast), Category = "TouchEngine|Debug")
	static FString Conv_TouchEngineCHOPChannelToString(const FTouchEngineCHOPChannel& InChopChannel);

	// FTouchEngineCHOP Functions

	/**
	 * Checks if a CHOP can be sent with Set TouchEngine Input. A CHOP is valid when all its channels have the same number of samples.
	 * A CHOP with no channels, or with only empty channels, is valid. The CHOPs returned by Get TouchEngine Output are always valid.
	 * @param InChop The CHOP to check
	 * @return true if the CHOP is valid
	 */
	UFUNCTION(BlueprintPure, meta = (DisplayName = "Is CHOP Input Valid", CompactNodeTitle = "Is CHOP Input Valid?"), Category = "TouchEngine|CHOP")
	static bool IsValidCHOP(const FTouchEngineCHOP& InChop);

	/**
	 * Returns the number of channels in a CHOP. Same as breaking the CHOP and getting the length of its Channels array.
	 * @param InChop The CHOP to read
	 * @return The number of channels
	 */
	UFUNCTION(BlueprintPure, Category = "TouchEngine|CHOP")
	static int32 GetNumChannels(const FTouchEngineCHOP& InChop);
	/**
	 * Returns the number of samples in each channel of a CHOP. Same as getting the length of the Values array of the first channel.
	 * All the channels only have the same number of samples if the CHOP is valid.
	 * @param InChop The CHOP to read
	 * @return The number of samples, or 0 if the CHOP has no channel
	 */
	UFUNCTION(BlueprintPure, Category = "TouchEngine|CHOP")
	static int32 GetNumSamples(const FTouchEngineCHOP& InChop);
	
	/**
	 * Returns the channel of a CHOP at the given index, from 0. Same as breaking the CHOP and getting an element of its Channels array.
	 * If there is no such channel, the channel returned has no name and no values.
	 * @param InChop The CHOP to read
	 * @param InIndex The index of the channel, from 0
	 * @param OutChannel The channel
	 */
	UFUNCTION(BlueprintPure, Category = "TouchEngine|CHOP")
	static void GetChannel(UPARAM(Ref) FTouchEngineCHOP& InChop, const int32 InIndex, FTouchEngineCHOPChannel& OutChannel);
	
	/**
	 * Returns the first channel of a CHOP that has the given name.
	 * The return value is false if there is no such channel. The channel returned then has no name and no values.
	 * @param InChop The CHOP to read
	 * @param InChannelName The name of the channel in TouchDesigner, for example tx
	 * @param OutChannel The channel
	 * @return true if the CHOP has a channel of that name
	 */
	UFUNCTION(BlueprintPure, Category = "TouchEngine|CHOP")
	static bool GetChannelByName(UPARAM(Ref) FTouchEngineCHOP& InChop, const FString& InChannelName, FTouchEngineCHOPChannel& OutChannel);

	/**
	 * Removes all the channels and samples of a CHOP.
	 * @param InChop The CHOP to empty
	 */
	UFUNCTION(BlueprintCallable, meta = (DisplayName = "CHOP Clear", CompactNodeTitle = "CHOP Clear"), Category = "TouchEngine|CHOP")
	static void ClearCHOP(UPARAM(Ref) FTouchEngineCHOP& InChop);


private:
	/** Returns the dynamic variable with the identifier in the TouchEngineComponent if possible. If the Variable is found, this also means that the given Target was not null. */
	static FTouchEngineDynamicVariableStruct* TryGetDynamicVariable(UTouchEngineComponentBase* Target, const FString& VarName, const FString& Prefix);
	/** Logs an error in the given UTouchEngineComponentBase struct */
	static void LogTouchEngineError(const UTouchEngineComponentBase* Target, UE::TouchEngine::FTouchErrorLog::EErrorType ErrorType, const FString& VarName, const FName& FunctionName, const FString& AdditionalDescription = FString());
};
