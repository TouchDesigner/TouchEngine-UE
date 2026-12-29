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

// Automation tests that run TouchEngine: a component loads a tox file in a world of its own, and the values it sends and receives are checked.
// They use the tox files of the folder Tox, described in its README.md. They need a GPU with Direct3D 12 and an installed and licensed
// TouchDesigner: they are not listed with -nullrhi, and are skipped when TouchDesigner or the tox files are not found.
// No test checks how long something takes. See docs/install.md for how to run them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/TouchBlueprintFunctionLibrary.h"
#include "Blueprint/TouchEngineComponent.h"
#include "Engine/TouchEngineSubsystem.h"
#include "ITouchEngineModule.h"
#include "TouchEngineDynamicVariableStruct.h"
#include "TouchEngineTestListener.h"
#include "ToxAsset.h"

#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "IDetailTreeNode.h"
#include "IPropertyRowGenerator.h"
#include "Interfaces/IPluginManager.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "RenderingThread.h"
#include "RHI.h"
#include "TextureResource.h"
#include "TouchEngine/TouchObject.h"
#include "UObject/StrongObjectPtr.h"

namespace UE::TouchEngine::Tests
{
	constexpr EAutomationTestFlags IntegrationTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI;
	using FLib = UTouchBlueprintFunctionLibrary;

	// What the Blueprint nodes pass to the functions of the library
	const FString InputPrefix = TEXT("i/");
	const FString OutputPrefix = TEXT("o/");
	const FString ParameterPrefix = TEXT("p/");

