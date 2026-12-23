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
#include "Components/ActorComponent.h"
#include "TouchEngineDynamicVariableStruct.h"
#include "Engine/TouchEngine.h"
#include "Engine/Util/CookFrameData.h"
#include "TouchEngineComponent.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogTouchEngineComponent, Display, All)

class UTouchEngineInfo;
class UToxAsset;

namespace UE::TouchEngine
{
	struct FCachedToxFileInfo;
	struct FCookFrameResult;
}


DECLARE_MULTICAST_DELEGATE(FOnToxStartedLoading_Native)
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnToxStartedLoading);

DECLARE_MULTICAST_DELEGATE(FOnToxLoaded_Native)
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnToxLoaded);

DECLARE_MULTICAST_DELEGATE(FOnToxReset_Native);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnToxReset);

DECLARE_MULTICAST_DELEGATE_OneParam(FOnToxFailedLoad_Native, const FString& /*ErrorMessage*/);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnToxFailedLoad, const FString&, ErrorMessage);

DECLARE_MULTICAST_DELEGATE(FOnToxUnloaded_Native)
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnToxUnloaded);


DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStartFrame, const FTouchEngineInputFrameData&, FrameData);
// The comment after FrameData was the only way found to give comments to event parameters
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnEndFrame,	bool, IsSuccessful,	ECookFrameResult, Result, const FTouchEngineOutputFrameData&, FrameData
	/* @param IsSuccessful Returns true if Result == Success and if FrameData.WasFrameDropped == false */);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBeginPlay);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FEndPlay);

/*
* The different cook modes the TouchEngine component can run in
*/
UENUM(BlueprintType)
enum class ETouchEngineCookMode : uint8
{
	/** Unreal waits for each cook, so the outputs are those of the current tick. TouchEngine's time follows Unreal's. A slow tox file slows Unreal down. */
	Synchronized = 0			UMETA(DisplayName = "Synchronized"),
	/** Unreal does not wait, so the outputs usually arrive on a later tick. TouchEngine's time follows Unreal's. */
	DelayedSynchronized = 1		UMETA(DisplayName = "Delayed Synchronized"),
	/** Unreal does not wait, so the outputs usually arrive on a later tick. TouchEngine runs on its own time. */
	Independent = 2				UMETA(DisplayName = "Independent"),
	Max							UMETA(Hidden)
};

/** Not used anymore. Kept to load the components saved with older versions of the plugin. */
UENUM(BlueprintType)
enum class ETouchEngineSendMode : uint8
{
	/** Not used anymore */
	EveryFrame = 0		UMETA(DisplayName = "Every Frame"),
	/** Not used anymore */
	OnAccess = 1		UMETA(DisplayName = "On Access"),
	Max					UMETA(Hidden)
};


/*
* Loads a tox file, a component made in TouchDesigner, and runs it in TouchEngine: sends it parameters, CHOPs, DATs and textures, and gets its outputs back.
* Set the Tox Asset, wait for On Tox Loaded, then use the Set TouchEngine Parameter, Set TouchEngine Input and Get TouchEngine Output nodes.
*/
UCLASS(Blueprintable, meta = (DisplayName = "TouchEngine Component"))
class TOUCHENGINE_API UTouchEngineComponentBase : public UActorComponent
{
	GENERATED_BODY()
	friend class FTouchEngineDynamicVariableStructDetailsCustomization;
public:
	
	/** Our TouchEngine Info */
	UPROPERTY(Transient)
	TObjectPtr<UTouchEngineInfo> EngineInfo;

	/** Path to the Tox File to load. It is relative to the content directory */
	UPROPERTY()
	FString ToxFilePath_DEPRECATED;

