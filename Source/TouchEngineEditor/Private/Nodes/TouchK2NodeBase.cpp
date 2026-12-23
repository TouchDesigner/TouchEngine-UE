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

#include "TouchK2NodeBase.h"

#include "Blueprint/TouchBlueprintFunctionLibrary.h"
#include "Blueprint/TouchEngineComponent.h"
#include "Engine/TouchVariables.h"

#include "EdGraphSchema_K2.h"
#include "Engine/Texture2D.h"
#include "GraphEditorSettings.h"
#include "KismetCompiler.h"

#define LOCTEXT_NAMESPACE "TouchK2NodeBase"


const FName UTouchK2NodeBase::LegacyNameWarningID { TEXT("LegacyParamNames") };

const FName UTouchK2NodeBase::FPinNames::ParameterName          { TEXT("ParameterName") };
const FName UTouchK2NodeBase::FPinNames::InputName				{ TEXT("InputName") };
const FName UTouchK2NodeBase::FPinNames::OutputName				{ TEXT("OutputName") };
// const FName UTouchK2NodeBase::FPinNames::OutputValue			{ TEXT("OutputValue") };
const FName UTouchK2NodeBase::FPinNames::Prefix                 { TEXT("Prefix") };
const FName UTouchK2NodeBase::FPinNames::Result					{ TEXT("Result") };
const FName UTouchK2NodeBase::FPinNames::TouchEngineComponent	{ TEXT("TouchEngineComponent") };
const FName UTouchK2NodeBase::FPinNames::Value					{ TEXT("Value") };
const FName UTouchK2NodeBase::FPinNames::FrameLastUpdated	{ TEXT("FrameLastUpdated") };
const TArray<FName> UTouchK2NodeBase::FPinNames::DefaultInputs {TouchEngineComponent, InputName, Value};

const FName UTouchK2NodeBase::FFunctionParametersNames::TouchEngineComponent	{ TEXT("Target") };
const FName UTouchK2NodeBase::FFunctionParametersNames::ParameterName			{ TEXT("VarName") };
const FName UTouchK2NodeBase::FFunctionParametersNames::Value					{ TEXT("Value") };
const FName UTouchK2NodeBase::FFunctionParametersNames::Prefix					{ TEXT("Prefix") };
const FName UTouchK2NodeBase::FFunctionParametersNames::OutputFrameLastUpdated	{ TEXT("FrameLastUpdated") };
const TArray<FName> UTouchK2NodeBase::FFunctionParametersNames::DefaultParameters {TouchEngineComponent, ParameterName, Value, Prefix};

FSlateIcon UTouchK2NodeBase::GetIconAndTint(FLinearColor& OutColor) const
{
	OutColor = GetDefault<UGraphEditorSettings>()->FunctionCallNodeTitleColor;

	static FSlateIcon Icon("EditorStyle", "Kismet.AllClasses.FunctionIcon");
	return Icon;
}

FLinearColor UTouchK2NodeBase::GetNodeTitleColor() const
{
	return GetDefault<UGraphEditorSettings>()->FunctionCallNodeTitleColor;
}