	FString GetToxFolder()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("TouchEngine"));
		return Plugin ? FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir() / TEXT("Source/TouchEngineEditor/Private/Tests/Tox")) : FString();
	}

	/** Whether TouchDesigner is installed. TouchEngine only looks for it when an instance is configured */
	bool IsTouchDesignerFound()
	{
		static const bool bIsFound = []()
		{
			TouchObject<TEInstance> Instance;
			TEResult Result = TEInstanceCreate(
				[](TEInstance*, TEEvent, TEResult, int64_t, int32_t, int64_t, int32_t, void*) {},
				[](TEInstance*, TELinkEvent, const char*, void*) {},
				nullptr, Instance.take());
			if (Result == TEResultSuccess)
			{
				Result = TEInstanceConfigure(Instance, nullptr, TETimeExternal);
			}
			return Result != TEResultTouchEngineNotFound && Result != TEResultTouchEngineBadPath;
		}();
		return bIsFound;
	}

	/** The base of the tests that run TouchEngine */
	class FIntegrationTest : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;

		virtual bool CanRunInEnvironment(const FString& TestParams, FString* OutReason, bool* OutWarn) const override
		{
			const TCHAR* Reason = nullptr;
			if (RHIGetInterfaceType() != ERHIInterfaceType::D3D12)
			{
				Reason = TEXT("TouchEngine needs Direct3D 12.");
			}
			else if (!ITouchEngineModule::Get().IsTouchEngineLibInitialized() || !IsTouchDesignerFound())
			{
				Reason = TEXT("TouchDesigner is not found on this machine.");
			}
			else if (!FPaths::FileExists(GetToxFolder() / TEXT("TouchEngineTest.tox")))
			{
				Reason = TEXT("The tox files of the tests are missing: this plugin was packaged without its source.");
			}

			if (Reason && OutReason)
			{
				*OutReason = Reason;
			}
			if (Reason && OutWarn)
			{
				*OutWarn = true;
			}
			return !Reason;
		}
	};

	/** A component that runs a tox file, in a game world that only ticks when Tick is called */
	struct FFixture
	{
		TStrongObjectPtr<UWorld> World;
		TStrongObjectPtr<UTouchEngineComponentBase> Component;
		TStrongObjectPtr<UTouchEngineTestListener> Listener;
		TArray<TStrongObjectPtr<UObject>> Assets;
		/** How many times a tox file was loaded */
		int32 NumLoaded = 0;
		/** Why a tox file could not be loaded */
		FString LoadError;
		/** The number of ticks since the tox file was loaded. The tests set it back to 0 when they start something new. */
		int32 NumTicks = 0;
		/** What the test is doing. Up to each test. */
		int32 Step = 0;

		/** ToxFile is relative to the folder Tox. It can be empty, to set the asset later. */
		explicit FFixture(const FString& ToxFile, const ETouchEngineCookMode CookMode = ETouchEngineCookMode::Synchronized, const bool bBeginPlay = true)
		{
			World.Reset(UWorld::CreateWorld(EWorldType::Game, false));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World.Get());
			World->InitializeActorsForPlay(FURL());
			if (bBeginPlay)
			{
				World->GetWorldSettings()->NotifyBeginPlay();
			}

			AActor* Actor = World->SpawnActor<AActor>();
			Component.Reset(NewObject<UTouchEngineComponentBase>(Actor));
			Component->CookMode = CookMode;
			// Long enough for any machine: only the tests about the timeouts should see one
			Component->CookTimeout = 30.0;
			Component->FirstCookTimeout = 30.0;
			Component->ToxLoadTimeout = 60.0;
			if (!ToxFile.IsEmpty())
			{
				Component->ToxAsset = MakeAsset(GetToxFolder() / ToxFile);
			}
			Component->GetOnToxLoaded().AddLambda([this]() { ++NumLoaded; NumTicks = 0; });
			Component->GetOnToxFailedLoad().AddLambda([this](const FString& Error) { LoadError = Error; });
			Listener.Reset(NewObject<UTouchEngineTestListener>());
			Listener->Bind(Component.Get());
			Actor->AddInstanceComponent(Component.Get());
			Component->RegisterComponent();
		}

		~FFixture()
		{
			Component->GetOnToxLoaded().RemoveAll(this);
			Component->StopTouchEngine();
			Component->GetOwner()->Destroy();
			GEngine->DestroyWorldContext(World.Get());
			World->SetBegunPlay(false);
			World->DestroyWorld(false);
		}

		UToxAsset* MakeAsset(const FString& FilePath)
		{
			UToxAsset* Asset = NewObject<UToxAsset>();
			Asset->SetFilePath(FilePath);
			Assets.Emplace(Asset);
			return Asset;
		}

		UTextureRenderTarget2D* MakeRenderTarget(const int32 Size)
		{
			UTextureRenderTarget2D* RenderTarget = NewObject<UTextureRenderTarget2D>();
			RenderTarget->RenderTargetFormat = RTF_RGBA8;
			RenderTarget->bForceLinearGamma = true;
			RenderTarget->InitAutoFormat(Size, Size);
			RenderTarget->UpdateResourceImmediate(true);
			Assets.Emplace(RenderTarget);
			return RenderTarget;
		}

		/** Ticks the world once. Returns false until the tox file is loaded, and MinTicks ticks were done after that */
		bool Tick(const int32 MinTicks = 1)
		{
			++NumTicks;
			World->Tick(LEVELTICK_All, 1.f / 60.f);
			return NumLoaded > 0 && NumTicks >= MinTicks;
		}

		/** Goes to the next step, and starts counting the ticks again */
		void NextStep()
		{
			++Step;
			NumTicks = 0;
		}

		FTouchEngineDynamicVariableStruct* FindVariable(const FString& NameWithPrefix) const
		{
			const auto HasName = [&NameWithPrefix](const FTouchEngineDynamicVariableStruct& Variable) { return Variable.VarName == NameWithPrefix; };
			FTouchEngineDynamicVariableStruct* Variable = Component->DynamicVariables.DynVars_Input.FindByPredicate(HasName);
			return Variable ? Variable : Component->DynamicVariables.DynVars_Output.FindByPredicate(HasName);
		}

		/** The DAT as "rows x columns: first cell, second cell…" */
		FString GetDAT(const FString& Name) const
		{
			UTouchEngineDAT* DAT = nullptr;
			int64 Frame = -1;
			FLib::GetStringArrayByName(Component.Get(), Name, DAT, Frame, OutputPrefix);
			if (!DAT)
			{
				return TEXT("none");
			}
			TArray<FString> Cells;
			for (int32 Row = 0; Row < DAT->NumRows; ++Row)
			{
				Cells.Append(DAT->GetRow(Row));
			}
			return FString::Printf(TEXT("%dx%d: %s"), DAT->NumRows, DAT->NumColumns, *FString::Join(Cells, TEXT(", ")));
		}

		FTouchEngineCHOP GetCHOP(const FString& Name) const
		{
			FTouchEngineCHOP CHOP;
			int64 Frame = -1;
			FLib::GetCHOPByName(Component.Get(), Name, CHOP, Frame, OutputPrefix);
			return CHOP;
		}

		double GetFloatParameter(const FString& Name) const
		{
			float Value = -1.f;
			int64 Frame = -1;
			FLib::GetFloatInputLatestByName(Component.Get(), Name, Value, Frame, ParameterPrefix);
			return Value;
		}

		FString GetStringParameter(const FString& Name) const
		{
			FString Value;
			int64 Frame = -1;
			FLib::GetStringInputLatestByName(Component.Get(), Name, Value, Frame, ParameterPrefix);
			return Value;
		}

		int32 GetIntParameter(const FString& Name) const
		{
			int32 Value = -1;
			int64 Frame = -1;
			FLib::GetIntInputLatestByName(Component.Get(), Name, Value, Frame, ParameterPrefix);
			return Value;
		}

		/** The color of the output texture. Alpha is 0 if there is no texture */
		FColor GetTextureColor(const FString& Name) const
		{
			UTexture* Texture = nullptr;
			int64 Frame = -1;
			FLib::GetTextureByName(Component.Get(), Name, Texture, Frame, OutputPrefix);
			return ReadColor(Texture);
		}

		static FColor ReadColor(UTexture* Texture)
		{
			TArray<FColor> Colors;
			if (Texture && Texture->GetResource())
			{
				ENQUEUE_RENDER_COMMAND(TouchEngineTestReadColor)([&Colors, Resource = Texture->GetResource()](FRHICommandListImmediate& RHICmdList)
				{
					if (FRHITexture* TextureRHI = Resource->GetTextureRHI())
					{
						RHICmdList.ReadSurfaceData(TextureRHI, FIntRect(8, 8, 9, 9), Colors, FReadSurfaceDataFlags(RCM_UNorm));
					}
				});
				FlushRenderingCommands();
			}
			return Colors.Num() > 0 ? Colors[0] : FColor(0, 0, 0, 0);
		}
	};

	/** The colors sent to TouchEngine tell which frame they belong to. They repeat after 251 frames. */
	struct FFrameColor
	{
		/** The blue that every color has. The picture that in_top has of its own has another one */
		static constexpr int32 Blue = 64;

		static int32 GetRed(const int32 Index) { return (Index * 7) % 251; }

		static void Draw(const FFixture& Fixture, UTextureRenderTarget2D* RenderTarget, const int32 Index)
		{
			const int32 Red = GetRed(Index);
			UKismetRenderingLibrary::ClearRenderTarget2D(Fixture.World.Get(), RenderTarget, FLinearColor(Red / 255.f, (255 - Red) / 255.f, Blue / 255.f, 1.f));
		}

		static bool IsFromUnreal(const FColor& Color) { return Color.A != 0 && FMath::Abs(Color.B - Blue) <= 1; }

		static bool Matches(const FColor& Color, const int32 Index)
		{
			const int32 Red = GetRed(Index);
			return IsFromUnreal(Color) && FMath::Abs(Color.R - Red) <= 1 && FMath::Abs(Color.G - (255 - Red)) <= 1;
		}
	};

	/** Calls the function once per engine frame, as a game would tick, until it returns true. Fails if the tox file can't be loaded, or after Timeout seconds. */
	class FRunUntilDoneCommand : public IAutomationLatentCommand
	{
	public:
		FRunUntilDoneCommand(FAutomationTestBase& InTest, const TSharedRef<FFixture>& InFixture, TFunction<bool(FFixture&)> InFunction, const double InTimeout)
			: Test(InTest), Fixture(InFixture), Function(MoveTemp(InFunction)), Timeout(InTimeout)
		{}

		virtual bool Update() override
		{
			if (!Fixture->LoadError.IsEmpty())
			{
				Test.AddError(FString::Printf(TEXT("The tox file could not be loaded: %s"), *Fixture->LoadError));
				return true;
			}
			if (Function(*Fixture))
			{
				return true;
			}
			if (GetCurrentRunTime() > Timeout)
			{
				Test.AddError(FString::Printf(TEXT("Not done after %.0f seconds. The tox file was loaded %d times, step %d, tick %d."), Timeout, Fixture->NumLoaded, Fixture->Step, Fixture->NumTicks));
				return true;
			}
			return false;
		}

	private:
		FAutomationTestBase& Test;
		TSharedRef<FFixture> Fixture;
		TFunction<bool(FFixture&)> Function;
		double Timeout;
	};

	void RunUntilDone(FAutomationTestBase& Test, const TSharedRef<FFixture>& Fixture, TFunction<bool(FFixture&)> Function, const double Timeout = 90.0)
	{
		FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FRunUntilDoneCommand>(Test, Fixture, MoveTemp(Function), Timeout));
	}

	/** Sets the Tox Asset as the Details panel does */
	void SetToxAssetInEditor(UTouchEngineComponentBase* Component, UToxAsset* Asset)
	{
		FProperty* Property = FindFProperty<FProperty>(UTouchEngineComponentBase::StaticClass(), GET_MEMBER_NAME_CHECKED(UTouchEngineComponentBase, ToxAsset));
		Component->PreEditChange(Property);
		Component->ToxAsset = Asset;
		FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
		Component->PostEditChangeProperty(Event);
	}

	/** Finds the row of a property in the rows of the Details panel */
	TSharedPtr<IPropertyHandle> FindPropertyRow(const TArray<TSharedRef<IDetailTreeNode>>& Nodes, const FName PropertyName, const FString& DisplayName)
	{
		for (const TSharedRef<IDetailTreeNode>& Node : Nodes)
		{
			const TSharedPtr<IPropertyHandle> Handle = Node->CreatePropertyHandle();
			if (Handle && Handle->GetProperty() && Handle->GetProperty()->GetFName() == PropertyName && Handle->GetPropertyDisplayName().ToString() == DisplayName)
			{
				return Handle;
			}
			TArray<TSharedRef<IDetailTreeNode>> Children;
			Node->GetChildren(Children, true);
			if (const TSharedPtr<IPropertyHandle> Found = FindPropertyRow(Children, PropertyName, DisplayName))
			{
				return Found;
			}
		}
		return nullptr;
	}
}