	/** The Tox Asset to load, which points to a tox file. To change it while TouchEngine is running, set it, then call Load Tox. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File")
	TObjectPtr<UToxAsset> ToxAsset;

	/**
	 * Whether TouchEngine's time follows Unreal's (Synchronized and Delayed Synchronized), and whether Unreal waits for the outputs of each cook (Synchronized).
	 * TouchEngine's time is set when the tox file is loaded: after changing this while it is running, reload the tox file.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File")
	ETouchEngineCookMode CookMode = ETouchEngineCookMode::Independent;

	/** Mode for the component to set and get variables. Deprecated as a there shouldn't be a send mode and we should just  */
	UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="There shouldn't be the need for a SendMode available to the user, the backend of the component will deal with this."))
	ETouchEngineSendMode SendMode_DEPRECATED = ETouchEngineSendMode::EveryFrame;

	/** The number of frames per second TouchEngine runs at. A change applies the next time the tox file is loaded. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tox File", meta = (DisplayName = "TE Frame Rate", ClampMin=1, UIMin=1))
	int64 TEFrameRate = 60;

	/** Multiplier applied to delta time before sending to TouchEngine. Deprecated as it shouldn't be set by the user */
	UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="There shouldn't be the need for the TimeScale to be adjustable by the user, it is automatically computed by the backend."))
	int32 TimeScale_DEPRECATED = 10000;

	/** Whether to start TouchEngine and load the tox file when play begins. If false, call Start TouchEngine or Load Tox. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File", meta = (DisplayAfter="bAllowRunningInEditor"))
	bool LoadOnBeginPlay = true;
	
	/**
	 * Sets the maximum number of cooks we will enqueue while another cook is being processed by TouchEngine. This happens in DelayedSynchronized and Independent modes.
	 * When the limit is reached, the oldest waiting cook is discarded and its values are merged into the next one, so they are still sent.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File", meta=(ClampMin=1, UIMin=1, UIMax=30))
	int32 InputBufferLimit = 10;

	/** The parameters, inputs and outputs of the tox file, with their values. They are created when the tox file is loaded. */
	UPROPERTY(EditAnywhere, meta = (NoResetToDefault), Category = "Tox File")
	FTouchEngineDynamicVariableContainer DynamicVariables;
	
	UPROPERTY()
	FString ErrorMessage;

