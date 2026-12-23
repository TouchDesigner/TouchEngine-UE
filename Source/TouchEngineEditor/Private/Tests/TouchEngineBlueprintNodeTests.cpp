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

// Automation tests for the TouchEngine Blueprint nodes: which types each node takes and that it compiles with them, the names used by the
// text tools to create them, and the warnings about deprecated names. They only compile Blueprints, so they need neither TouchDesigner nor a GPU.
// See docs/install.md for how to run them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/TouchEngineComponent.h"
#include "Engine/TouchVariables.h"
#include "TouchEngineDynamicVariableStruct.h"
#include "TouchK2NodeBase.h"

#include "BlueprintEditorLibrary.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Actor.h"
#include "K2Node_Event.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/StrongObjectPtr.h"

namespace UE::TouchEngine::Tests
{
	constexpr EAutomationTestFlags NodeTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The nodes, by the name that the text tools use for them. These names are saved in text and in prompts, so they must not change. */
	const TCHAR* const SetInput = TEXT("SetTouchEngineInput");
	const TCHAR* const SetParameter = TEXT("SetTouchEngineParameter");
	const TCHAR* const GetInput = TEXT("GetTouchEngineInput");
	const TCHAR* const GetParameter = TEXT("GetTouchEngineParameter");
	const TCHAR* const GetOutput = TEXT("GetTouchEngineOutput");
	const TCHAR* const AllNodes[] = { SetInput, SetParameter, GetInput, GetParameter, GetOutput };

	/** The pin that takes the name of the variable. Its name differs between the nodes. */
	const TCHAR* GetNamePinName(const FString& NodeReference)
	{
		return NodeReference.EndsWith(TEXT("Parameter")) ? TEXT("ParameterName") : NodeReference.EndsWith(TEXT("Input")) ? TEXT("InputName") : TEXT("OutputName");
	}

	/** A Blueprint with one TouchEngine node, called from Begin Play, which reads or writes the variable Value */
	struct FNodeFixture
	{
		TStrongObjectPtr<UBlueprint> Blueprint;
		UEdGraph* Graph = nullptr;
		UTouchK2NodeBase* Node = nullptr;

		explicit FNodeFixture(const FString& NodeReference)
		{
			Blueprint.Reset(FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_TouchEngineNodeTest")),
				BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass()));
			Graph = UBlueprintEditorLibrary::FindEventGraph(Blueprint.Get());
			UBlueprintEditorLibrary::AddMemberVariable(Blueprint.Get(), TEXT("Component"), UBlueprintEditorLibrary::GetObjectReferenceType(UTouchEngineComponentBase::StaticClass()));
			Node = Cast<UTouchK2NodeBase>(UBlueprintEditorLibrary::CreateNodeFromReference(Graph, NodeReference, FVector2D(400, 0)));
			if (Node)
			{
				const UK2Node_Event* BeginPlay = UBlueprintEditorLibrary::AddEventOverride(Blueprint.Get(), TEXT("ReceiveBeginPlay"), FIntPoint::ZeroValue);
				Link(BeginPlay->FindPin(UEdGraphSchema_K2::PN_Then), Node->GetExecPin());
				Link(AddGetVariable(TEXT("Component")), Node->FindPin(TEXT("TouchEngineComponent")));
				SetName(TEXT("Test"));
			}
		}

		void SetName(const FString& Name) const
		{
			UEdGraphPin* NamePin = Node->FindPinChecked(FName(GetNamePinName(Node->GetReferenceFamilyWord())));
			GetDefault<UEdGraphSchema_K2>()->TrySetDefaultValue(*NamePin, Name);
		}

