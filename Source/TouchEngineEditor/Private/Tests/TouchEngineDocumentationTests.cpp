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

// Checks that everything the plugin shows in Blueprints and in the Details panel has a description. The tooltips are the documentation people
// see in the editor, and the only one that the editor's MCP server gives to agents.
// See docs/install.md for how to run the tests.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/TouchEngineComponent.h"
#include "TouchK2NodeBase.h"

#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "UObject/UObjectIterator.h"

namespace UE::TouchEngine::Tests
{
	bool HasToolTip(const FField& Field) { return !Field.GetMetaData(TEXT("ToolTip")).IsEmpty(); }
	bool HasToolTip(const UField& Field) { return !Field.GetMetaData(TEXT("ToolTip")).IsEmpty(); }

	/** The descriptions that are missing for a function or a delegate signature: ToolTip has to describe every parameter with "@param" and the returned value with "@return" */
	void FindMissingParameters(const UFunction& Function, const FString& ToolTip, const FString& Name, TArray<FString>& OutMissing)
	{
		for (TFieldIterator<FProperty> It(&Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			const bool bIsReturn = It->HasAnyPropertyFlags(CPF_ReturnParm);
			const FString Tag = bIsReturn ? FString(TEXT("@return")) : TEXT("@param ") + It->GetName();
			const int32 Index = ToolTip.Find(Tag);
			// The tag has to be followed by something else than the end of a longer name
			if (Index == INDEX_NONE || !ToolTip.IsValidIndex(Index + Tag.Len()) || !FChar::IsWhitespace(ToolTip[Index + Tag.Len()]))
			{
				OutMissing.Add(FString::Printf(TEXT("%s: %s"), *Name, *Tag));
			}
		}
	}

	void FindMissingInStruct(const UStruct& Struct, TArray<FString>& OutMissing)
	{
		if (!HasToolTip(Struct))
		{
			OutMissing.Add(Struct.GetName());
		}

		for (const FProperty* Property : TFieldRange<FProperty>(&Struct, EFieldIterationFlags::None))
		{
			// Transient and not visible in Blueprints: only there to get a widget in the Details panel
			const bool bIsWidgetOnly = Property->HasAllPropertyFlags(CPF_Edit | CPF_Transient) && !Property->HasAnyPropertyFlags(CPF_BlueprintVisible);
			if (!Property->HasAnyPropertyFlags(CPF_Edit | CPF_BlueprintVisible | CPF_BlueprintAssignable) || bIsWidgetOnly || Property->HasMetaData(TEXT("DeprecatedProperty")))
			{
				continue;
			}
			const FString Name = Struct.GetName() + TEXT(".") + Property->GetName();
			if (!HasToolTip(*Property))
			{
				OutMissing.Add(Name);
			}
			else if (const FMulticastDelegateProperty* Delegate = CastField<FMulticastDelegateProperty>(Property))
			{
				FindMissingParameters(*Delegate->SignatureFunction, Property->GetMetaData(TEXT("ToolTip")), Name, OutMissing);
			}
		}

		for (const UFunction* Function : TFieldRange<UFunction>(&Struct, EFieldIterationFlags::None))
		{
			if (Function->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintEvent)
				&& !Function->HasMetaData(TEXT("BlueprintInternalUseOnly")) && !Function->HasMetaData(TEXT("DeprecatedFunction")))
			{
				const FString Name = Struct.GetName() + TEXT(".") + Function->GetName();
				if (!HasToolTip(*Function))
				{
					OutMissing.Add(Name);
				}
				FindMissingParameters(*Function, Function->GetMetaData(TEXT("ToolTip")), Name, OutMissing);
			}
		}
	}