#if WITH_EDITORONLY_DATA
	/** When set to true, this TouchEngine Component will load and start running in the Unreal Editor. Does not work on packaged games. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tox File", meta = (DisplayAfter="ToxAsset"))
	bool bAllowRunningInEditor = false;
#endif

	/** If set to true, the component will pause Unreal Editor every time a frame is done processing. Useful for debugging. Only has an effect in Editor */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File", AdvancedDisplay)
	bool bPauseOnEndFrame = false;
	
	/**
	 * To export textures to TouchEngine, we need to create temporary textures to copy into and share with TouchEngine.
	 * For better performance, these temporary textures are returned to a texture pool once done to be reused.
	 * This parameter sets how many textures can be kept in the pool.
	 * This will only have an effect if changed before loading a tox file.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File", AdvancedDisplay, meta=(ClampMin=1, UIMin=1, UIMax=30))
	int32 ExportedTexturePoolSize = 20;
	/**
	 * To import textures from TouchEngine, we need to create Frame UTextures into which we will copy the textures returned by TouchEngine.
	 * For better performance, these Frame UTextures are returned to a texture pool once done to be reused.
	 * This parameter sets how many Frame UTextures can be kept in the pool.
	 * This will only have an effect if changed before loading a tox file.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File", AdvancedDisplay, meta=(ClampMin=1, UIMin=1, UIMax=30))
	int32 ImportedTexturePoolSize = 20;
	
	/**
	 * The number of seconds to wait for the tox file to load before cancelling.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File", AdvancedDisplay, meta=(ClampMin=0.01, UIMin=5, UIMax=60, ForceUnits="s"))
	double ToxLoadTimeout = 30.0;

	/**
	 * The number of seconds to wait for a cook before cancelling it.
	 * If the cook is not done by that time, On End Frame reports the result Touch Engine Cook Timeout and the component continues with the next cook.
	 * Keep this value low in Synchronized mode: the Game Thread waits for the cook, so a high value could make the application unresponsive.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File", AdvancedDisplay, meta=(ClampMin=0.01, UIMin=0.01, UIMax=0.5, ForceUnits="s"))
	double CookTimeout = 0.3;

	/**
	 * The number of seconds to wait for the first cook after the tox file is loaded, before cancelling it.
	 * That cook takes much longer than the next ones, as TouchEngine creates its resources and compiles its shaders. Only used when longer than the Cook Timeout.
	 * In Synchronized mode the Game Thread waits for that cook, once each time the tox file is loaded.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tox File", AdvancedDisplay, meta=(ClampMin=0.01, UIMin=0.01, UIMax=10, ForceUnits="s"))
	double FirstCookTimeout = 5.0;
	
	UTouchEngineComponentBase();

	/**
	 * Loads the tox file of the Tox Asset, starting TouchEngine if needed. On Tox Loaded or On Tox Failed Load is called when it is done.
	 * Nothing happens when that file is already loaded or loading, unless Force Reload Tox is true. The parameters and inputs that have the same name and type in the new file keep their values.
	 * @param bForceReloadTox If false, nothing happens when that file is already loaded or loading. If true, the file is always loaded again.
	 */
	UFUNCTION(BlueprintCallable, Category = "TouchEngine|States")
	void LoadTox(bool bForceReloadTox = false);

	/** Checks whether the component already has a tox file loaded */
	bool IsLoaded() const;

	/** Checks if the TouchEngine has been created, but has not yet loaded a tox file */
	bool IsLoading() const;

	/** Checks whether the component has failed to load a tox file */
	bool HasFailedLoad() const;
	
	/** Checks whether the component is ready to load, with the Engine being either Unloaded or NoTouchEngine */
	bool IsReadyToLoad() const;

	/** Gets the path to the tox file relative to project dir */
	FString GetFilePath() const;

	/** Starts TouchEngine and loads the tox file of the Tox Asset. On Tox Loaded or On Tox Failed Load is called when it is done. */
	UFUNCTION(BlueprintCallable, meta = (DisplayName = "Start TouchEngine"), Category = "TouchEngine|States")
	void StartTouchEngine();

	/** Stops TouchEngine, which unloads the tox file. Start it again with Start TouchEngine or Load Tox. */
	UFUNCTION(BlueprintCallable, meta = (DisplayName = "Stop TouchEngine"), Category = "TouchEngine|States")
	void StopTouchEngine();

	/** @return Whether Start TouchEngine can be called now: TouchEngine is neither running nor loading a tox file */
	UFUNCTION(BlueprintCallable, Category = "TouchEngine|States")
	bool CanStart() const;

	/** @return Whether the tox file is loaded and TouchEngine is ready to cook it. The nodes that get and set values only work when it is. */
	UFUNCTION(BlueprintCallable, Category = "TouchEngine|States")
	bool IsRunning() const;

	/**
	 * Keeps the frame texture retrieved from Get TouchEngine Output.
	 * When retrieving a TOP, Get TouchEngine Output returns a temporary texture that will go back into a texture pool after another value has been retrieved from TouchEngine, for performance.
	 * If the texture needs to be kept alive for longer, this function needs to be called to ensure the frame texture is removed from the pool and will not be overwritten.
	 * Use the texture of the Texture pin from then on. It is empty, and the return value is false, if the frame texture was already reused or does not come from this component.
	 * @param FrameTexture The Texture retrieved by Get TouchEngine Output
	 * @param Texture if successful, returns the texture made permanent (will be the same pointer as the Frame Texture, this is for ease of use in Blueprint), otherwise returns nullptr
	 * @return true if successful
	 */
	UFUNCTION(BlueprintCallable, Category = "TouchEngine|TOP")
	bool KeepFrameTexture(UTexture2D* FrameTexture, UTexture2D*& Texture);
	
	//~ Begin UObject Interface
	virtual void BeginDestroy() override;
#if WITH_EDITOR
	virtual void PreEditChange(FProperty* PropertyThatWillChange) override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PreEditUndo() override;
	virtual void PostEditUndo() override;
	virtual void PostReinitProperties() override;

