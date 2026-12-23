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

#include "ToxAssetFactory.h"

#include "ToxAsset.h"
#include "Engine/Engine.h"
#include "Engine/TouchEngineSubsystem.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY(LogToxFactory);

#define LOCTEXT_NAMESPACE "ToxFactory"

UToxAssetFactory::UToxAssetFactory(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Formats.Add(FString(TEXT("tox;")) + LOCTEXT("ToxFile", "Tox File").ToString());
	SupportedClass = UToxAsset::StaticClass();
	bCreateNew = false;
	bEditAfterNew = true;
	bEditorImport = true;
}

UObject* UToxAssetFactory::FactoryCreateFile(UClass* InClass, UObject* InParent, FName InName, EObjectFlags Flags, const FString& Filename, const TCHAR* Parms, FFeedbackContext* Warn, bool& bOutOperationCanceled)
{
	GEditor->GetEditorSubsystem<UImportSubsystem>()->BroadcastAssetPreImport( this, InClass, InParent, InName, Parms );
	UToxAsset* ToxAsset = NewObject<UToxAsset>(InParent, InClass, InName, Flags);
	ToxAsset->SetFilePath(FPaths::ConvertRelativePathToFull(Filename)); // The dialogs give paths relative to the engine binaries
	GEditor->GetEditorSubsystem<UImportSubsystem>()->BroadcastAssetPostImport(this, ToxAsset);

	bOutOperationCanceled = false;

	return ToxAsset;
}

bool UToxAssetFactory::CanReimport(UObject* Obj, TArray<FString>& OutFilenames)
{
	const UToxAsset* ToxAsset = Cast<UToxAsset>(Obj);
	if (IsValid(ToxAsset))
	{
		OutFilenames.Add(ToxAsset->GetAbsoluteFilePath());
		return true;
	}
	return false;
}

void UToxAssetFactory::SetReimportPaths(UObject* Obj, const TArray<FString>& NewReimportPaths)
{
	UToxAsset* ToxAsset = Cast<UToxAsset>(Obj);
	if (IsValid(ToxAsset) && ensure(NewReimportPaths.Num() == 1))
	{
		ToxAsset->SetFilePath(FPaths::ConvertRelativePathToFull(NewReimportPaths[0]));
	}
}

EReimportResult::Type UToxAssetFactory::Reimport(UObject* Obj)
{
	UToxAsset* ToxAsset = Cast<UToxAsset>(Obj);
	if (!IsValid(ToxAsset))
	{
		return EReimportResult::Failed;
	}
	if (!FPaths::FileExists(ToxAsset->GetAbsoluteFilePath()))
	{
		UE_LOG(LogToxFactory, Warning, TEXT("Cannot reimport '%s': the file '%s' does not exist"), *ToxAsset->GetName(), *ToxAsset->GetAbsoluteFilePath());
		return EReimportResult::Failed;
	}

	// The asset only stores the path. Reimporting reads the parameters of the .tox again: the subsystem broadcasts the result
	// on the asset, and every component that uses it updates its variables, like the Reload Tox button does for one component.
	UTouchEngineSubsystem* TESubsystem = GEngine ? GEngine->GetEngineSubsystem<UTouchEngineSubsystem>() : nullptr;
	if (!TESubsystem)
	{
		return EReimportResult::Failed;
	}
	constexpr double ToxLoadTimeoutInSeconds = 30.0; // The default ToxLoadTimeout of the component
	TESubsystem->GetOrLoadParamsFromTox(ToxAsset, ToxLoadTimeoutInSeconds, true);
	return EReimportResult::Succeeded;
}

#undef LOCTEXT_NAMESPACE