		static bool Link(UEdGraphPin* From, UEdGraphPin* To)
		{
			return From && To && GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To) && From->LinkedTo.Contains(To);
		}

		UEdGraphPin* AddGetVariable(const FName Name) const
		{
			UK2Node_VariableGet* Get = NewObject<UK2Node_VariableGet>(Graph);
			Get->VariableReference.SetSelfMember(Name);
			AddNode(Get);
			return Get->GetValuePin();
		}

		/** Adds the variable Value and links it to the node. Returns false if the node refuses its type */
		bool LinkValue(const FEdGraphPinType& Type) const
		{
			UBlueprintEditorLibrary::AddMemberVariable(Blueprint.Get(), TEXT("Value"), Type);
			UEdGraphPin* ValuePin = Node->FindPinChecked(FName(TEXT("Value")));
			if (ValuePin->Direction == EGPD_Input)
			{
				return Link(AddGetVariable(TEXT("Value")), ValuePin);
			}

			UK2Node_VariableSet* Set = NewObject<UK2Node_VariableSet>(Graph);
			Set->VariableReference.SetSelfMember(TEXT("Value"));
			AddNode(Set);
			Link(Node->FindPin(UEdGraphSchema_K2::PN_Then), Set->GetExecPin());
			return Link(ValuePin, Set->FindPin(FName(TEXT("Value")), EGPD_Input));
		}

		/** Compiles the Blueprint and returns the errors and the warnings */
		TArray<FString> Compile(int32* OutNumErrors = nullptr) const
		{
			FCompilerResultsLog Results;
			Results.bSilentMode = true;
			FKismetEditorUtilities::CompileBlueprint(Blueprint.Get(), EBlueprintCompileOptions::SkipGarbageCollection, &Results);

			TArray<FString> Messages;
			for (const TSharedRef<FTokenizedMessage>& Message : Results.Messages)
			{
				if (Message->GetSeverity() == EMessageSeverity::Error || Message->GetSeverity() == EMessageSeverity::Warning)
				{
					Messages.Add(Message->ToText().ToString());
				}
			}
			if (OutNumErrors)
			{
				*OutNumErrors = Results.NumErrors;
			}
			return Messages;
		}

	private:
		void AddNode(UK2Node* NewNode) const
		{
			Graph->AddNode(NewNode, false, false);
			NewNode->CreateNewGuid();
			NewNode->PostPlacedNewNode();
			NewNode->AllocateDefaultPins();
		}
	};

	struct FValueType
	{
		const TCHAR* Name;
		FEdGraphPinType Type;
		/** The nodes that take it, in the order of AllNodes: S for Set Input, P for Set Parameter, i for Get Input, p for Get Parameter, o for Get Output */
		const TCHAR* Nodes;
	};

	TArray<FValueType> GetValueTypes()
	{
		using FLib = UBlueprintEditorLibrary;
		const auto Basic = [](const TCHAR* Name) { return FLib::GetBasicTypeByName(Name); };
		const auto Struct = [](const UScriptStruct* Type) { return FLib::GetStructType(Type); };
		const auto Object = [](const UClass* Type) { return FLib::GetObjectReferenceType(Type); };
		return
		{
			{ TEXT("Float"), Basic(TEXT("float")), TEXT("SPipo") },
			{ TEXT("Double"), Basic(TEXT("double")), TEXT("SPipo") },
			{ TEXT("Integer"), Basic(TEXT("int")), TEXT("SPip") },
			{ TEXT("Integer64"), Basic(TEXT("int64")), TEXT("SPip") },
			{ TEXT("Boolean"), Basic(TEXT("bool")), TEXT("SPip") },
			{ TEXT("Byte"), Basic(TEXT("byte")), TEXT("SPip") },
			{ TEXT("Enum"), FLib::GetEnumType(StaticEnum<ETouchEngineCookMode>()), TEXT("SPip") },
			{ TEXT("Name"), Basic(TEXT("name")), TEXT("SPip") },
			{ TEXT("String"), Basic(TEXT("string")), TEXT("SPipo") },
			{ TEXT("Text"), Basic(TEXT("text")), TEXT("SPip") },
			{ TEXT("Vector2D"), Struct(TBaseStructure<FVector2D>::Get()), TEXT("SPip") },
			{ TEXT("Vector"), Struct(TBaseStructure<FVector>::Get()), TEXT("SPip") },
			{ TEXT("Vector4"), Struct(TBaseStructure<FVector4>::Get()), TEXT("SPip") },
			{ TEXT("Color"), Struct(TBaseStructure<FColor>::Get()), TEXT("SPip") },
			{ TEXT("Linear Color"), Struct(TBaseStructure<FLinearColor>::Get()), TEXT("SPip") },
			{ TEXT("Rotator"), Struct(TBaseStructure<FRotator>::Get()), TEXT("") },
			{ TEXT("Transform"), Struct(TBaseStructure<FTransform>::Get()), TEXT("") },
			{ TEXT("CHOP"), Struct(FTouchEngineCHOP::StaticStruct()), TEXT("Sio") },
			{ TEXT("CHOP Channel"), Struct(FTouchEngineCHOPChannel::StaticStruct()), TEXT("Si") },
			{ TEXT("DAT"), Object(UTouchEngineDAT::StaticClass()), TEXT("o") },
			{ TEXT("Texture"), Object(UTexture::StaticClass()), TEXT("SPipo") },
			{ TEXT("Texture 2D"), Object(UTexture2D::StaticClass()), TEXT("SPipo") },
			{ TEXT("Render Target 2D"), Object(UTextureRenderTarget2D::StaticClass()), TEXT("SP") },
			{ TEXT("Texture Cube"), Object(UTextureCube::StaticClass()), TEXT("SP") },
			{ TEXT("Object"), Object(UObject::StaticClass()), TEXT("ipo") },
			{ TEXT("Actor"), Object(AActor::StaticClass()), TEXT("") },
			{ TEXT("Class"), FLib::GetClassReferenceType(UTexture::StaticClass()), TEXT("") },
			{ TEXT("Float Array"), FLib::GetArrayType(Basic(TEXT("double"))), TEXT("SPipo") },
			{ TEXT("Integer Array"), FLib::GetArrayType(Basic(TEXT("int"))), TEXT("SPip") },
			{ TEXT("String Array"), FLib::GetArrayType(Basic(TEXT("string"))), TEXT("SPip") },
			{ TEXT("Boolean Array"), FLib::GetArrayType(Basic(TEXT("bool"))), TEXT("") },
			{ TEXT("Text Array"), FLib::GetArrayType(Basic(TEXT("text"))), TEXT("") },
			{ TEXT("Vector Array"), FLib::GetArrayType(Struct(TBaseStructure<FVector>::Get())), TEXT("") },
			{ TEXT("Texture Array"), FLib::GetArrayType(Object(UTexture2D::StaticClass())), TEXT("") },
			{ TEXT("CHOP Channel Array"), FLib::GetArrayType(Struct(FTouchEngineCHOPChannel::StaticStruct())), TEXT("") },
			{ TEXT("Float Set"), FLib::GetSetType(Basic(TEXT("double"))), TEXT("") },
			{ TEXT("String To Float Map"), FLib::GetMapType(Basic(TEXT("string")), Basic(TEXT("double"))), TEXT("") },
		};
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineNodeValueTypesTest, "TouchEngine.BlueprintNodes.ValueTypes", UE::TouchEngine::Tests::NodeTestFlags)
bool FTouchEngineNodeValueTypesTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;
	const FString NodeLetters = TEXT("SPipo");
	for (const FValueType& ValueType : GetValueTypes())
	{
		for (int32 i = 0; i < UE_ARRAY_COUNT(AllNodes); ++i)
		{
			const FString What = FString::Printf(TEXT("%s with a %s"), AllNodes[i], ValueType.Name);
			const bool bExpected = FString(ValueType.Nodes).Contains(NodeLetters.Mid(i, 1), ESearchCase::CaseSensitive);

			const FNodeFixture Fixture(AllNodes[i]);
			if (!TestNotNull(*FString::Printf(TEXT("%s can be created"), AllNodes[i]), Fixture.Node))
			{
				break;
			}
			TestEqual(*FString::Printf(TEXT("%s is accepted"), *What), Fixture.LinkValue(ValueType.Type), bExpected);
			if (Fixture.Node->FindPinChecked(FName(TEXT("Value")))->HasAnyConnections())
			{
				int32 NumErrors = 0;
				const TArray<FString> Messages = Fixture.Compile(&NumErrors);
				TestEqual(*FString::Printf(TEXT("%s compiles without errors (%s)"), *What, *FString::Join(Messages, TEXT(" / "))), NumErrors, 0);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineNodeReferencesTest, "TouchEngine.BlueprintNodes.References", UE::TouchEngine::Tests::NodeTestFlags)
bool FTouchEngineNodeReferencesTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;
	for (const TCHAR* Reference : AllNodes)
	{
		const FNodeFixture Fixture(Reference);
		if (!TestNotNull(*FString::Printf(TEXT("%s can be created"), Reference), Fixture.Node))
		{
			continue;
		}
		TestEqual(TEXT("The node is read back with the name it was created with"), UBlueprintEditorLibrary::GetNodeReference(Fixture.Node), FString(Reference));

		// They have to be found from the words of the menu too
		const FString Title = Fixture.Node->GetNodeTitle(ENodeTitleType::ListView).ToString();
		TestTrue(*FString::Printf(TEXT("'%s' is found in the palette"), *Title),
			UBlueprintEditorLibrary::FindNodeReferences(Fixture.Graph, Title).ContainsByPredicate([Reference](const FBlueprintNodeReferenceMatch& Match) { return Match.Reference == Reference; }));

		// Without a value the node has to say so
		int32 NumErrors = 0;
		const TArray<FString> Messages = Fixture.Compile(&NumErrors);
		TestTrue(TEXT("The error tells to connect Value"), NumErrors == 1 && Messages[0].Contains(TEXT("connect the Value pin")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineNodeDeprecatedNamesTest, "TouchEngine.BlueprintNodes.DeprecatedNames", UE::TouchEngine::Tests::NodeTestFlags)
bool FTouchEngineNodeDeprecatedNamesTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;
	const FEdGraphPinType Float = UBlueprintEditorLibrary::GetBasicTypeByName(TEXT("double"));
	const FEdGraphPinType CHOP = UBlueprintEditorLibrary::GetStructType(FTouchEngineCHOP::StaticStruct());

	struct FCase { const TCHAR* Node; const FEdGraphPinType& Type; const TCHAR* Name; const TCHAR* Warning; };
	const FCase Cases[] =
	{
		{ SetInput,		Float,	TEXT("Speed"),		nullptr },
		{ SetParameter,	Float,	TEXT("Speed"),		nullptr },
		{ GetInput,		Float,	TEXT("Speed"),		nullptr },
		{ GetParameter,	Float,	TEXT("Speed"),		nullptr },
		{ GetOutput,	CHOP,	TEXT("Speed"),		nullptr },
		// The node is the right one, only the name has to change
		{ SetInput,		Float,	TEXT("i/Speed"),	TEXT("Use the name \"Speed\" instead") },
		{ SetParameter,	Float,	TEXT("p/Speed"),	TEXT("Use the name \"Speed\" instead") },
		{ GetInput,		Float,	TEXT("i/Speed"),	TEXT("Use the name \"Speed\" instead") },
		{ GetParameter,	Float,	TEXT("p/Speed"),	TEXT("Use the name \"Speed\" instead") },
		{ GetOutput,	CHOP,	TEXT("o/Speed"),	TEXT("Use the name \"Speed\" instead") },
		// Another node has to be used
		{ SetInput,		Float,	TEXT("p/Speed"),	TEXT("Use the node Set TouchEngine Parameter with the name \"Speed\" instead") },
		{ SetParameter,	Float,	TEXT("i/Speed"),	TEXT("Use the node Set TouchEngine Input with the name \"Speed\" instead") },
		{ GetInput,		Float,	TEXT("p/Speed"),	TEXT("Use the node Get TouchEngine Parameter with the name \"Speed\" instead") },
		{ GetParameter,	Float,	TEXT("i/Speed"),	TEXT("Use the node Get TouchEngine Input with the name \"Speed\" instead") },
		{ GetParameter,	Float,	TEXT("o/Speed"),	TEXT("Use the node Get TouchEngine Output with the name \"Speed\" instead") },
		{ GetOutput,	Float,	TEXT("p/Speed"),	TEXT("Use the node Get TouchEngine Parameter with the name \"Speed\" instead") },
		{ GetOutput,	CHOP,	TEXT("i/Speed"),	TEXT("Use the node Get TouchEngine Input with the name \"Speed\" instead") },
		// A number cannot be an output, whatever the name
		{ GetOutput,	Float,	TEXT("Speed"),		TEXT("use the node Get TouchEngine Parameter if this reads a parameter") },
	};
	for (const FCase& Case : Cases)
	{
		const FNodeFixture Fixture(Case.Node);
		if (!TestNotNull(*FString::Printf(TEXT("%s can be created"), Case.Node), Fixture.Node))
		{
			continue;
		}
		Fixture.SetName(Case.Name);
		Fixture.LinkValue(Case.Type);

		int32 NumErrors = 0;
		const TArray<FString> Messages = Fixture.Compile(&NumErrors);
		const FString What = FString::Printf(TEXT("%s with the name %s (%s)"), Case.Node, Case.Name, *FString::Join(Messages, TEXT(" / ")));
		TestEqual(*FString::Printf(TEXT("%s: errors"), *What), NumErrors, 0);
		TestEqual(*FString::Printf(TEXT("%s: messages"), *What), Messages.Num(), Case.Warning ? 1 : 0);
		if (Case.Warning && Messages.Num() == 1)
		{
			TestTrue(*FString::Printf(TEXT("%s tells what to use"), *What), Messages[0].Contains(Case.Warning));
		}
	}
	return true;
}

#endif