private:
	struct FTEPreUndoValues
	{
		FTouchEngineDynamicVariableContainer DynamicVariables;
		bool bAllowRunningInEditor; //to know if it was ticked or unticked
		TObjectPtr<UTouchEngineInfo> EngineInfo; // otherwise it might disappear between undo and redo
	};
	FTEPreUndoValues PreUndoValues = {};

	/** The ToxAsset whose subsystem events we are bound to, so we can unbind from it when undo, Reset or a copy replaces ToxAsset */
	TWeakObjectPtr<UToxAsset> BoundToxAsset;

	void HandleAllowRunningInEditorChanged();
	/** Binds to the subsystem events of the current ToxAsset, and unbinds from the previous one */
	void BindToToxAssetEvents();
	/** Restores the scope, group, defaults and ranges of the variables from data the subsystem already has. Never starts a load. */
	void RestoreToxMetadataFromCache();
#endif
	//~ End UObject Interface
protected:
	//~ Begin UActorComponent Interface
	virtual void OnRegister() override;
public:
	virtual void Serialize(FArchive& Ar) override;
	virtual void PostLoad() override;
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

	virtual void ExportCustomProperties(FOutputDevice& Out, uint32 Indent) override;
	virtual void ImportCustomProperties(const TCHAR* Buffer, FFeedbackContext* Warn) override;
	virtual void PostEditImport() override;
	//~ End UActorComponent Interface
	
	FOnToxStartedLoading_Native& GetOnToxStartedLoading() { return OnToxStartedLoading_Native; }
	FOnToxLoaded_Native& GetOnToxLoaded() { return OnToxLoaded_Native; }
	FOnToxReset_Native& GetOnToxReset() { return OnToxReset_Native; }
	FOnToxFailedLoad_Native& GetOnToxFailedLoad() { return OnToxFailedLoad_Native; }
	FOnToxUnloaded_Native& GetOnToxUnloaded() { return OnToxUnloaded_Native; }

protected:
	/** Called when TouchEngine starts to load the tox file */
	UPROPERTY(BlueprintAssignable, Category = "Components|Activation")
	FOnToxStartedLoading OnToxStartedLoading;
	FOnToxStartedLoading_Native OnToxStartedLoading_Native;
	
	/** Called when the tox file is loaded. From then on, the parameters, inputs and outputs can be read and written. */
	UPROPERTY(BlueprintAssignable, Category = "Components|Activation")
	FOnToxLoaded OnToxLoaded;
	FOnToxLoaded_Native OnToxLoaded_Native;

	/** Called when TouchEngine is reset, and the parameters, inputs and outputs are cleared */
	UPROPERTY(BlueprintAssignable, Category = "Components|Activation")
	FOnToxReset OnToxReset;
	FOnToxReset_Native OnToxReset_Native;

	/**
	 * Called when the tox file could not be loaded
	 * @param ErrorMessage	Why it could not be loaded
	 */
	UPROPERTY(BlueprintAssignable, Category = "Components|Activation")
	FOnToxFailedLoad OnToxFailedLoad;
	FOnToxFailedLoad_Native OnToxFailedLoad_Native;
	
	/** Called when the tox file is unloaded. It might be called multiple times, and it is also called after On Tox Failed Load. */
	UPROPERTY(BlueprintAssignable, Category = "Components|Activation")
	FOnToxUnloaded OnToxUnloaded;
	FOnToxUnloaded_Native OnToxUnloaded_Native;

	/**
	 * Called on each tick, before the parameters and inputs are sent to TouchEngine. The values set in this event are sent with this frame.
	 * @param FrameData	The Frame ID of the frame that starts. On End Frame gives the same one when this frame is done.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Components|Parameters")
	FOnStartFrame OnStartFrame;

	/**
	 * Called when a frame is done, after the outputs were received from TouchEngine
	 * @param IsSuccessful	True if the outputs are the ones of this frame: Result is Success, and the frame was not dropped
	 * @param Result		What happened to the frame
	 * @param FrameData		The Frame ID that On Start Frame gave for this frame, how long the frame took, and whether it was dropped
	 */
	UPROPERTY(BlueprintAssignable, Category = "Components|Parameters")
	FOnEndFrame OnEndFrame;

	/** The Begin Play of the component. Unlike the one of the actor, it is also called in the editor, when Allow Running in Editor is turned on. */
	UPROPERTY(BlueprintAssignable, Category = "Components|Activation", meta=(DisplayName = "Begin Play"))
	FBeginPlay CustomBeginPlay;
	/** The End Play of the component. Unlike the one of the actor, it is also called in the editor, when Allow Running in Editor is turned off. */
	UPROPERTY(BlueprintAssignable, Category = "Components|Activation", meta=(DisplayName = "End Play"))
	FEndPlay CustomEndPlay;
	
	void BroadcastOnToxStartedLoading(bool bInSkipBlueprintEvent = false);
	void BroadcastOnToxLoaded(bool bInSkipBlueprintEvent = false);
	void BroadcastOnToxReset(bool bInSkipBlueprintEvent = false);
	void BroadcastOnToxFailedLoad(const FString& Error, bool bInSkipBlueprintEvent = false);
	void BroadcastOnToxUnloaded(bool bInSkipBlueprintEvent = false);
	void BroadcastOnStartFrame(const FTouchEngineInputFrameData& FrameData) const;
	void BroadcastOnEndFrame(ECookFrameResult Result, const FTouchEngineOutputFrameData& FrameData) const;

	void BroadcastCustomBeginPlay() const;
	void BroadcastCustomEndPlay() const;