using namespace UE::TouchEngine::Tests;

// ---------------------------------------------------------------------------------------------------------------------
// ------------------------- Loading
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineSavedValuesTest, FIntegrationTest, "TouchEngine.Integration.SavedValues", IntegrationTestFlags)
bool FTouchEngineSavedValuesTest::RunTest(const FString& Parameters)
{
	// A new component starts from the values saved in the tox file, which are not the default values of the parameters
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(5))
		{
			return false;
		}
		TestEqual(TEXT("Float"), Fixture.GetFloatParameter(TEXT("Float")), 2.5);
		TestEqual(TEXT("Int"), Fixture.GetIntParameter(TEXT("Int")), 1);
		TestEqual(TEXT("Menu"), Fixture.GetIntParameter(TEXT("Menu")), 2);
		TestEqual(TEXT("Str"), Fixture.GetStringParameter(TEXT("Str")), FString(TEXT("\u65E5\u672C")));
		TestEqual(TEXT("Strmenu"), Fixture.GetStringParameter(TEXT("Strmenu")), FString(TEXT("\u00E9t\u00E9")));

		bool bToggle = true;
		int64 Frame = -1;
		TestTrue(TEXT("Toggle is read"), FLib::GetBoolInputLatestByName(Fixture.Component.Get(), TEXT("Toggle"), bToggle, Frame, ParameterPrefix));
		TestFalse(TEXT("Toggle"), bToggle);

		FLinearColor Color(ForceInit);
		TestTrue(TEXT("Rgb is read"), FLib::GetLinearColorInputLatestByName(Fixture.Component.Get(), TEXT("Rgb"), Color, Frame, ParameterPrefix));
		TestTrue(*FString::Printf(TEXT("Rgb: %s"), *Color.ToString()), Color.Equals(FLinearColor(0.5f, 0.1f, 0.03f), 0.001f));

		if (const FTouchEngineDynamicVariableStruct* Float = Fixture.FindVariable(TEXT("p/Float")); TestNotNull(TEXT("Float is found"), Float))
		{
			TestEqual(TEXT("The default value of Float"), Float->DefaultValue.GetValue<double>(), 1.25);
		}
		return true;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineCachedAssetTest, FIntegrationTest, "TouchEngine.Integration.CachedAsset", IntegrationTestFlags)