	bool IsShownInEditor(const UStruct& Struct)
	{
		if (Struct.HasMetaData(TEXT("BlueprintType")) || Struct.HasMetaData(TEXT("BlueprintSpawnableComponent")))
		{
			return true;
		}
		for (const FProperty* Property : TFieldRange<FProperty>(&Struct, EFieldIterationFlags::None))
		{
			if (Property->HasAnyPropertyFlags(CPF_Edit | CPF_BlueprintVisible | CPF_BlueprintAssignable))
			{
				return true;
			}
		}
		for (const UFunction* Function : TFieldRange<UFunction>(&Struct, EFieldIterationFlags::None))
		{
			if (Function->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintEvent))
			{
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineTypesDocumentedTest, "TouchEngine.Documentation.Types", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTouchEngineTypesDocumentedTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;
	const UPackage* Package = UTouchEngineComponentBase::StaticClass()->GetOutermost();

	TArray<FString> Missing;
	int32 NumChecked = 0;
	ForEachObjectWithPackage(Package, [&Missing, &NumChecked](const UObject* Object)
	{
		if (const UEnum* Enum = Cast<UEnum>(Object))
		{
			++NumChecked;
			if (Enum->GetMetaData(TEXT("ToolTip")).IsEmpty())
			{
				Missing.Add(Enum->GetName());
			}
			for (int32 i = 0; i < Enum->NumEnums() - 1; ++i) // the last one is the MAX that is added to every enum
			{
				if (!Enum->HasMetaData(TEXT("Hidden"), i) && Enum->GetMetaData(TEXT("ToolTip"), i).IsEmpty())
				{
					Missing.Add(Enum->GetNameByIndex(i).ToString());
				}
			}
		}
		else if (const UStruct* Struct = Cast<UStruct>(Object))
		{
			if (!Struct->IsA<UFunction>() && IsShownInEditor(*Struct))
			{
				++NumChecked;
				FindMissingInStruct(*Struct, Missing);
			}
		}
		return true;
	}, EGetObjectsFlags::None);

	TestTrue(TEXT("Types were checked"), NumChecked > 10);
	for (const FString& Name : Missing)
	{
		AddError(FString::Printf(TEXT("No description: %s"), *Name));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineNodesDocumentedTest, "TouchEngine.Documentation.Nodes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTouchEngineNodesDocumentedTest::RunTest(const FString& Parameters)
{
	UBlueprint* Blueprint = NewObject<UBlueprint>();
	UEdGraph* Graph = NewObject<UEdGraph>(Blueprint);
	Graph->Schema = UEdGraphSchema_K2::StaticClass();

	TArray<UClass*> NodeClasses;
	GetDerivedClasses(UTouchK2NodeBase::StaticClass(), NodeClasses);
	TestTrue(TEXT("Nodes were found"), NodeClasses.Num() >= 5);
	for (const UClass* NodeClass : NodeClasses)
	{
		UTouchK2NodeBase* Node = NewObject<UTouchK2NodeBase>(Graph, NodeClass);
		Node->AllocateDefaultPins();

		TArray<FString> Lines;
		Node->GetTooltipText().ToString().ParseIntoArrayLines(Lines);
		TestTrue(*FString::Printf(TEXT("%s tells what it does"), *NodeClass->GetName()), Lines.Num() > 0 && Lines[0].Len() > 20);
		for (const UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
			{
				continue;
			}
			// One line for each pin, with the name that the pin has on the node
			const FString PinName = Node->GetPinDisplayName(Pin).ToString();
			const FString* Line = Lines.FindByPredicate([&PinName](const FString& Candidate) { return Candidate.StartsWith(PinName + TEXT(": ")); });
			if (TestNotNull(*FString::Printf(TEXT("%s describes the pin %s"), *NodeClass->GetName(), *PinName), Line))
			{
				const FString Description = Line->RightChop(PinName.Len() + 2);
				FString HoverText;
				Node->GetPinHoverText(*Pin, HoverText);
				TestTrue(*FString::Printf(TEXT("%s describes the pin %s"), *NodeClass->GetName(), *PinName), Description.Len() > 10);
				TestTrue(*FString::Printf(TEXT("%s shows the description on the pin %s"), *NodeClass->GetName(), *PinName), HoverText.Contains(Description));
			}
		}
	}
	return true;
}

#endif