FText UTouchK2NodeBase::GetTooltipText() const
{
	TArray<FText> Lines { GetNodeSummary(), FText::GetEmpty() };
	for (const FName& PinName : GetDescribedPins())
	{
		const FText DisplayName = PinName == FPinNames::TouchEngineComponent
			? UTouchEngineComponentBase::StaticClass()->GetDisplayNameText()
			: FText::FromString(FName::NameToDisplayString(PinName.ToString(), false));
		Lines.Add(FText::Format(LOCTEXT("NodeTooltip_Pin", "{0}: {1}"), DisplayName, GetPinDescription(PinName)));
	}
	return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

FText UTouchK2NodeBase::GetKeywords() const
{
	return LOCTEXT("Keywords", "TouchEngine TouchDesigner tox value variable CHOP DAT TOP");
}

void UTouchK2NodeBase::GetPinHoverText(const UEdGraphPin& Pin, FString& HoverTextOut) const
{
	Super::GetPinHoverText(Pin, HoverTextOut);

	const FText Description = GetPinDescription(Pin.PinName);
	if (!Description.IsEmpty())
	{
		HoverTextOut.TrimEndInline();
		HoverTextOut += TEXT("\n\n") + Description.ToString();
	}
}

FText UTouchK2NodeBase::GetPinDescription(const FName& PinName) const
{
	if (PinName == FPinNames::TouchEngineComponent)
	{
		return LOCTEXT("Pin_Component", "the component that runs the tox file. The tox file has to be loaded: use this node once On Tox Loaded was called, or when Is Running is true.");
	}
	return FText::GetEmpty();
}

FText UTouchK2NodeBase::GetMenuCategory() const
{
	return LOCTEXT("TouchEngine_MenuCategory", "TouchEngine|Properties");
}

FName UTouchK2NodeBase::GetCategoryNameChecked(const UEdGraphPin* InPin)
{
	check(InPin);
	return InPin->PinType.PinSubCategory.IsNone() ? InPin->PinType.PinCategory : InPin->PinType.PinSubCategory;
}

bool UTouchK2NodeBase::WarnIfLegacyName(FKismetCompilerContext& CompilerContext, const FName& NamePinName, const FString& NodePrefix) const
{
	const UEdGraphPin* NamePin = FindPinChecked(NamePinName);
	const FString VarName = NamePin->HasAnyConnections() ? FString() : NamePin->DefaultValue; // A connected name is only known, and reported, when it is used
	const bool bIsParameter = VarName.StartsWith(TEXT("p/"));
	const bool bIsInput = VarName.StartsWith(TEXT("i/"));
	const bool bIsOutput = VarName.StartsWith(TEXT("o/"));
	if (!bIsParameter && !bIsInput && !bIsOutput)
	{
		return false;
	}

	const FText Prefix = FText::FromString(VarName.Left(2));
	const FText CleanName = FText::FromString(VarName.RightChop(2));
	FText Message;
	if (VarName.StartsWith(NodePrefix))
	{
		Message = FText::Format(LOCTEXT("LegacyNameSameNode", "@@: names that start with \"{0}\" are deprecated. Use the name \"{1}\" instead."), Prefix, CleanName);
	}
	else
	{
		const bool bIsSetter = FindPinChecked(FPinNames::Value)->Direction == EGPD_Input;
		const FText NodeTitle = bIsOutput ? LOCTEXT("LegacyName_GetOutput", "Get TouchEngine Output")
			: bIsParameter ? (bIsSetter ? LOCTEXT("LegacyName_SetParameter", "Set TouchEngine Parameter") : LOCTEXT("LegacyName_GetParameter", "Get TouchEngine Parameter"))
			: (bIsSetter ? LOCTEXT("LegacyName_SetInput", "Set TouchEngine Input") : LOCTEXT("LegacyName_GetInput", "Get TouchEngine Input"));
		Message = FText::Format(LOCTEXT("LegacyNameOtherNode", "@@: names that start with \"{0}\" are deprecated. Use the node {2} with the name \"{1}\" instead."), Prefix, CleanName, NodeTitle);
	}
	CompilerContext.MessageLog.Warning(LegacyNameWarningID, *Message.ToString(), this);
	return true;
}

void UTouchK2NodeBase::ValidateComponentPin(FKismetCompilerContext& CompilerContext) const
{
	if (!FindPinChecked(FPinNames::TouchEngineComponent)->HasAnyConnections())
	{
		CompilerContext.MessageLog.Error(*LOCTEXT("ComponentPinNotConnected", "@@: connect a TouchEngine Component to the node.").ToString(), this);
	}
}

void UTouchK2NodeBase::ResetValuePinType(UEdGraphPin* ValuePin)
{
	ValuePin->PinType.ResetToDefaults();
	ValuePin->PinType.PinCategory = UEdGraphSchema_K2::PC_Wildcard;
}

void UTouchK2NodeBase::ReportInvalidValuePin(FKismetCompilerContext& CompilerContext, UEdGraphPin* ValuePin)
{
	if (!ValuePin || ValuePin->PinType.PinCategory == UEdGraphSchema_K2::PC_Wildcard)
	{
		CompilerContext.MessageLog.Error(*LOCTEXT("ValuePinNotConnected", "@@: connect the Value pin, so the node knows which type of value to use.").ToString(), this);
	}
	else
	{
		CompilerContext.MessageLog.Error(*FText::Format(LOCTEXT("ValuePinUnsupported", "@@: the Value pin type '{0}' is not supported by TouchEngine."),
			UEdGraphSchema_K2::TypeToText(ValuePin->PinType)).ToString(), this);
	}

	BreakAllNodeLinks();
}

bool UTouchK2NodeBase::IsConnectionDisallowed(const UEdGraphPin* MyPin, const UEdGraphPin* OtherPin, FString& OutReason) const
{
	// Only judge what the Value pin is about to become: a typed Value pin is checked by the schema's normal type matching, and a wildcard or
	// exec on the other side, or two pins of the same direction, are left to the schema, which has better reasons for those.
	if (MyPin && OtherPin && MyPin->PinName == FPinNames::Value && MyPin->Direction != OtherPin->Direction
		&& MyPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Wildcard
		&& OtherPin->PinType.PinCategory != UEdGraphSchema_K2::PC_Wildcard
		&& OtherPin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec
		&& !IsPinCategoryValid(OtherPin))
	{
		OutReason = FText::Format(LOCTEXT("ValuePinTypeRefused", "{0} can't use a {1} value."),
			GetNodeTitle(ENodeTitleType::MenuTitle), UEdGraphSchema_K2::TypeToText(OtherPin->PinType)).ToString();
		return true;
	}
	return Super::IsConnectionDisallowed(MyPin, OtherPin, OutReason);
}

bool UTouchK2NodeBase::IsCHOPInputStruct(const UEdGraphPin* Pin)
{
	if (!Pin || Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Struct || Pin->PinType.ContainerType != EPinContainerType::None)
	{
		return false;
	}
	const UObject* PinSubCategoryObject = Pin->PinType.PinSubCategoryObject.Get();
	return PinSubCategoryObject && (PinSubCategoryObject->GetFName() == TBaseStructure<FTouchEngineCHOP>::Get()->GetFName() ||
		PinSubCategoryObject->GetFName() == TBaseStructure<FTouchEngineCHOPChannel>::Get()->GetFName());
}

bool UTouchK2NodeBase::IsPinCategoryValid(const UEdGraphPin* Pin) const
{
	const FName PinCategory = Pin->PinType.PinCategory;

	// There is a setter and a getter for arrays of these types only, and none for sets and maps
	const bool bIsSupportedArray = Pin->PinType.ContainerType == EPinContainerType::Array
		&& (PinCategory == UEdGraphSchema_K2::PC_Real || PinCategory == UEdGraphSchema_K2::PC_Int || PinCategory == UEdGraphSchema_K2::PC_String);
	if (Pin->PinType.ContainerType != EPinContainerType::None && !bIsSupportedArray)
	{
		return false;
	}

	if (PinCategory == UEdGraphSchema_K2::PC_Object)
	{
		// Any class of texture can be set. The getters return a Texture 2D or a Texture, which only fits a pin of that class or of one of its parents.
		const UEdGraphPin* ValuePin = FindPin(FPinNames::Value);
		const UClass* PinClass = Cast<UClass>(Pin->PinType.PinSubCategoryObject.Get()); // null if the class was deleted or unloaded
		if (!PinClass)
		{
			return false;
		}
		return ValuePin && ValuePin->Direction == EGPD_Input
			? PinClass->IsChildOf<UTexture>()
			: PinClass == UTexture2D::StaticClass() || UTexture::StaticClass()->IsChildOf(PinClass);
	}

	if (PinCategory == UEdGraphSchema_K2::PC_Real)
	{
		// In case of call we need to call the function one more time but with subcategory
		if (const FName PinSubCategory = Pin->PinType.PinSubCategory; !PinSubCategory.IsNone())
		{
			return IsPinCategoryValidInternal(Pin, PinSubCategory);
		}
	}

	return IsPinCategoryValidInternal(Pin, PinCategory);
}

UEdGraphPin* UTouchK2NodeBase::CreateTouchComponentPin()
{
	UEdGraphPin* InObjectPin = CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Object, UTouchEngineComponentBase::StaticClass(), FPinNames::TouchEngineComponent);
	if (ensure(InObjectPin))
	{
		// Workaround to prevent 'TouchEngine' from becoming 'Touch Engine'.
		// We override the GetPinNameOverride function and use the PinFriendlyName there.
		// We have to set bAllowFriendlyName to false to prevent UEdGraphSchema_K2::GetPinDisplayName
		// from overriding the overridden name (yeah, it's stupid that the override gets overridden there)
		InObjectPin->PinFriendlyName = UTouchEngineComponentBase::StaticClass()->GetDisplayNameText();
		InObjectPin->bAllowFriendlyName = false;
	}
	return InObjectPin;
}