bool FTouchEngineCachedAssetTest::RunTest(const FString& Parameters)
{
	// The Details panel shows the variables of an asset as soon as it is set if another component already loaded it
	const TSharedRef<FFixture> Fixture = MakeShared<FFixture>(FString(), ETouchEngineCookMode::Synchronized, false);
	UToxAsset* Asset = Fixture->MakeAsset(GetToxFolder() / TEXT("TouchEngineTest.tox"));
	SetToxAssetInEditor(Fixture->Component.Get(), Asset);
	RunUntilDone(*this, Fixture, [this, Asset](FFixture& First)
	{
		if (First.NumLoaded == 0)
		{
			return false;
		}
		const int32 NumVariables = First.Component->DynamicVariables.DynVars_Input.Num();
		TestTrue(TEXT("The first component has the variables"), NumVariables > 0);

		const FFixture Second(FString(), ETouchEngineCookMode::Synchronized, false);
		SetToxAssetInEditor(Second.Component.Get(), Asset);
		TestEqual(TEXT("The second component has them at once"), Second.Component->DynamicVariables.DynVars_Input.Num(), NumVariables);

		SetToxAssetInEditor(First.Component.Get(), Asset);
		TestEqual(TEXT("The first component still has them when the asset is set again"), First.Component->DynamicVariables.DynVars_Input.Num(), NumVariables);
		return true;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineSwitchAssetTest, FIntegrationTest, "TouchEngine.Integration.SwitchAsset", IntegrationTestFlags)
bool FTouchEngineSwitchAssetTest::RunTest(const FString& Parameters)
{
	// Load Tox after another asset was set while the component runs
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(5))
		{
			return false;
		}
		if (Fixture.Step == 0)
		{
			Fixture.Component->ToxAsset = Fixture.MakeAsset(GetToxFolder() / TEXT("TouchEngineTestOther.tox"));
			Fixture.Component->LoadTox(false);
			Fixture.NextStep();
			return false;
		}
		if (Fixture.NumLoaded < 2)
		{
			return false;
		}
		TestEqual(TEXT("The parameter of the new tox file"), Fixture.GetFloatParameter(TEXT("Other")), 0.5);
		TestNull(TEXT("The parameters of the previous tox file"), Fixture.FindVariable(TEXT("p/Float")));
		const FTouchEngineCHOP CHOP = Fixture.GetCHOP(TEXT("out_other"));
		TestTrue(*FString::Printf(TEXT("The output of the new tox file: %s"), *CHOP.ToString()), CHOP.GetNumChannels() == 1 && CHOP.GetNumSamples() > 0 && CHOP.Channels[0].Values[0] == 0.5f);

		Fixture.Component->LoadTox(false);
		TestTrue(TEXT("Load Tox does nothing when the asset is already running"), Fixture.Component->IsRunning());
		TestEqual(TEXT("The number of loads"), Fixture.NumLoaded, 2);
		return true;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineNonASCIIPathTest, FIntegrationTest, "TouchEngine.Integration.NonASCIIPath", IntegrationTestFlags)
bool FTouchEngineNonASCIIPathTest::RunTest(const FString& Parameters)
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("TouchEngine \u00C9t\u00E9 \u65E5\u672C"));
	const FString File = Folder / TEXT("\u00E9.tox");
	if (!TestEqual(TEXT("The tox file is copied"), IFileManager::Get().Copy(*File, *(GetToxFolder() / TEXT("TouchEngineTestOther.tox"))), static_cast<uint32>(COPY_OK)))
	{
		return false;
	}

	const TSharedRef<FFixture> Fixture = MakeShared<FFixture>(FString());
	Fixture->Component->ToxAsset = Fixture->MakeAsset(File);
	Fixture->Component->LoadTox(false);
	RunUntilDone(*this, Fixture, [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(5))
		{
			return false;
		}
		TestEqual(TEXT("The parameter"), Fixture.GetFloatParameter(TEXT("Other")), 0.5);
		return true;
	});
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Folder]()
	{
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
		return true;
	}));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// ------------------------- Values
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineDATsTest, FIntegrationTest, "TouchEngine.Integration.DATs", IntegrationTestFlags)
bool FTouchEngineDATsTest::RunTest(const FString& Parameters)
{
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(5))
		{
			return false;
		}
		UTouchEngineComponentBase* Component = Fixture.Component.Get();
		switch (Fixture.Step)
		{
		case 0:
			TestEqual(TEXT("An In DAT that was never set keeps its own content"), Fixture.GetDAT(TEXT("out_dat")), FString(TEXT("3x2: name, score, first, 1, second, 2")));
			TestEqual(TEXT("A Text DAT has a single cell"), Fixture.GetDAT(TEXT("out_text")), FString(TEXT("1x1: first line\nsecond line")));
			TestTrue(TEXT("Set a string array"), FLib::SetStringArrayByName(Component, TEXT("in_dat"), { TEXT("Zo\u00E9"), TEXT("\u65E5\u672C") }, InputPrefix));
			Fixture.NextStep();
			return false;
		case 1:
		{
			TestEqual(TEXT("Each string is a row"), Fixture.GetDAT(TEXT("out_dat")), FString(TEXT("2x1: Zo\u00E9, \u65E5\u672C")));

			UTouchEngineDAT* DAT = nullptr;
			int64 Frame = -1;
			FLib::GetStringArrayByName(Component, TEXT("out_dat"), DAT, Frame, OutputPrefix);
			if (TestNotNull(TEXT("The DAT"), DAT))
			{
				TestEqual(TEXT("A cell that does not exist"), DAT->GetCell(-1, 0) + DAT->GetCell(1, 0) + DAT->GetCell(0, 2), FString());
				TestEqual(TEXT("A row that does not exist"), DAT->GetRow(-1).Num() + DAT->GetRow(2).Num(), 0);
				TestEqual(TEXT("A column that does not exist"), DAT->GetColumn(-1).Num() + DAT->GetColumn(1).Num(), 0);
			}

			TestTrue(TEXT("Set a string"), FLib::SetStringByName(Component, TEXT("in_dat"), TEXT("one cell"), InputPrefix));
			Fixture.NextStep();
			return false;
		}
		case 2:
			TestEqual(TEXT("A string is a single cell"), Fixture.GetDAT(TEXT("out_dat")), FString(TEXT("1x1: one cell")));
			TestTrue(TEXT("Set an empty array"), FLib::SetStringArrayByName(Component, TEXT("in_dat"), {}, InputPrefix));
			Fixture.NextStep();
			return false;
		default:
			TestEqual(TEXT("An empty array empties the DAT"), Fixture.GetDAT(TEXT("out_dat")), FString(TEXT("0x0: ")));
			return true;
		}
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineEmptyDATFirstTest, FIntegrationTest, "TouchEngine.Integration.EmptyDATSetFirst", IntegrationTestFlags)
bool FTouchEngineEmptyDATFirstTest::RunTest(const FString& Parameters)
{
	// An empty value that was set is not the same as no value: it replaces the content that the In DAT has of its own
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (Fixture.Step == 0 && Fixture.NumLoaded > 0)
		{
			TestTrue(TEXT("Set an empty array"), FLib::SetStringArrayByName(Fixture.Component.Get(), TEXT("in_dat"), {}, InputPrefix));
			Fixture.NextStep();
		}
		if (!Fixture.Tick(5))
		{
			return false;
		}
		TestEqual(TEXT("The In DAT does not keep its own content"), Fixture.GetDAT(TEXT("out_dat")), FString(TEXT("0x0: ")));
		return true;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineDATDetailsPanelTest, FIntegrationTest, "TouchEngine.Integration.DATDetailsPanel", IntegrationTestFlags)
