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
#if WITH_EDITOR
#include "Engine/TouchEngineSubsystem.h"
#endif
#include "ToxAsset.generated.h"

// class UAssetImportData;
#if WITH_EDITOR
DECLARE_MULTICAST_DELEGATE_OneParam(FOnToxStartedLoadingThroughSubsystem_Native, class UToxAsset*);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnToxLoadedThroughSubsystem_Native, class UToxAsset*, const UE::TouchEngine::FCachedToxFileInfo&);
#endif

/**
 * Points to a tox file: a component saved from TouchDesigner, which a TouchEngine Component loads and runs.
 * The asset only holds the path of the file, so the file has to stay next to it, in the Content folder of the project, to be packaged.
 */
UCLASS(BlueprintType, hidecategories = (Object))
class TOUCHENGINE_API UToxAsset : public UObject
{
	GENERATED_BODY()

public:
	bool IsRelativePath() const;
	/** @return Whether the .tox file is inside the project's Content folder. Files outside it are not packaged. */
	bool IsInContentFolder() const;
	/** @return The full path of the tox file */
	UFUNCTION(BlueprintGetter, BlueprintPure, Category = ImportSettings)
	FString GetAbsoluteFilePath() const;
	/** @return The path of the tox file, relative to the Content folder of the project */
	UFUNCTION(BlueprintGetter, BlueprintPure, Category = ImportSettings)
	FString GetRelativeFilePath() const;

	/**
	 * Sets the tox file.
	 * @param InPath The full path of the file, or its path relative to the Content folder of the project
	 */
	UFUNCTION(BlueprintSetter, Category = ImportSettings)
	void SetFilePath(FString InPath);

private:
	/**
	 * The path of the tox file: relative to the Content folder of the project when the file is inside it, and a full path otherwise.
	 * Files outside of the Content folder are not packaged.
	 */
	UPROPERTY(EditAnywhere, BlueprintGetter=GetRelativeFilePath, BlueprintSetter=SetFilePath, Category = ImportSettings)
	FString FilePath;
	
public:
// #if WITH_EDITORONLY_DATA
// 	/** Importing data and options used for this Tox file. Needed to work within the reimport framework of UE */
// 	UPROPERTY(VisibleAnywhere, Instanced, Category = ImportSettings, meta=(FullyExpand))
// 	TObjectPtr<class UAssetImportData> AssetImportData;
// #endif
	
	// UObject interface
	virtual void PostInitProperties() override;
	// virtual void GetAssetRegistryTags(TArray<FAssetRegistryTag>& OutTags) const override;
	virtual void Serialize(FArchive& Ar) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
	// End of UObject interface

#if WITH_EDITOR
	FOnToxStartedLoadingThroughSubsystem_Native& GetOnToxStartedLoadingThroughSubsystem() { return OnToxStartedLoadingThroughSubsystem_Native; }
	FOnToxLoadedThroughSubsystem_Native& GetOnToxLoadedThroughSubsystem() { return OnToxLoadedThroughSubsystem_Native; }

protected:
	/** Called when the Editor is starting to load the tox file */
	FOnToxStartedLoadingThroughSubsystem_Native OnToxStartedLoadingThroughSubsystem_Native;
	/** Called when the Editor has finished loading the tox file */
	FOnToxLoadedThroughSubsystem_Native OnToxLoadedThroughSubsystem_Native;
#endif
};