#if WITH_EDITOR
	void OnToxStartedLoadingThroughSubsystem(UToxAsset* ReloadedToxAsset);
	void OnToxLoadedThroughSubsystem(UToxAsset* ReloadedToxAsset, const UE::TouchEngine::FCachedToxFileInfo& LoadResult);
#endif
	
private:

	FDelegateHandle ParamsLoadedDelegateHandle;
	FDelegateHandle LoadFailedDelegateHandle;
	
	void StartNewCook(double TimeInSeconds);
	void OnCookFinished(const UE::TouchEngine::FCookFrameResult& CookFrameResult);

	/**
	 * Internal function to load the current ToxAsset
	 * @param bForceReloadTox If set to true, we will force the asset to be reloaded, either through the Subsystem if in Editor, or through the component
	 * @param bInSkipBlueprintEvents If set to true, the BP events will not be fired. Should only be done when the component is loaded
	 * @param bForceReloadFromCache If set to true and the function decides to not reload the tox file, we will gather the latest data from the cache.
	 * This is useful in PostLoad if the subsystem already has data saved, which would stop the component from reloading it.
	 */
	void LoadToxInternal(bool bForceReloadTox, bool bInSkipBlueprintEvents = false, bool bForceReloadFromCache = false);
	void HandleToxLoaded(const UE::TouchEngine::FTouchLoadResult& LoadResult, bool bLoadedLocalTouchEngine, bool bInSkipBlueprintEvents);
	/* Copies the scope, group, Default, Min, Max and Dropdown values of all DynamicVariables from the given load result */
	void EnsureToxMetadataIsSet(const UE::TouchEngine::FTouchLoadResult& LoadResult);
	/** Attempts to create an engine instance for this object. Should only be used for in world objects. */
	TFuture<UE::TouchEngine::FTouchLoadResult> LoadToxThroughComponentInstance();
	/** Loads or gets the cached data from the loading subsystem */
	TFuture<UE::TouchEngine::FCachedToxFileInfo> LoadToxThroughCache(bool bForceReloadTox);
	
	void CreateEngineInfo();

	FString GetAbsoluteToxPath() const;
	
	bool ShouldUseLocalTouchEngine() const;

	enum class EReleaseTouchResources
	{
		/** Completely destroys the TE process - TERelease will be called on the instance */
		KillProcess,
		/** Just calls TEInstanceUnload so the engine can be reused later. */
		Unload
	};
	
	/** Shared logic for releasing the TouchEngine resources. */
	void ReleaseResources(EReleaseTouchResources ReleaseMode);

	/** Incremented each time LoadToxInternal starts a load, so the result of a load that a newer one replaced is ignored */
	uint32 LoadGeneration = 0;
};