bool UTouchK2NodeBase::IsPinCategoryValidInternal(const UEdGraphPin* InPin, const FName& InPinCategory)
{
	if (InPinCategory == UEdGraphSchema_K2::PC_Float ||
		InPinCategory == UEdGraphSchema_K2::PC_Double ||
		InPinCategory == UEdGraphSchema_K2::PC_Int ||
		InPinCategory == UEdGraphSchema_K2::PC_Int64 ||
		InPinCategory == UEdGraphSchema_K2::PC_Boolean ||
		InPinCategory == UEdGraphSchema_K2::PC_Name ||
		InPinCategory == UEdGraphSchema_K2::PC_Int ||
		InPinCategory == UEdGraphSchema_K2::PC_Byte ||
		InPinCategory == UEdGraphSchema_K2::PC_String ||
		InPinCategory == UEdGraphSchema_K2::PC_Text ||
		InPinCategory == UEdGraphSchema_K2::PC_Enum
		)
	{
		return true;
	}
	if (InPinCategory == UEdGraphSchema_K2::PC_Struct)
	{
		if (const UObject* PinSubCategoryObject = InPin->PinType.PinSubCategoryObject.Get())
		{
			if (PinSubCategoryObject->GetFName() == TBaseStructure<FVector>::Get()->GetFName())
			{
				return true;
			}
			if (PinSubCategoryObject->GetFName() == TBaseStructure<FVector4>::Get()->GetFName())
			{
				return true;
			}
			if (PinSubCategoryObject->GetFName() == TBaseStructure<FVector2D>::Get()->GetFName())
			{
				return true;
			}
			if (PinSubCategoryObject->GetFName() == TBaseStructure<FColor>::Get()->GetFName())
			{
				return true;
			}
			if (PinSubCategoryObject->GetFName() == TBaseStructure<FLinearColor>::Get()->GetFName())
			{
				return true;
			}
		}
	}

	return false;
}

#undef LOCTEXT_NAMESPACE