bool FTouchEngineDATDetailsPanelTest::RunTest(const FString& Parameters)
{
	// The Details panel shows the cells of a DAT as a flat list. Editing them keeps the columns of the table
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(5))
		{
			return false;
		}

		FTouchEngineDynamicVariableStruct* Input = Fixture.FindVariable(TEXT("i/in_dat"));
		if (!TestNotNull(TEXT("in_dat is found"), Input))
		{
			return true;
		}

		if (Fixture.Step > 0)
		{
			TestEqual(TEXT("TouchEngine receives the edited table"), Fixture.GetDAT(TEXT("out_dat")), FString(TEXT("3x2: name, score, first, 10, second, 2")));
			return true;
		}

		const auto Edit = [this, &Fixture, Input](const TCHAR* What, const TArray<FString>& Before, const int32 NumColumns, TFunctionRef<void(IPropertyHandleArray&)> EditFunction, const TArray<FString>& Expected, const int32 ExpectedNumRows)
		{
			Input->SetValueAsDAT(Before, Before.Num() / NumColumns, NumColumns);
			const TSharedRef<IPropertyRowGenerator> Panel = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreatePropertyRowGenerator(FPropertyRowGeneratorArgs());
			Panel->SetObjects({ Fixture.Component.Get() });
			const TSharedPtr<IPropertyHandle> Row = FindPropertyRow(Panel->GetRootTreeNodes(), TEXT("StringArrayProperty"), Input->VarLabel);
			const TSharedPtr<IPropertyHandleArray> Cells = Row ? Row->AsArray() : nullptr;
			if (TestTrue(FString::Printf(TEXT("%s: the row is found"), What), Cells.IsValid()))
			{
				EditFunction(*Cells);
				const UTouchEngineDAT* DAT = Input->GetValueAsDAT();
				TestEqual(FString::Printf(TEXT("%s: the cells"), What), Input->GetValueAsStringArray(), Expected);
				TestEqual(FString::Printf(TEXT("%s: the rows"), What), DAT ? DAT->NumRows : 0, ExpectedNumRows);
				TestEqual(FString::Printf(TEXT("%s: the columns"), What), DAT ? DAT->NumColumns : 0, ExpectedNumRows > 0 ? NumColumns : 0);
			}
		};
		const auto AddCell = [](IPropertyHandleArray& Cells) { Cells.AddItem(); };
		const auto RemoveLastCell = [](IPropertyHandleArray& Cells)
		{
			uint32 Num = 0;
			Cells.GetNumElements(Num);
			Cells.DeleteItem(Num - 1);
		};

		Edit(TEXT("Add a cell to a single column"), { TEXT("a"), TEXT("b") }, 1, AddCell, { TEXT("a"), TEXT("b"), FString() }, 3);
		Edit(TEXT("Remove a cell from a single column"), { TEXT("a"), FString(), TEXT("c") }, 1, RemoveLastCell, { TEXT("a"), FString() }, 2);
		Edit(TEXT("Add a cell to a table"), { TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d") }, 2, AddCell, { TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d"), FString(), FString() }, 3);
		Edit(TEXT("Remove a cell from a table"), { TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d") }, 2, RemoveLastCell, { TEXT("a"), TEXT("b"), TEXT("c"), FString() }, 2);
		Edit(TEXT("Remove a cell from an empty row"), { TEXT("a"), TEXT("b"), FString(), FString() }, 2, RemoveLastCell, { TEXT("a"), TEXT("b") }, 1);
		Edit(TEXT("Remove every cell"), { TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d") }, 2, [](IPropertyHandleArray& Cells) { Cells.EmptyArray(); }, {}, 0);
		Edit(TEXT("Change a cell"), { TEXT("name"), TEXT("score"), TEXT("first"), TEXT("1"), TEXT("second"), TEXT("2") }, 2,
			[](IPropertyHandleArray& Cells) { Cells.GetElement(3)->SetValue(FString(TEXT("10"))); },
			{ TEXT("name"), TEXT("score"), TEXT("first"), TEXT("10"), TEXT("second"), TEXT("2") }, 3);
		Fixture.NextStep();
		return false;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineCHOPsTest, FIntegrationTest, "TouchEngine.Integration.CHOPs", IntegrationTestFlags)
bool FTouchEngineCHOPsTest::RunTest(const FString& Parameters)
{
	constexpr int32 NumSent = 30;
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(Fixture.Step == 0 ? 5 : 1))
		{
			return false;
		}
		const FTouchEngineCHOP Received = Fixture.GetCHOP(TEXT("out_chop"));
		if (Fixture.Step == 0)
		{
			TestEqual(TEXT("An In CHOP that was never set keeps its own channels"), Received.GetNumChannels(), 3);
		}
		else
		{
			// In Synchronized mode, the outputs are the ones of the values that were just sent
			const float Value = Fixture.Step;
			const bool bIsAsSent = Received.GetNumChannels() == 2 && Received.GetNumSamples() == 4
				&& Received.Channels[0].Name == TEXT("tx") && Received.Channels[0].Values[0] == Value && Received.Channels[1].Values[3] == Value + 0.5f;
			TestTrue(*FString::Printf(TEXT("The CHOP is the one that was sent for frame %d"), Fixture.Step), bIsAsSent);
		}
		if (Fixture.Step == NumSent)
		{
			return true;
		}

		Fixture.NextStep();
		const float Value = Fixture.Step;
		FTouchEngineCHOP Sent;
		Sent.Channels.Add({ { Value, Value, Value, Value }, TEXT("tx") });
		Sent.Channels.Add({ { Value, Value, Value, Value + 0.5f }, TEXT("ty") });
		return !TestTrue(TEXT("Set a CHOP"), FLib::SetChopByName(Fixture.Component.Get(), TEXT("in_chop"), Sent, InputPrefix));
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineNumberOfValuesTest, FIntegrationTest, "TouchEngine.Integration.NumberOfValues", IntegrationTestFlags)
bool FTouchEngineNumberOfValuesTest::RunTest(const FString& Parameters)
{
	// A value with another number of values than the parameter is refused. Only the alpha of a color can be added or dropped
	AddExpectedErrorPlain(TEXT("values, but"), EAutomationExpectedErrorFlags::Contains, 0);
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(5))
		{
			return false;
		}
		UTouchEngineComponentBase* Component = Fixture.Component.Get();
		TestFalse(TEXT("A vector on 4 values"), FLib::SetVectorByName(Component, TEXT("Xyzw"), FVector(1, 2, 3), ParameterPrefix));
		TestFalse(TEXT("A 2D vector on 4 values"), FLib::SetVector2DByName(Component, TEXT("Xyzw"), FVector2D(1, 2), ParameterPrefix));
		TestFalse(TEXT("2 floats on an RGB color"), FLib::SetFloatArrayByName(Component, TEXT("Rgb"), { 1.f, 2.f }, ParameterPrefix));
		TestTrue(TEXT("A 4D vector on 4 values"), FLib::SetVector4ByName(Component, TEXT("Xyzw"), FVector4(1, 2, 3, 4), ParameterPrefix));
		TestTrue(TEXT("A color on 4 values"), FLib::SetColorByName(Component, TEXT("Xyzw"), FColor::Red, ParameterPrefix));
		TestTrue(TEXT("A color on an RGB color"), FLib::SetLinearColorByName(Component, TEXT("Rgb"), FLinearColor::Red, ParameterPrefix));
		TestTrue(TEXT("A color on an RGBA color"), FLib::SetLinearColorByName(Component, TEXT("Rgba"), FLinearColor::Red, ParameterPrefix));
		TestTrue(TEXT("A vector on an RGB color"), FLib::SetVectorByName(Component, TEXT("Rgb"), FVector(1, 0, 0), ParameterPrefix));
		TestTrue(TEXT("A vector on 3 values"), FLib::SetVectorByName(Component, TEXT("Xyz"), FVector(1, 2, 3), ParameterPrefix));
		Fixture.NextStep(); // the messages are logged a bit later
		return Fixture.Step == 2;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineDeprecatedNamesTest, FIntegrationTest, "TouchEngine.Integration.DeprecatedNames", IntegrationTestFlags)
bool FTouchEngineDeprecatedNamesTest::RunTest(const FString& Parameters)
{
	// Names that start with "p/", "i/" or "o/" still work in every node, and are reported once
	AddExpectedMessagePlain(TEXT("Names that start with 'p/' are deprecated. Use the TouchEngine Parameter nodes with the name 'Float' instead."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("Names that start with 'i/' are deprecated. Use the TouchEngine Input nodes with the name 'in_dat' instead."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(5))
		{
			return false;
		}
		if (Fixture.Step == 0)
		{
			UTouchEngineComponentBase* Component = Fixture.Component.Get();
			float Value = 0.f;
			int64 Frame = -1;
			TestTrue(TEXT("Get TouchEngine Output reads a parameter"), FLib::GetFloatByName(Component, TEXT("p/Float"), Value, Frame, OutputPrefix));
			TestEqual(TEXT("The value of the parameter"), Value, 2.5f);
			TestTrue(TEXT("Get TouchEngine Parameter reads it too"), FLib::GetFloatInputLatestByName(Component, TEXT("p/Float"), Value, Frame, ParameterPrefix));
			TestTrue(TEXT("Set TouchEngine Parameter sets an input"), FLib::SetStringByName(Component, TEXT("i/in_dat"), TEXT("sent"), ParameterPrefix));
			Fixture.NextStep(); // Also gives the messages the time to be logged
			return false;
		}
		TestEqual(TEXT("The input was sent"), Fixture.GetDAT(TEXT("out_dat")), FString(TEXT("1x1: sent")));
		return true;
	});
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// ------------------------- Timeouts. The parameter Delay makes each cook last at least that many seconds
// ---------------------------------------------------------------------------------------------------------------------

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineFirstCookTimeoutTest, FIntegrationTest, "TouchEngine.Integration.FirstCookTimeout", IntegrationTestFlags)
bool FTouchEngineFirstCookTimeoutTest::RunTest(const FString& Parameters)
{
	// The first cook after a load can last longer than the Cook Timeout, the next ones cannot
	AddExpectedErrorPlain(TEXT("timed-out"), EAutomationExpectedErrorFlags::Contains, 0);
	const TSharedRef<FFixture> Fixture = MakeShared<FFixture>(TEXT("TouchEngineTest.tox"));
	Fixture->Component->CookTimeout = 0.1;
	RunUntilDone(*this, Fixture, [this](FFixture& Fixture)
	{
		if (Fixture.Step == 0 && Fixture.NumLoaded > 0)
		{
			TestTrue(TEXT("Set Delay"), FLib::SetFloatByName(Fixture.Component.Get(), TEXT("Delay"), 0.5f, ParameterPrefix));
			Fixture.NextStep();
		}
		Fixture.Tick();
		const TArray<UTouchEngineTestListener::FEndedFrame>& Frames = Fixture.Listener->Frames;
		if (Frames.Num() < 2)
		{
			return false;
		}
		TestEqual(TEXT("The first cook"), Frames[0].Result, ECookFrameResult::Success);
		TestEqual(*FString::Printf(TEXT("The second cook, which took %.3f s"), Frames[1].Data.Latency), Frames[1].Result, ECookFrameResult::TouchEngineCookTimeout);
		return true;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineSynchronizedRecoversTest, FIntegrationTest, "TouchEngine.Integration.SynchronizedRecovers", IntegrationTestFlags)
bool FTouchEngineSynchronizedRecoversTest::RunTest(const FString& Parameters)
{
	// In Synchronized mode, a cook that times out must not make the next ones time out too
	AddExpectedErrorPlain(TEXT("timed-out"), EAutomationExpectedErrorFlags::Contains, 0);
	RunUntilDone(*this, MakeShared<FFixture>(TEXT("TouchEngineTest.tox")), [this](FFixture& Fixture)
	{
		if (!Fixture.Tick(5))
		{
			return false;
		}
		UTouchEngineComponentBase* Component = Fixture.Component.Get();
		if (Fixture.Step == 0)
		{
			Component->CookTimeout = 0.1;
			TestTrue(TEXT("Set Delay"), FLib::SetFloatByName(Component, TEXT("Delay"), 0.5f, ParameterPrefix));
			Fixture.NextStep();
		}
		else if (Fixture.Step == 1 && Fixture.Listener->Count(ECookFrameResult::TouchEngineCookTimeout) > 0)
		{
			// Set while TouchEngine is still busy with the cook that timed out: it has to be sent with the next one. From then on the cooks are
			// shorter than the timeout, but longer than the time between two ticks: a cook that waits for the previous one never catches up.
			TestTrue(TEXT("Set Delay to less than the timeout"), FLib::SetFloatByName(Component, TEXT("Delay"), 0.1f, ParameterPrefix));
			Component->CookTimeout = 2.0;
			Fixture.Listener->Frames.Reset();
			Fixture.NextStep();
		}
		else if (Fixture.Step == 2)
		{
			// Back to normal: each tick waits for its own frame and gets it. When a cook is stuck behind another one, its result only comes in a later
			// tick, after this one waited for the whole timeout.
			const TArray<UTouchEngineTestListener::FEndedFrame>& Frames = Fixture.Listener->Frames;
			constexpr int32 NumFrames = 10;
			bool bIsBackToNormal = Frames.Num() >= NumFrames;
			for (int32 i = Frames.Num() - NumFrames; bIsBackToNormal && i < Frames.Num(); ++i)
			{
				bIsBackToNormal = Frames[i].Result == ECookFrameResult::Success && Frames[i].Data.TickLatency == 0;
			}
			if (bIsBackToNormal)
			{
				const FTouchEngineCHOP CHOP = Fixture.GetCHOP(TEXT("out_wait"));
				TestTrue(TEXT("The value set during the timeout is used"), CHOP.GetNumChannels() == 1 && CHOP.Channels[0].Values[0] == 0.1f);
				return true;
			}
		}
		return false;
	}, 30.0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// ------------------------- Textures. in_top is sent to out_top unchanged
// ---------------------------------------------------------------------------------------------------------------------

namespace UE::TouchEngine::Tests
{
	/** Sends a texture on every tick. The output has to show them in order, and in Synchronized mode the one that was just sent */
	void TestTextureOnEachFrame(FAutomationTestBase& Test, const ETouchEngineCookMode CookMode)
	{
		struct FState
		{
			int32 NumRead = 0;
			int32 LastShown = 0;
			TArray<FString> Wrong;
		};
		constexpr int32 NumFrames = 400;
		const TSharedRef<FFixture> Fixture = MakeShared<FFixture>(TEXT("TouchEngineTest.tox"), CookMode);
		UTextureRenderTarget2D* RenderTarget = Fixture->MakeRenderTarget(512);
		RunUntilDone(Test, Fixture, [&Test, RenderTarget, CookMode, State = MakeShared<FState>()](FFixture& Fixture)
		{
			if (Fixture.NumLoaded == 0)
			{
				Fixture.Tick();
				return false;
			}
			const int32 Index = Fixture.NumTicks + 1;
			FFrameColor::Draw(Fixture, RenderTarget, Index);
			FLib::SetTextureByName(Fixture.Component.Get(), TEXT("in_top"), RenderTarget, InputPrefix);
			Fixture.Tick();

			if (Index % 5 == 0) // reading the texture back takes much longer than the rest
			{
				const FColor Color = Fixture.GetTextureColor(TEXT("out_top"));
				if (FFrameColor::IsFromUnreal(Color)) // otherwise it still shows its own picture
				{
					++State->NumRead;
					int32 Shown = Index;
					while (Shown > 0 && Shown > Index - 100 && !FFrameColor::Matches(Color, Shown))
					{
						--Shown;
					}
					if (Shown < State->LastShown || !FFrameColor::Matches(Color, Shown) || (CookMode == ETouchEngineCookMode::Synchronized && Shown != Index))
					{
						State->Wrong.Add(FString::Printf(TEXT("frame %d shows the texture of frame %d after the one of frame %d (%s)"), Index, Shown, State->LastShown, *Color.ToString()));
					}
					State->LastShown = FMath::Max(State->LastShown, Shown);
				}
			}
			if (Index < NumFrames)
			{
				return false;
			}
			Test.TestTrue(TEXT("Textures were received"), State->NumRead > 5);
			Test.TestEqual(*FString::Printf(TEXT("Wrong textures (%s)"), State->Wrong.Num() > 0 ? *State->Wrong[0] : TEXT("none")), State->Wrong.Num(), 0);
			return true;
		});
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineTOPSynchronizedTest, FIntegrationTest, "TouchEngine.Integration.TOPs.Synchronized", IntegrationTestFlags)
bool FTouchEngineTOPSynchronizedTest::RunTest(const FString& Parameters)
{
	TestTextureOnEachFrame(*this, ETouchEngineCookMode::Synchronized);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineTOPIndependentTest, FIntegrationTest, "TouchEngine.Integration.TOPs.Independent", IntegrationTestFlags)
bool FTouchEngineTOPIndependentTest::RunTest(const FString& Parameters)
{
	TestTextureOnEachFrame(*this, ETouchEngineCookMode::Independent);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineTOPBurstsTest, FIntegrationTest, "TouchEngine.Integration.TOPs.Bursts", IntegrationTestFlags)
bool FTouchEngineTOPBurstsTest::RunTest(const FString& Parameters)
{
	// Textures sent faster than TouchEngine takes them, so some are dropped. After a pause, the output has to show the last one
	struct FState
	{
		int32 NumSent = 0;
		int32 NumStale = 0;
	};
	const TSharedRef<FFixture> Fixture = MakeShared<FFixture>(TEXT("TouchEngineTest.tox"), ETouchEngineCookMode::Independent);
	Fixture->Component->InputBufferLimit = 1;
	UTextureRenderTarget2D* RenderTarget = Fixture->MakeRenderTarget(256);
	RunUntilDone(*this, Fixture, [this, RenderTarget, State = MakeShared<FState>()](FFixture& Fixture)
	{
		constexpr int32 NumBursts = 60;
		if (Fixture.NumLoaded == 0)
		{
			Fixture.Tick();
			return false;
		}

		const int32 Burst = Fixture.Step;
		if (Fixture.NumTicks <= Burst % 7)
		{
			for (int32 i = 0; i <= Burst % 3; ++i) // when several are set in the same tick, only the last one is sent
			{
				FFrameColor::Draw(Fixture, RenderTarget, ++State->NumSent);
				FLib::SetTextureByName(Fixture.Component.Get(), TEXT("in_top"), RenderTarget, InputPrefix);
			}
			Fixture.Tick();
			FPlatformProcess::Sleep(0.004f * (Burst % 5)); // the cooks end at another moment of the tick in each burst
			return false;
		}

		Fixture.Tick();
		if (FFrameColor::Matches(Fixture.GetTextureColor(TEXT("out_top")), State->NumSent))
		{
			Fixture.NextStep();
			return Fixture.Step == NumBursts;
		}
		FPlatformProcess::Sleep(0.01f);
		if (Fixture.NumTicks > 300)
		{
			AddError(FString::Printf(TEXT("The last texture of burst %d is never shown"), Burst));
			return true;
		}
		return false;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineTOPSameTextureTest, FIntegrationTest, "TouchEngine.Integration.TOPs.SameTexture", IntegrationTestFlags)
bool FTouchEngineTOPSameTextureTest::RunTest(const FString& Parameters)
{
	// New content in the texture that is already on the input. TouchEngine has to see the change, even when it is given the same shared texture
	const TSharedRef<FFixture> Fixture = MakeShared<FFixture>(TEXT("TouchEngineTest.tox"), ETouchEngineCookMode::Independent);
	UTextureRenderTarget2D* RenderTarget = Fixture->MakeRenderTarget(256);
	RunUntilDone(*this, Fixture, [this, RenderTarget](FFixture& Fixture)
	{
		constexpr int32 NumRounds = 40;
		if (Fixture.NumLoaded == 0)
		{
			Fixture.Tick();
			return false;
		}

		const int32 Index = Fixture.Step + 1;
		if (Fixture.NumTicks == 0)
		{
			FFrameColor::Draw(Fixture, RenderTarget, Index);
			if (Fixture.Step == 0)
			{
				FLib::SetTextureByName(Fixture.Component.Get(), TEXT("in_top"), RenderTarget, InputPrefix);
			}
			else
			{
				FTouchEngineDynamicVariableStruct* Input = Fixture.FindVariable(TEXT("i/in_top"));
				Input->GetExportedTexture()->EnqueueTextureCopy(RenderTarget);
				Input->SetFrameLastUpdatedFromNextCookFrame(Fixture.Component->EngineInfo);
			}
		}

		Fixture.Tick();
		if (FFrameColor::Matches(Fixture.GetTextureColor(TEXT("out_top")), Index))
		{
			Fixture.NextStep();
			return Fixture.Step == NumRounds;
		}
		FPlatformProcess::Sleep(0.01f);
		if (Fixture.NumTicks > 300)
		{
			AddError(FString::Printf(TEXT("The new content is never shown, round %d"), Fixture.Step));
			return true;
		}
		return false;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineTOPUnsupportedFormatTest, FIntegrationTest, "TouchEngine.Integration.TOPs.UnsupportedFormat", IntegrationTestFlags)
bool FTouchEngineTOPUnsupportedFormatTest::RunTest(const FString& Parameters)
{
	// A texture that TouchEngine cannot take is reported, and the input keeps the texture it had
	AddExpectedErrorPlain(TEXT("is not supported for export to TouchEngine"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedErrorPlain(TEXT("Unable to share the Texture"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedErrorPlain(TEXT("the input keeps its previous texture"), EAutomationExpectedErrorFlags::Contains, 1);
	const TSharedRef<FFixture> Fixture = MakeShared<FFixture>(TEXT("TouchEngineTest.tox"));
	UTextureRenderTarget2D* RenderTarget = Fixture->MakeRenderTarget(256);
	RunUntilDone(*this, Fixture, [this, RenderTarget](FFixture& Fixture)
	{
		if (Fixture.NumLoaded == 0)
		{
			Fixture.Tick();
			return false;
		}

		UTouchEngineComponentBase* Component = Fixture.Component.Get();
		if (Fixture.NumTicks == 0)
		{
			if (Fixture.Step == 1)
			{
				const EPixelFormat Candidates[] = { PF_R16G16B16A16_UINT, PF_R8G8B8A8_UINT, PF_R32_UINT, PF_R8_UINT };
				const EPixelFormat* Format = Algo::FindByPredicate(Candidates, [](const EPixelFormat Candidate)
				{
					return !GEngine->GetEngineSubsystem<UTouchEngineSubsystem>()->IsSupportedPixelFormat(Candidate);
				});
				if (!TestNotNull(TEXT("A format that TouchEngine does not support"), Format))
				{
					return true;
				}
				UTexture2D* Texture = UTexture2D::CreateTransient(64, 64, *Format);
				Texture->SRGB = false;
				Texture->UpdateResource();
				Fixture.Assets.Emplace(Texture);
				FLib::SetTextureByName(Component, TEXT("in_top"), Texture, InputPrefix);
			}
			else
			{
				FFrameColor::Draw(Fixture, RenderTarget, Fixture.Step + 1);
				FLib::SetTextureByName(Component, TEXT("in_top"), RenderTarget, InputPrefix);
			}
		}

		Fixture.Tick();
		if (Fixture.NumTicks < 10)
		{
			return false;
		}
		const FColor Color = Fixture.GetTextureColor(TEXT("out_top"));
		TestTrue(FString::Printf(TEXT("Step %d: the output is %s"), Fixture.Step, *Color.ToString()), FFrameColor::Matches(Color, Fixture.Step == 1 ? 1 : Fixture.Step + 1));
		Fixture.NextStep();
		return Fixture.Step == 3;
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTouchEngineTOPStopTest, FIntegrationTest, "TouchEngine.Integration.TOPs.StopWhileExporting", IntegrationTestFlags)
bool FTouchEngineTOPStopTest::RunTest(const FString& Parameters)
{
	// TouchEngine is stopped, or loads the file again, while a texture is still being copied for it by the render thread. No error, and it still works after that
	const TSharedRef<FFixture> Fixture = MakeShared<FFixture>(TEXT("TouchEngineTest.tox"), ETouchEngineCookMode::Independent);
	UTextureRenderTarget2D* RenderTarget = Fixture->MakeRenderTarget(1024);
	RunUntilDone(*this, Fixture, [this, RenderTarget](FFixture& Fixture)
	{
		constexpr int32 NumRounds = 5;
		if (Fixture.NumLoaded <= Fixture.Step)
		{
			Fixture.Tick();
			return false;
		}

		FFrameColor::Draw(Fixture, RenderTarget, 1);
		FLib::SetTextureByName(Fixture.Component.Get(), TEXT("in_top"), RenderTarget, InputPrefix);
		if (!FFrameColor::Matches(Fixture.GetTextureColor(TEXT("out_top")), 1))
		{
			Fixture.Tick();
			return false;
		}

		// Lets the running cook end, then keeps the render thread busy so the copy of the last texture is still waiting when TouchEngine stops
		FPlatformProcess::Sleep(0.05f);
		Fixture.Tick();
		FPlatformProcess::Sleep(0.05f);
		ENQUEUE_RENDER_COMMAND(TouchEngineTestBusy)([](FRHICommandListImmediate&) { FPlatformProcess::Sleep(0.1f); });
		FLib::SetTextureByName(Fixture.Component.Get(), TEXT("in_top"), RenderTarget, InputPrefix);
		Fixture.Tick();

		++Fixture.Step;
		if (Fixture.Step % 2 == 0)
		{
			Fixture.Component->LoadTox(true);
		}
		else
		{
			Fixture.Component->StopTouchEngine();
			if (Fixture.Step < NumRounds)
			{
				Fixture.Component->LoadTox(false);
			}
		}
		return Fixture.Step == NumRounds;
	});
	return true;
}

#endif
