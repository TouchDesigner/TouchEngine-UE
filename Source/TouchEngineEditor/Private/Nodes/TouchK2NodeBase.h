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
#include "K2Node.h"
#include "K2Node_ReferenceIdentityInterface.h"
#include "TouchK2NodeBase.generated.h"

/**
 * Base Touch K2 blueprint node
 *
 * Implements IK2Node_ReferenceIdentityInterface so the editor's Blueprint text tools (BlueprintEditorLibrary node references, as used by the
 * Blueprint DSL) can read and create the TouchEngine nodes. Those tools only name a custom node class on their own when its name starts with
 * "K2Node_", which ours don't. Each concrete node returns its own stable word from GetReferenceFamilyWord; the base returns none and stays
 * unnameable. The words end up in saved DSL text, so don't change them.
 */
UCLASS()
class TOUCHENGINEEDITOR_API UTouchK2NodeBase : public UK2Node, public IK2Node_ReferenceIdentityInterface
{
	GENERATED_BODY()

public:
	//~ Begin UEdGraphNode implementation
	/**
	 * Make this node look like a standard function node with the 'f' icon at
	 * the corner and same color for it and the background
	 */
	virtual FSlateIcon GetIconAndTint(FLinearColor& OutColor) const override;
	virtual FLinearColor GetNodeTitleColor() const override;
	/**
	 * Describes the node and each of its pins, from GetNodeSummary and GetPinDescription.
	 * The pins are part of it because this is the only description that the editor's MCP server gives to agents: it does not send the tooltips of the pins.
	 */
	virtual FText GetTooltipText() const override;
	virtual FText GetKeywords() const override;
	/** Adds the description of the pin to its name and type */
	virtual void GetPinHoverText(const UEdGraphPin& Pin, FString& HoverTextOut) const override;
	//~ End UEdGraphNode implementation

	//~ Begin K2Node implementation
	// Implement our own node category
	virtual FText GetMenuCategory() const override;
	/**
	 * Refuses to link the wildcard Value pin to a type this node can't handle, with the reason shown while dragging (and returned to tools that
	 * link through the schema). Without it the link is made and then silently broken in NotifyPinConnectionListChanged.
	 */
	virtual bool IsConnectionDisallowed(const UEdGraphPin* MyPin, const UEdGraphPin* OtherPin, FString& OutReason) const override;
	//~ End K2Node implementation

	/** Returns whether or not the pin type can be used for this node's Value pin */
	virtual bool IsPinCategoryValid(const UEdGraphPin* Pin) const;

	/** Return the name of the category based on input pin */
	static FName GetCategoryNameChecked(const UEdGraphPin* InPin);

protected:
	/** What the node does */
	virtual FText GetNodeSummary() const { return FText::GetEmpty(); }
	/** The pins to describe in the tooltip of the node, in order */
	virtual TArray<FName> GetDescribedPins() const { return {}; }
	/** What a pin is for. Empty for the pins that need no description, such as the execution pins. */
	virtual FText GetPinDescription(const FName& PinName) const;

	/** Called from ExpandNode. Reports a compile error if no component is connected. */
	void ValidateComponentPin(FKismetCompilerContext& CompilerContext) const;

	/**
	 * Called from ExpandNode. Reports a compile warning if the name starts with "p/", "i/" or "o/", with the node and the name to use instead.
	 * There was a single node to set and a single node to get before parameters had their own, and the start of the name told what it was for.
	 * These names still work in every node, but are deprecated.
	 * @param NamePinName	The pin that holds the name
	 * @param NodePrefix	The start of the names that this node is for
	 * @return true if the name is deprecated
	 */
	bool WarnIfLegacyName(FKismetCompilerContext& CompilerContext, const FName& NamePinName, const FString& NodePrefix) const;

	/** The ID of the compile warnings about deprecated names. It has to be a FName: a string would be taken for the message. */
	static const FName LegacyNameWarningID;

	/** Called when the Value pin is disconnected, so it can be connected to any type again */
	static void ResetValuePinType(UEdGraphPin* ValuePin);

	/**
	 * Called from ExpandNode when the Value pin is unconnected or of an unsupported type. Reports a compile error that names the problem
	 * and disconnects the node, instead of leaving it in the execution chain, where the compiler only says "Unexpected node type".
	 */
	void ReportInvalidValuePin(FKismetCompilerContext& CompilerContext, UEdGraphPin* ValuePin);

	/** True for a FTouchEngineCHOP or FTouchEngineCHOPChannel pin, the CHOP types the input nodes (Set and Get TouchEngine Input) accept */
	static bool IsCHOPInputStruct(const UEdGraphPin* Pin);

	/** Common pin names used among the TouchEngine nodes */
	struct FPinNames
	{
		static const FName ParameterName; // used for TouchEngine Parameters
		static const FName InputName; // used for TouchEngine Input Variables
		static const FName OutputName; // used for TouchEngine Output Variables
		// static const FName OutputValue;
		static const FName Prefix; // Internal, part of Getter/Setter functions
		static const FName Result;
		static const FName TouchEngineComponent;
		static const FName Value;
		static const FName FrameLastUpdated;
		/** The default input Pins of a UTouchInputK2Node without exec pins. Currently FPinNames::TouchEngineComponent, FPinNames::InputName, FPinNames::Value */
		static const TArray<FName> DefaultInputs;
	};
	/** Common function parameters names used in the UTouchBlueprintFunctionLibrary functions */
	struct FFunctionParametersNames
	{
		/** Target parameter */
		static const FName TouchEngineComponent;
		/** VarName parameter */
		static const FName ParameterName;
		/** Value parameter */
		static const FName Value;
		/** Last Updated Frame parameter of type int64 */
		static const FName OutputFrameLastUpdated;
		/** Prefix parameter */
		static const FName Prefix; // Internal, part of Getter/Setter functions
		/** The default parameters of every UTouchBlueprintFunctionLibrary function. Currently all the values of FFunctionParametersNames */
		static const TArray<FName> DefaultParameters;
	};

	UEdGraphPin* CreateTouchComponentPin();

private:

	/**
	 * Check if the pin category is allowed to be used with the current node wildcard pin
	 *
	 * @param InPin Graph pin input
	 * @param InPinCategory Pin category string (ex. double, int, string)
	 * @return
	 */
	static bool IsPinCategoryValidInternal(const UEdGraphPin* InPin, const FName& InPinCategory);
};
