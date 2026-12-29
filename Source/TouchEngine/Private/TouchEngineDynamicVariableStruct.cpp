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

#include "TouchEngineDynamicVariableStruct.h"

#include "Logging.h"
#include "TouchEngineDynamicVariableStructVersion.h"
#include "Blueprint/TouchEngineComponent.h"
#include "Blueprint/TouchEngineInputFrameData.h"
#include "Engine/Texture2D.h"
#include "Engine/TouchEngine.h"
#include "Engine/TouchEngineInfo.h"
#include "Engine/Util/TouchFrameCooker.h"
#include "Styling/SlateTypes.h"
#include "Util/TouchEngineStatsGroup.h"

// ---------------------------------------------------------------------------------------------------------------------
// ------------------------- FTouchEngineDynamicVariableContainer
// ---------------------------------------------------------------------------------------------------------------------

namespace UE::TouchEngine::Private
{
	/** True if a saved value can be kept for the variable the tox file now declares under the same name */
	static bool CanKeepValue(const FTouchEngineDynamicVariableStruct& Existing, const FTouchEngineDynamicVariableStruct& Loaded)
	{
		if (Existing.VarName != Loaded.VarName || Existing.VarType != Loaded.VarType || Existing.bIsArray != Loaded.bIsArray)
		{
			return false;
		}

		// Number arrays have a fixed size in TouchDesigner (a float3 parameter that became a float4 needs 4 values), while the
		// rows of a DAT or the channels of a CHOP follow the data
		const bool bIsFixedSizeArray = Loaded.bIsArray && (Loaded.VarType == EVarType::Int || Loaded.VarType == EVarType::Double || Loaded.VarType == EVarType::Float);
		if (!bIsFixedSizeArray || Existing.Count == Loaded.Count)
		{
			return true;
		}
		// Older versions stored an RGB color as 4 values once it was edited with the color picker. The first 3 are the color: see KeepValue in ToxParametersLoaded
		return Loaded.VarType == EVarType::Double && Loaded.VarIntent == EVarIntent::Color && Loaded.Count == 3 && Existing.Count == 4;
	}

}

void FTouchEngineDynamicVariableContainer::ToxParametersLoaded(const TArray<FTouchEngineDynamicVariableStruct>& VariablesIn, const TArray<FTouchEngineDynamicVariableStruct>& VariablesOut)
{
	using namespace UE::TouchEngine::Private;

	// Keeps the value of Existing in Loaded, the variable the tox file now declares. CanKeepValue must be true.
	// A lambda rather than a function in UE::TouchEngine::Private: it reads private members, which this friend struct can access.
	auto KeepValue = [](FTouchEngineDynamicVariableStruct& Loaded, const FTouchEngineDynamicVariableStruct& Existing)
	{
		// SetValue below will override the newer dropdown data, so we save it first. There should be a better way to handle this
		TArray<FTouchEngineDynamicVariableStruct::FDropDownEntry> NewDropDownData = Loaded.DropDownData;
		const int32 LoadedCount = Loaded.Count;
		Loaded.SetValue(&Existing);
		Loaded.DropDownData = MoveTemp(NewDropDownData);

		if (Loaded.VarType == EVarType::Double && Loaded.bIsArray && Loaded.Count > LoadedCount)
		{
			// A legacy RGBA value for an RGB parameter: drop the alpha
			TArray<double> Values = Loaded.GetValueAsDoubleTArray();
			Values.SetNum(LoadedCount);
			Loaded.SetValue(Values);
		}
	};

	// if we have no data loaded
	if ((DynVars_Input.Num() == 0 && DynVars_Output.Num() == 0))
	{
		DynVars_Input = VariablesIn;
		DynVars_Output = VariablesOut;
		return;
	}

	TArray<FTouchEngineDynamicVariableStruct> InVarsCopy = VariablesIn;
	TArray<FTouchEngineDynamicVariableStruct> OutVarsCopy = VariablesOut;


	// fill out the new "variablesIn" and "variablesOut" arrays with the existing values in the "DynVars_Input" and "DynVars_Output" if possible
	for (int i = 0; i < DynVars_Input.Num(); i++)
	{
		for (int j = 0; j < InVarsCopy.Num(); j++)
		{
			if (CanKeepValue(DynVars_Input[i], InVarsCopy[j]))
			{
				KeepValue(InVarsCopy[j], DynVars_Input[i]);
				break;
			}
		}
	}
	for (int i = 0; i < DynVars_Output.Num(); i++)
	{
		for (int j = 0; j < OutVarsCopy.Num(); j++)
		{
			if (CanKeepValue(DynVars_Output[i], OutVarsCopy[j]))
			{
				KeepValue(OutVarsCopy[j], DynVars_Output[i]);
				break;
			}
		}
	}

	DynVars_Input = MoveTemp(InVarsCopy);
	DynVars_Output = MoveTemp(OutVarsCopy);
}

void FTouchEngineDynamicVariableContainer::EnsureMetadataIsSet(const TArray<FTouchEngineDynamicVariableStruct>& VariablesIn, const TArray<FTouchEngineDynamicVariableStruct>& VariablesOut)
{
	// The saved format does not keep this metadata (only undo and redo do), so it is restored from the tox file.
	// This updates the variables in place: it can run while the details panel is built from them.
	auto RestoreMetadata = [](TArray<FTouchEngineDynamicVariableStruct>& DynVars, const TArray<FTouchEngineDynamicVariableStruct>& LoadedVars)
	{
		for (FTouchEngineDynamicVariableStruct& DynVar : DynVars)
		{
			// By identifier first: the blocks of a sequence have no name, so they all have the same VarName
			auto IsSameVariable = [&DynVar](const FTouchEngineDynamicVariableStruct& Loaded)
			{
				return DynVar.VarName == Loaded.VarName && DynVar.VarType == Loaded.VarType && DynVar.bIsArray == Loaded.bIsArray;
			};
			const FTouchEngineDynamicVariableStruct* Loaded = LoadedVars.FindByPredicate([&DynVar, &IsSameVariable](const FTouchEngineDynamicVariableStruct& Candidate)
			{
				return DynVar.VarIdentifier == Candidate.VarIdentifier && IsSameVariable(Candidate);
			});
			if (!Loaded)
			{
				Loaded = LoadedVars.FindByPredicate(IsSameVariable);
			}
			if (Loaded)
			{
				DynVar.VarScope = Loaded->VarScope;
				DynVar.ParentIdentifier = Loaded->ParentIdentifier;
				DynVar.ClampMin = Loaded->ClampMin;
				DynVar.ClampMax = Loaded->ClampMax;
				DynVar.UIMin = Loaded->UIMin;
				DynVar.UIMax = Loaded->UIMax;
				DynVar.DefaultValue = Loaded->DefaultValue;
				DynVar.DropDownData = Loaded->DropDownData;
			}
		}
	};

	RestoreMetadata(DynVars_Input, VariablesIn);
	RestoreMetadata(DynVars_Output, VariablesOut);
}

bool FTouchEngineDynamicVariableContainer::HasSameVariables(const TArray<FTouchEngineDynamicVariableStruct>& VariablesIn, const TArray<FTouchEngineDynamicVariableStruct>& VariablesOut) const
{
	auto AreSame = [](const TArray<FTouchEngineDynamicVariableStruct>& DynVars, const TArray<FTouchEngineDynamicVariableStruct>& LoadedVars)
	{
		if (DynVars.Num() != LoadedVars.Num())
		{
			return false;
		}
		for (int32 i = 0; i < DynVars.Num(); ++i)
		{
			if (DynVars[i].VarIdentifier != LoadedVars[i].VarIdentifier || !UE::TouchEngine::Private::CanKeepValue(DynVars[i], LoadedVars[i]))
			{
				return false;
			}
		}
		return true;
	};
	return AreSame(DynVars_Input, VariablesIn) && AreSame(DynVars_Output, VariablesOut);
}

bool FTouchEngineDynamicVariableContainer::Identical(const FTouchEngineDynamicVariableContainer* Other, uint32 PortFlags) const
{
	if (!Other)
	{
		return false;
	}
	if (Other == this)
	{
		return true;
	}

	// Only the inputs are compared, matched by identifier. Outputs are written by TouchEngine on every cook, so comparing them would
	// make every running component differ from its Blueprint default, and Reset or Apply Instance Changes would always copy everything.
	if (DynVars_Input.Num() != Other->DynVars_Input.Num())
	{
		return false;
	}

	for (const FTouchEngineDynamicVariableStruct& Input : DynVars_Input)
	{
		const FTouchEngineDynamicVariableStruct* OtherInput = Other->DynVars_Input.FindByPredicate([&Input](const FTouchEngineDynamicVariableStruct& Candidate)
		{
			return Candidate.VarIdentifier == Input.VarIdentifier;
		});
		if (!OtherInput || !Input.Identical(OtherInput, PortFlags))
		{
			return false;
		}
	}
	return true;
}

void FTouchEngineDynamicVariableContainer::Reset()
{
	DynVars_Input = {};
	DynVars_Output = {};
}

void FTouchEngineDynamicVariableContainer::SendInputs(UE::TouchEngine::FTouchVariableManager& VariableManager, const FTouchEngineInputFrameData& FrameData)
{
	for (int32 i = 0; i < DynVars_Input.Num(); i++)
	{
		DynVars_Input[i].SendInput(VariableManager, FrameData);
	}
}

void FTouchEngineDynamicVariableContainer::GetOutputs(const UTouchEngineInfo* EngineInfo)
{
	for (int32 i = 0; i < DynVars_Output.Num(); i++)
	{
		DynVars_Output[i].GetOutput(EngineInfo);
	}
}

void FTouchEngineDynamicVariableContainer::SetupForFirstCook(const TSharedPtr<UE::TouchEngine::FTouchResourceProvider>& TouchResourceProvider)
{
	// Before start the first cook, we set the FrameLastUpdated to the first frame for all variables to ensure they will
	// all be sent on the first cook, which will pick up any value changed by the user
	for (FTouchEngineDynamicVariableStruct& Input : DynVars_Input) 
	{
		Input.FrameLastUpdated = UE::TouchEngine::FTouchFrameCooker::FIRST_FRAME_ID;
		Input.WeakTouchResourceProvider = TouchResourceProvider;
		if (Input.VarType == EVarType::Texture) // Ensure we have a valid texture content
		{
			Input.SetValue(Input.GetValueAsTexture());
		}
	}
}

TMap<FString, FTouchEngineDynamicVariableStruct> FTouchEngineDynamicVariableContainer::CopyInputsForCook(int64 CurrentFrameID)
{
	TMap<FString, FTouchEngineDynamicVariableStruct> VariablesForCook;
	
	for (FTouchEngineDynamicVariableStruct& Input : DynVars_Input)
	{
		if (Input.FrameLastUpdated == -1)
		{
			// Force sending Inputs that have not been set or that have been reset
			Input.FrameLastUpdated = CurrentFrameID;
		}
		if (Input.FrameLastUpdated == CurrentFrameID) 
		{
			VariablesForCook.Add(Input.VarIdentifier, Input);
			if (Input.bNeedBoolReset) // we reset the pulse values
			{
				Input.SetValue(false);
				Input.bNeedBoolReset = false;
			}
		}
	}
	
	return VariablesForCook;
}

FTouchEngineDynamicVariableStruct* FTouchEngineDynamicVariableContainer::GetDynamicVariableByName(const FString& VarName)
{
	FTouchEngineDynamicVariableStruct* Var = nullptr;

	for (int i = 0; i < DynVars_Input.Num(); i++)
	{
		if (DynVars_Input[i].VarName == VarName)
		{
			if (!Var)
			{
				Var = &DynVars_Input[i];
			}
			else
			{
				// variable with duplicate names, don't try to distinguish between them
				return nullptr;
			}
		}
	}

	for (int i = 0; i < DynVars_Output.Num(); i++)
	{
		if (DynVars_Output[i].VarName == VarName)
		{
			if (!Var)
			{
				Var = &DynVars_Output[i];
			}
			else
			{
				// variable with duplicate names, don't try to distinguish between them
				return nullptr;
			}
		}
	}
	return Var;
}

FTouchEngineDynamicVariableStruct* FTouchEngineDynamicVariableContainer::GetDynamicVariableByIdentifier(const FString& VarIdentifier)
{
	for (int32 i = 0; i < DynVars_Input.Num(); i++)
	{
		if (DynVars_Input[i].VarIdentifier.Equals(VarIdentifier) || DynVars_Input[i].VarLabel.Equals(VarIdentifier) || DynVars_Input[i].VarName.Equals(VarIdentifier))
		{
			return &DynVars_Input[i];
		}
	}

	for (int32 i = 0; i < DynVars_Output.Num(); i++)
	{
		if (DynVars_Output[i].VarIdentifier.Equals(VarIdentifier) || DynVars_Output[i].VarLabel.Equals(VarIdentifier) || DynVars_Output[i].VarName.Equals(VarIdentifier))
		{
			return &DynVars_Output[i];
		}
	}
	return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// ------------------------- FTouchEngineDynamicVariableStruct
// ---------------------------------------------------------------------------------------------------------------------

FTouchEngineDynamicVariableStruct::~FTouchEngineDynamicVariableStruct()
{
	Clear();
}

void FTouchEngineDynamicVariableStruct::Copy(const FTouchEngineDynamicVariableStruct* Other)
{
	if (!Other || Other == this)
	{
		return;
	}

	// Free the current value before the fields that describe it change
	Clear();

	VarLabel = Other->VarLabel;
	VarName = Other->VarName;
	VarIdentifier = Other->VarIdentifier;
	ParentIdentifier = Other->ParentIdentifier;
	VarScope = Other->VarScope;
	VarType = Other->VarType;
	VarIntent = Other->VarIntent;
	Count = Other->Count;
	Size = Other->Size;
	bIsArray = Other->bIsArray;
	bNeedBoolReset = Other->bNeedBoolReset;
	bSendEmptyValue = Other->bSendEmptyValue;

	ClampMin = Other->ClampMin;
	ClampMax = Other->ClampMax;
	UIMin = Other->UIMin;
	UIMax = Other->UIMax;
	DefaultValue = Other->DefaultValue;

	CopyValueFrom(*Other);
	ChannelNames = Other->ChannelNames;
	ExportedTexture = Other->ExportedTexture; // As our ExportedTexture are never re-written into until they are unused, it should be safe to just have the same pointer
	WeakTouchResourceProvider = Other->WeakTouchResourceProvider;
#if WITH_EDITORONLY_DATA
	CopyEditorProperties(*Other);
#endif

	FrameLastUpdated = Other->FrameLastUpdated;
	DropDownData = Other->DropDownData;
}

void FTouchEngineDynamicVariableStruct::Clear()
{
	DECLARE_SCOPE_CYCLE_COUNTER(TEXT("DynVar - Clear"), STAT_TE_FTouchEngineDynamicVariableStructClear, STATGROUP_TouchEngine);

	// We are not clearing the ClampMin, the ClampMax and the DefaultValue as this is called from SetValue which would reset them.
	// It should be fine as a DynamicVar is not supposed to change type

	if (ValueStorage == EValueStorage::None)
	{
		Value = nullptr;
		return;
	}

	// Free by how the value was allocated, not by VarType, bIsArray or Count, which can have changed since
	switch (ValueStorage)
	{
	case EValueStorage::Bool:
		delete[] static_cast<bool*>(Value);
		break;
	case EValueStorage::Int:
		delete[] static_cast<int32*>(Value);
		break;
	case EValueStorage::Double:
		delete[] static_cast<double*>(Value);
		break;
	case EValueStorage::Float:
		delete[] static_cast<float*>(Value);
		break;
	case EValueStorage::String:
		delete[] static_cast<char*>(Value);
		break;
	case EValueStorage::StringArray:
		{
			char** Cells = static_cast<char**>(Value);
			for (int32 i = 0; i < ValueNum; ++i)
			{
				delete[] Cells[i];
			}
			delete[] Cells;
			break;
		}
	case EValueStorage::FloatChannels:
		{
			float** Channels = static_cast<float**>(Value);
			for (int32 i = 0; i < ValueNum; ++i)
			{
				delete[] Channels[i];
			}
			delete[] Channels;
			break;
		}
	case EValueStorage::Texture:
		{
			// The texture is not owned
			TextureValue = nullptr;
			ExportedTexture = nullptr;
			break;
		}
	default:
		break;
	}

	Value = nullptr;
	ValueStorage = EValueStorage::None;
	ValueNum = 0;
	ValueSamplesPerChannel = 0;
	ChannelNames.Reset();
}

char* FTouchEngineDynamicVariableStruct::DuplicateAsUTF8(const FString& InString)
{
	// TouchEngine expects UTF-8 for every string (see TEInstance.h), so non-ASCII characters are kept
	const FTCHARToUTF8 Converted(*InString);
	const int32 Length = Converted.Length();
	char* Buffer = new char[Length + 1];
	if (Length > 0)
	{
		FMemory::Memcpy(Buffer, reinterpret_cast<const char*>(Converted.Get()), Length);
	}
	Buffer[Length] = '\0';
	return Buffer;
}

char* FTouchEngineDynamicVariableStruct::DuplicateCString(const char* InString)
{
	const int32 Length = InString ? FCStringAnsi::Strlen(InString) : 0;
	char* Buffer = new char[Length + 1];
	if (Length > 0)
	{
		FMemory::Memcpy(Buffer, InString, Length);
	}
	Buffer[Length] = '\0';
	return Buffer;
}

void FTouchEngineDynamicVariableStruct::AllocateStringCells(const TArray<FString>& Cells)
{
	char** Buffers = AllocateValues<char*>(EValueStorage::StringArray, Cells.Num());
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		Buffers[i] = DuplicateAsUTF8(Cells[i]);
	}
}

void FTouchEngineDynamicVariableStruct::CopyValueFrom(const FTouchEngineDynamicVariableStruct& Other)
{
	Clear();
	if (!Other.Value || Other.ValueNum <= 0)
	{
		return;
	}

	switch (Other.ValueStorage)
	{
	case EValueStorage::Bool:
		FMemory::Memcpy(AllocateValues<bool>(EValueStorage::Bool, Other.ValueNum), Other.Value, sizeof(bool) * Other.ValueNum);
		break;
	case EValueStorage::Int:
		FMemory::Memcpy(AllocateValues<int32>(EValueStorage::Int, Other.ValueNum), Other.Value, sizeof(int32) * Other.ValueNum);
		break;
	case EValueStorage::Double:
		FMemory::Memcpy(AllocateValues<double>(EValueStorage::Double, Other.ValueNum), Other.Value, sizeof(double) * Other.ValueNum);
		break;
	case EValueStorage::Float:
		FMemory::Memcpy(AllocateValues<float>(EValueStorage::Float, Other.ValueNum), Other.Value, sizeof(float) * Other.ValueNum);
		break;
	case EValueStorage::String:
		{
			Value = DuplicateCString(static_cast<const char*>(Other.Value));
			ValueStorage = EValueStorage::String;
			ValueNum = 1;
			break;
		}
	case EValueStorage::StringArray:
		{
			char** Cells = AllocateValues<char*>(EValueStorage::StringArray, Other.ValueNum);
			const char* const* OtherCells = static_cast<const char* const*>(Other.Value);
			for (int32 i = 0; i < Other.ValueNum; ++i)
			{
				Cells[i] = DuplicateCString(OtherCells[i]);
			}
			break;
		}
	case EValueStorage::FloatChannels:
		{
			float** Channels = AllocateValues<float*>(EValueStorage::FloatChannels, Other.ValueNum);
			const float* const* OtherChannels = static_cast<const float* const*>(Other.Value);
			for (int32 i = 0; i < Other.ValueNum; ++i)
			{
				Channels[i] = new float[FMath::Max(Other.ValueSamplesPerChannel, 1)]();
				FMemory::Memcpy(Channels[i], OtherChannels[i], sizeof(float) * Other.ValueSamplesPerChannel);
			}
			ValueSamplesPerChannel = Other.ValueSamplesPerChannel;
			break;
		}
	case EValueStorage::Texture:
		{
			Value = Other.Value;
			ValueStorage = EValueStorage::Texture;
			ValueNum = 1;
			TextureValue = Other.TextureValue;
			break;
		}
	default:
		break;
	}
}

#if WITH_EDITORONLY_DATA
void FTouchEngineDynamicVariableStruct::CopyEditorProperties(const FTouchEngineDynamicVariableStruct& Other)
{
	FloatBufferProperty = Other.FloatBufferProperty;
	CHOPProperty = Other.CHOPProperty;
	StringArrayProperty = Other.StringArrayProperty;
	TextureProperty = Other.TextureProperty;

	Vector2DProperty = Other.Vector2DProperty;
	VectorProperty = Other.VectorProperty;
	Vector4Property = Other.Vector4Property;
	ColorProperty = Other.ColorProperty;

	IntPointProperty = Other.IntPointProperty;
	IntVectorProperty = Other.IntVectorProperty;
	IntVector4Property = Other.IntVector4Property;
}
#endif

void FTouchEngineDynamicVariableStruct::GetDATShape(int32& OutNumRows, int32& OutNumColumns) const
{
	const int32 NumCells = ValueStorage == EValueStorage::StringArray ? ValueNum : 0;
	if (NumCells == 0)
	{
		OutNumRows = 0;
		OutNumColumns = 0;
	}
	else if (Count > 0 && NumCells % Count == 0)
	{
		OutNumRows = Count;
		OutNumColumns = NumCells / Count;
	}
	else
	{
		// A number of cells that does not match the number of rows is read as a single column
		OutNumRows = NumCells;
		OutNumColumns = 1;
	}
}


FString FTouchEngineDynamicVariableStruct::GetCleanVariableName() const
{
	FString CleanName = VarName;
	CleanName.RemoveFromStart("p/");
	CleanName.RemoveFromStart("i/");
	CleanName.RemoveFromStart("o/");
	return CleanName;
}

bool FTouchEngineDynamicVariableStruct::GetValueAsBool() const
{
	return ValueStorage == EValueStorage::Bool ? static_cast<const bool*>(Value)[0] : false;
}

int FTouchEngineDynamicVariableStruct::GetValueAsInt() const
{
	return ValueStorage == EValueStorage::Int ? static_cast<const int32*>(Value)[0] : 0;
}

int FTouchEngineDynamicVariableStruct::GetValueAsIntIndexed(const int Index) const
{
	const TArray<int> Values = GetValueAsIntTArray();
	return Values.IsValidIndex(Index) ? Values[Index] : 0;
}

int* FTouchEngineDynamicVariableStruct::GetValueAsIntArray() const
{
	return ValueStorage == EValueStorage::Int ? static_cast<int*>(Value) : nullptr;
}

TArray<int> FTouchEngineDynamicVariableStruct::GetValueAsIntTArray() const
{
	if (VarType != EVarType::Int || !bIsArray || ValueStorage != EValueStorage::Int)
	{
		return TArray<int>();
	}

	// ValueNum, not Count: it is the number of values actually stored
	return TArray<int>(static_cast<const int*>(Value), ValueNum);
}

double FTouchEngineDynamicVariableStruct::GetValueAsDouble() const
{
	return ValueStorage == EValueStorage::Double ? static_cast<const double*>(Value)[0] : 0.0;
}

double FTouchEngineDynamicVariableStruct::GetValueAsDoubleIndexed(const int Index) const
{
	const TArray<double> Values = GetValueAsDoubleTArray();
	return Values.IsValidIndex(Index) ? Values[Index] : 0.0;
}

double* FTouchEngineDynamicVariableStruct::GetValueAsDoubleArray() const
{
	return ValueStorage == EValueStorage::Double ? static_cast<double*>(Value) : nullptr;
}

TArray<double> FTouchEngineDynamicVariableStruct::GetValueAsDoubleTArray() const
{
	if (VarType != EVarType::Double || !bIsArray || ValueStorage != EValueStorage::Double)
	{
		return TArray<double>();
	}

	return TArray<double>(static_cast<const double*>(Value), ValueNum);
}

float FTouchEngineDynamicVariableStruct::GetValueAsFloat() const
{
	return ValueStorage == EValueStorage::Float ? static_cast<const float*>(Value)[0] : 0.f;
}

double FTouchEngineDynamicVariableStruct::GetValueAsFloatIndexed(int Index) const
{
	const TArray<float> Values = GetValueAsFloatTArray();
	return Values.IsValidIndex(Index) ? Values[Index] : 0.0;
}

float* FTouchEngineDynamicVariableStruct::GetValueAsFloatArray() const
{
	return ValueStorage == EValueStorage::Float ? static_cast<float*>(Value) : nullptr;
}

TArray<float> FTouchEngineDynamicVariableStruct::GetValueAsFloatTArray() const
{
	if (VarType != EVarType::Float || !bIsArray || ValueStorage != EValueStorage::Float)
	{
		return TArray<float>();
	}

	return TArray<float>(static_cast<const float*>(Value), ValueNum);
}

FLinearColor FTouchEngineDynamicVariableStruct::GetValueAsLinearColor() const
{
	TArray<double> Values;
	if (VarType == EVarType::Float && bIsArray)
	{
		for (const float Component : GetValueAsFloatTArray())
		{
			Values.Add(Component);
		}
	}
	else if (VarType == EVarType::Double && bIsArray)
	{
		Values = GetValueAsDoubleTArray();
	}

	if (Values.Num() == 3)
	{
		return FLinearColor(Values[0], Values[1], Values[2]);
	}
	if (Values.Num() == 4)
	{
		return FLinearColor(Values[0], Values[1], Values[2], Values[3]);
	}
	return FLinearColor();
}

FString FTouchEngineDynamicVariableStruct::GetValueAsString() const
{
	if (VarType == EVarType::Int && VarIntent == EVarIntent::DropDown)
	{
		const int Index = GetValueAsInt();
		return DropDownData.IsValidIndex(Index) ? DropDownData[Index].Value : FString();
	}
	if (VarType == EVarType::String && ValueStorage == EValueStorage::String)
	{
		return FString(UTF8_TO_TCHAR(static_cast<const char*>(Value)));
	}
	return FString();
}

TArray<FString> FTouchEngineDynamicVariableStruct::GetValueAsStringArray() const
{
	TArray<FString> Strings;
	if (ValueStorage != EValueStorage::StringArray)
	{
		return Strings;
	}

	// All the cells, in row order
	const char* const* Cells = static_cast<const char* const*>(Value);
	Strings.Reserve(ValueNum);
	for (int32 i = 0; i < ValueNum; ++i)
	{
		Strings.Add(FString(UTF8_TO_TCHAR(Cells[i])));
	}
	return Strings;
}

UTexture* FTouchEngineDynamicVariableStruct::GetValueAsTexture() const
{
	// Read through TextureValue rather than the raw pointer: the garbage collector clears it if the texture is force-deleted
	return ValueStorage == EValueStorage::Texture ? TextureValue.Get() : nullptr;
}

const TSharedPtr<UE::TouchEngine::FExportedTouchTexture>& FTouchEngineDynamicVariableStruct::GetExportedTexture() const
{
	static TSharedPtr<UE::TouchEngine::FExportedTouchTexture> EmptyTexture = nullptr;
	return ExportedTexture ? ExportedTexture->Texture : EmptyTexture;
}

UDEPRECATED_TouchEngineCHOPMinimal* FTouchEngineDynamicVariableStruct::GetValueAsCHOP_DEPRECATED() const
{
	if (ValueStorage != EValueStorage::FloatChannels)
	{
		return nullptr;
	}

	UDEPRECATED_TouchEngineCHOPMinimal* RetVal = NewObject<UDEPRECATED_TouchEngineCHOPMinimal>();
	const FTouchEngineCHOP Chop = GetValueAsCHOP();
	RetVal->FillFromCHOP(Chop);

	return RetVal;
}

FTouchEngineCHOP FTouchEngineDynamicVariableStruct::GetValueAsCHOP() const
{
	if (ValueStorage != EValueStorage::FloatChannels)
	{
		return FTouchEngineCHOP();
	}

	return FTouchEngineCHOP::FromChannels(static_cast<float**>(Value), ValueNum, ValueSamplesPerChannel, ChannelNames);
}

FTouchEngineCHOP FTouchEngineDynamicVariableStruct::GetValueAsCHOP(const UTouchEngineInfo* EngineInfo) const
{
	FTouchEngineCHOP Chop = GetValueAsCHOP();

	if (IsValid(EngineInfo))
	{
		Chop.SetChannelNames(EngineInfo->Engine->GetCHOPChannelNames(VarIdentifier));
	}

	return Chop;
}

UTouchEngineDAT* FTouchEngineDynamicVariableStruct::GetValueAsDAT() const
{
	if (ValueStorage != EValueStorage::StringArray)
	{
		return nullptr;
	}

	int32 NumRows, NumColumns;
	GetDATShape(NumRows, NumColumns);

	UTouchEngineDAT* RetVal = NewObject<UTouchEngineDAT>();
	RetVal->CreateChannels(GetValueAsStringArray(), NumRows, NumColumns);

	return RetVal;
}


void FTouchEngineDynamicVariableStruct::SetValue(const bool InValue)
{
	if (VarType == EVarType::Bool)
	{
		AllocateValues<bool>(EValueStorage::Bool, 1)[0] = InValue;

		if (InValue && VarIntent == EVarIntent::Pulse)
		{
			bNeedBoolReset = true;
		}
	}
}

void FTouchEngineDynamicVariableStruct::SetValue(const int32 InValue)
{
	if (VarType != EVarType::Int)
	{
		return;
	}
	if (bIsArray)
	{
		// Storing one value would leave the other Count - 1 values unset, and they would be read past the end of the allocation
		UE_LOG(LogTouchEngineComponent, Warning, TEXT("The variable `%s` holds %d integers and cannot be set from a single integer. Set it from an array instead."), *VarLabel, Count);
		return;
	}

	AllocateValues<int32>(EValueStorage::Int, 1)[0] = InValue;
}

void FTouchEngineDynamicVariableStruct::SetValue(const TArray<int>& InValue)
{
	if (VarType == EVarType::Int && bIsArray)
	{
		if (int32* Values = AllocateValues<int32>(EValueStorage::Int, InValue.Num()))
		{
			FMemory::Memcpy(Values, InValue.GetData(), sizeof(int32) * InValue.Num());
		}

		Count = InValue.Num();
		Size = sizeof(int) * Count;


#if WITH_EDITORONLY_DATA

		switch (InValue.Num())
		{
		case 2:
			{
				IntPointProperty.X = InValue[0];
				IntPointProperty.Y = InValue[1];
				break;
			}
		case 3:
			{
				IntVectorProperty.X = InValue[0];
				IntVectorProperty.Y = InValue[1];
				IntVectorProperty.Z = InValue[2];
				break;
			}
		case 4:
			{
				IntVector4Property.X = InValue[0];
				IntVector4Property.Y = InValue[1];
				IntVector4Property.Z = InValue[2];
				IntVector4Property.W = InValue[3];
				break;
			}
		default:
			break;
		}

#endif
	}
}

void FTouchEngineDynamicVariableStruct::SetValue(const double InValue)
{
	if (VarType != EVarType::Double)
	{
		return;
	}
	if (bIsArray)
	{
		// Storing one value would leave the other Count - 1 values unset, and they would be read past the end of the allocation
		UE_LOG(LogTouchEngineComponent, Warning, TEXT("The variable `%s` holds %d values and cannot be set from a single value. Set it from an array or a vector instead."), *VarLabel, Count);
		return;
	}

	AllocateValues<double>(EValueStorage::Double, 1)[0] = InValue;
}

void FTouchEngineDynamicVariableStruct::SetValue(const TArray<double>& InValue)
{
	if (VarType != EVarType::Double || !bIsArray)
	{
		return;
	}

	if (double* Values = AllocateValues<double>(EValueStorage::Double, InValue.Num()))
	{
		FMemory::Memcpy(Values, InValue.GetData(), sizeof(double) * InValue.Num());
	}

	Count = InValue.Num();
	Size = sizeof(double) * Count;

#if WITH_EDITORONLY_DATA

	switch (InValue.Num())
	{
	case 2:
		{
			Vector2DProperty.X = InValue[0];
			Vector2DProperty.Y = InValue[1];
			break;
		}
	case 3:
		{
			VectorProperty.X = InValue[0];
			VectorProperty.Y = InValue[1];
			VectorProperty.Z = InValue[2];

			if (VarIntent == EVarIntent::Color)
			{
				ColorProperty = FLinearColor(InValue[0], InValue[1], InValue[2]).ToFColor(false);
			}
			break;
		}
	case 4:
		{
			Vector4Property.X = InValue[0];
			Vector4Property.Y = InValue[1];
			Vector4Property.Z = InValue[2];
			Vector4Property.W = InValue[3];

			if (VarIntent == EVarIntent::Color)
			{
				ColorProperty = FLinearColor(InValue[0], InValue[1], InValue[2], InValue[3]).ToFColor(false);
			}
			break;
		}
	default:
		break;
	}

#endif
}

void FTouchEngineDynamicVariableStruct::SetValue(const float InValue)
{
	if (VarType != EVarType::Float)
	{
		return;
	}
	if (bIsArray)
	{
		UE_LOG(LogTouchEngineComponent, Warning, TEXT("The variable `%s` holds %d values and cannot be set from a single value. Set it from an array instead."), *VarLabel, Count);
		return;
	}

	AllocateValues<float>(EValueStorage::Float, 1)[0] = InValue;
}

void FTouchEngineDynamicVariableStruct::SetValue(const TArray<float>& InValue)
{
	if (VarType == EVarType::Float && bIsArray)
	{
		if (float* Values = AllocateValues<float>(EValueStorage::Float, InValue.Num()))
		{
			FMemory::Memcpy(Values, InValue.GetData(), sizeof(float) * InValue.Num());
		}

#if WITH_EDITORONLY_DATA
		FloatBufferProperty = InValue;
#endif

		Count = InValue.Num();
		Size = Count * sizeof(float);
	}
	else if (VarType == EVarType::CHOP)
	{
		// Each value becomes a channel with a single sample
		SetValueAsCHOP(InValue, InValue.Num(), 1);
	}
	else if (VarType == EVarType::Double && bIsArray)
	{
#if WITH_EDITORONLY_DATA

		switch (VarIntent)
		{
		case EVarIntent::Color:
			{
				if (InValue.Num() == 4)
				{
					ColorProperty = FLinearColor(InValue[0], InValue[1], InValue[2], InValue[3]).ToFColor(false);
				}
				else if (InValue.Num() == 3)
				{
					ColorProperty = FLinearColor(InValue[0], InValue[1], InValue[2], 1.f).ToFColor(false);
				}
				break;
			}
		case EVarIntent::UVW:
			{
				if (InValue.Num() == 3)
				{
					VectorProperty = FVector(InValue[0], InValue[1], InValue[2]);
				}
				else if (InValue.Num() == 2)
				{
					VectorProperty = FVector(InValue[0], InValue[1], 1.f);
				}
				break;
			}
		case EVarIntent::Position:
			{
				if (InValue.Num() == 4)
				{
					Vector4Property = FVector4(InValue[0], InValue[1], InValue[2], InValue[3]);
				}
				else if (InValue.Num() == 3)
				{
					Vector4Property = FVector4(InValue[0], InValue[1], InValue[2], 1.f);
				}
				break;
			}
		default:
			break;
		}

		switch (InValue.Num())
		{
		case 2:
			{
				Vector2DProperty.X = InValue[0];
				Vector2DProperty.Y = InValue[1];
				break;
			}
		case 3:
			{
				VectorProperty.X = InValue[0];
				VectorProperty.Y = InValue[1];
				VectorProperty.Z = InValue[2];
				break;
			}
		case 4:
			{
				Vector4Property.X = InValue[0];
				Vector4Property.Y = InValue[1];
				Vector4Property.Z = InValue[2];
				Vector4Property.W = InValue[3];
				break;
			}
		default:
			break;
		}

#endif

		if (double* Values = AllocateValues<double>(EValueStorage::Double, InValue.Num()))
		{
			for (int32 i = 0; i < InValue.Num(); i++)
			{
				Values[i] = static_cast<double>(InValue[i]);
			}
		}

		Count = InValue.Num();
		Size = Count * sizeof(double);
	}
}

void FTouchEngineDynamicVariableStruct::SetValue(const FTouchEngineCHOP& InValue)
{
	if (VarType != EVarType::CHOP)
	{
		return;
	}

	Clear();
#if WITH_EDITORONLY_DATA
	if (&CHOPProperty != & InValue)
	{
		CHOPProperty = FTouchEngineCHOP();
		FloatBufferProperty.Empty(); //todo: should this be in clear?
	}
#endif

	TArray<float> Data;
	{
		if (!InValue.GetCombinedValues(Data))
		{
			UE_LOG(LogTouchEngineComponent, Error, TEXT("The CHOP Data sent to the Input `%s` is invalid:\n%s"), *VarLabel, *InValue.ToString());
			Count = 0;
			Size = 0;
			return;
		}
	}

	const int32 NumChannels = InValue.Channels.Num();
	const int32 ChannelLength = InValue.GetNumSamples();
	float** Channels = AllocateValues<float*>(EValueStorage::FloatChannels, NumChannels);
	for (int32 i = 0; i < NumChannels; i++)
	{
		Channels[i] = new float[FMath::Max(ChannelLength, 1)]();
		FMemory::Memcpy(Channels[i], InValue.Channels[i].Values.GetData(), sizeof(float) * ChannelLength);
	}
	ValueSamplesPerChannel = ChannelLength;

	Count = NumChannels;
	Size = Count * ChannelLength * sizeof(float);
	bIsArray = true;

	{
		TSet<FString> UniqueNames;
		int32 NbNonEmptyChannelNames = 0;
		{
			UniqueNames.Reserve(InValue.Channels.Num());
			ChannelNames.Reset(InValue.Channels.Num());
			for (const FTouchEngineCHOPChannel& Channel : InValue.Channels)
			{
				ChannelNames.Emplace(Channel.Name);
				if (!Channel.Name.IsEmpty())
				{
					++NbNonEmptyChannelNames;
					UniqueNames.Add(Channel.Name);
				}
			}
		}

		if (!UniqueNames.IsEmpty() && UniqueNames.Num() != NbNonEmptyChannelNames)
		{
			UE_LOG(LogTouchEngineComponent, Warning, TEXT("Some Channels of the CHOP Data sent to the Input `%s` have the same name:\n%s"), *VarLabel, *InValue.ToString());
		}
	}

#if WITH_EDITORONLY_DATA
	if (&CHOPProperty != & InValue)
	{
		CHOPProperty = InValue;
		FloatBufferProperty.Append(Data);
	}
#endif
}

void FTouchEngineDynamicVariableStruct::SetValueAsCHOP(const TArray<float>& InValue, const int NumChannels, const int NumSamples)
{
	if (VarType != EVarType::CHOP)
	{
		return;
	}

	Clear();
#if WITH_EDITORONLY_DATA
	if (&FloatBufferProperty != &InValue)
	{
		FloatBufferProperty.Empty(); //todo: should this be in clear?
	}
	CHOPProperty = FTouchEngineCHOP();
#endif

	if (NumChannels <= 0 || NumSamples <= 0 || InValue.Num() != NumChannels * NumSamples)
	{
		Count = 0;
		Size = 0;
		return;
	}

	float** Channels = AllocateValues<float*>(EValueStorage::FloatChannels, NumChannels);
	for (int32 i = 0; i < NumChannels; i++)
	{
		Channels[i] = new float[NumSamples];
		FMemory::Memcpy(Channels[i], InValue.GetData() + i * NumSamples, sizeof(float) * NumSamples);
	}
	ValueSamplesPerChannel = NumSamples;

	Count = NumChannels;
	Size = NumSamples * NumChannels * sizeof(float);
	bIsArray = true;

#if WITH_EDITORONLY_DATA
	if (&FloatBufferProperty != &InValue)
	{
		FloatBufferProperty.Append(InValue);
	}
	CHOPProperty = GetValueAsCHOP();
#endif
}

void FTouchEngineDynamicVariableStruct::SetValueAsCHOP(const TArray<float>& InValue, const TArray<FString>& InChannelNames)
{
	if (VarType != EVarType::CHOP)
	{
		return;
	}

	const int32 NumChannels = InChannelNames.Num();
	if (NumChannels == 0 || InValue.Num() % NumChannels != 0)
	{
		Clear();
		Count = 0;
		Size = 0;
		return;
	}
	SetValueAsCHOP(InValue, NumChannels, InValue.Num() / NumChannels);
	ChannelNames = InChannelNames;
}

void FTouchEngineDynamicVariableStruct::SetValue(const UTouchEngineDAT* InValue)
{
	if (!InValue || InValue->NumColumns < 1 || InValue->NumRows < 1)
	{
		SetValueAsDAT(TArray<FString>(), 0, 0);
		return;
	}

	SetValueAsDAT(InValue->ValuesAppended, InValue->NumRows, InValue->NumColumns);
}

void FTouchEngineDynamicVariableStruct::SetValueAsDAT(const TArray<FString>& InValue, const int NumRows, const int NumColumns)
{
	// A String array is a DAT: Count is the number of rows, Size the number of cells, and the cells are stored in row order
	if (VarType != EVarType::String || !bIsArray)
	{
		return;
	}

	if (NumRows <= 0 || NumColumns <= 0 || InValue.Num() != NumRows * NumColumns)
	{
		if (!InValue.IsEmpty())
		{
			UE_LOG(LogTouchEngineComponent, Warning, TEXT("The DAT value for `%s` has %d cells, which does not match %d rows and %d columns. The value is cleared."),
				*VarLabel, InValue.Num(), NumRows, NumColumns);
		}
		Clear();
		Count = 0;
		Size = 0;
#if WITH_EDITORONLY_DATA
		StringArrayProperty.Reset();
#endif
		return;
	}

	AllocateStringCells(InValue);
	Count = NumRows;
	Size = InValue.Num();

#if WITH_EDITORONLY_DATA
	StringArrayProperty = InValue;
#endif
}

void FTouchEngineDynamicVariableStruct::SetValue(const FString& InValue)
{
	if (VarType == EVarType::String)
	{
		// Even if it is a dropdown, we do not force the value to be one of the dropdown value as per the description of TEInstanceLinkGetChoiceValues:
		//  "This list should not be considered exhaustive and users should be allowed to enter their own values as well as those in this list."
		if (bIsArray)
		{
			UE_LOG(LogTouchEngineComponent, Warning, TEXT("The variable `%s` is a DAT and cannot be set from a single string. Set it from a string array instead."), *VarLabel);
			return;
		}

		Clear();
		Value = DuplicateAsUTF8(InValue);
		ValueStorage = EValueStorage::String;
		ValueNum = 1;
	}
	else if (VarType == EVarType::Int && VarIntent == EVarIntent::DropDown)
	{
		const FDropDownEntry* EntryPtr = DropDownData.FindByPredicate([&InValue](const FDropDownEntry& Entry)
		{
			return Entry.Value == InValue;
		});

		if (EntryPtr)
		{
			SetValue(EntryPtr->Index);
		}
	}
}

void FTouchEngineDynamicVariableStruct::SetValue(const TArray<FString>& InValue)
{
	// A plain array of strings is stored as a DAT with a single column
	SetValueAsDAT(InValue, InValue.Num(), 1);
}

void FTouchEngineDynamicVariableStruct::SetValue(UTexture* InValue)
{
	if (VarType == EVarType::Texture)
	{
		Clear();

#if WITH_EDITORONLY_DATA
		TextureProperty = InValue;
#endif

		if (!InValue)
		{
			return;
		}

		Value = InValue;
		ValueStorage = EValueStorage::Texture;
		ValueNum = 1;
		TextureValue = InValue;
		Size = sizeof(UTexture);
		if (IsValid(InValue))
		{
			if (TSharedPtr<UE::TouchEngine::FTouchResourceProvider> ResourceProvider = WeakTouchResourceProvider.Pin())
			{
				UE_LOG(LogTouchEngine, Verbose, TEXT("[FTouchEngineDynamicVariableStruct::SetValue(UTexture* InValue)] GetOrCreateTexture for texture '%s' for var '%s'"), *InValue->GetName(), *VarName)
				// Try having ExportedTexture as a shared ptr to a struct which when deleted sets a value to FExportedTouchTexture that it is not in use anymore
				TSharedPtr<UE::TouchEngine::FExportedTouchTexture> Texture = ResourceProvider->GetTextureExporter().GetOrCreateTexture(InValue);
				if (Texture)
				{
					Texture->SetInUseByDynVars();
					ExportedTexture = MakeShareable<FExportedTouchTextureContainer>(new FExportedTouchTextureContainer(MoveTemp(Texture)),
					[](FExportedTouchTextureContainer* Container)
					{
						Container->Texture->ReleasedByDynVars();
						delete Container;
					});
				}
			}
		}
	}
}

void FTouchEngineDynamicVariableStruct::SetValue(const FTouchEngineDynamicVariableStruct* Other)
{
	if (!Other || Other == this || Other->VarType != VarType || Other->bIsArray != bIsArray)
	{
		return;
	}

	if (VarType == EVarType::Texture)
	{
		// Through SetValue, so the texture is exported with the resource provider of this variable
		SetValue(Other->GetValueAsTexture());
	}
	else
	{
		CopyValueFrom(*Other);
		if (bIsArray)
		{
			// For arrays, Count follows the value: the number of values, the rows of a DAT or the channels of a CHOP
			Count = Other->Count;
			Size = Other->Size;
		}
		bSendEmptyValue = Other->bSendEmptyValue;
		if (VarType == EVarType::CHOP)
		{
			ChannelNames = Other->ChannelNames;
		}
		if (VarType == EVarType::Bool && VarIntent == EVarIntent::Pulse && GetValueAsBool())
		{
			bNeedBoolReset = true; // As SetValue(bool) does
		}
	}

#if WITH_EDITORONLY_DATA
	CopyEditorProperties(*Other);
#endif
	DropDownData = Other->DropDownData;
}

void FTouchEngineDynamicVariableStruct::SetFrameLastUpdatedFromNextCookFrame(const UTouchEngineInfo* EngineInfo)
{
	if (IsValid(EngineInfo))
	{
		FrameLastUpdated = EngineInfo->Engine->GetNextFrameID();
	}
}

bool FTouchEngineDynamicVariableStruct::HasSameValue(const FTouchEngineDynamicVariableStruct* Other) const
{
	if (!Other || Other->VarType != VarType || Other->bIsArray != bIsArray)
	{
		return false;
	}

	switch (Other->VarType)
	{
	case EVarType::Bool:
		return GetValueAsBool() == Other->GetValueAsBool();
	case EVarType::Int:
		{
			if (!Other->bIsArray)
			{
				return GetValueAsInt() == Other->GetValueAsInt();
			}
			else
			{
				return GetValueAsIntTArray() == Other->GetValueAsIntTArray();
			}
		}
	case EVarType::Double:
		{
			if (!Other->bIsArray)
			{
				return GetValueAsDouble() == Other->GetValueAsDouble();
			}
			else
			{
				return GetValueAsDoubleTArray() == Other->GetValueAsDoubleTArray();
			}
		}
	case EVarType::Float:
		return bIsArray ? GetValueAsFloatTArray() == Other->GetValueAsFloatTArray() : GetValueAsFloat() == Other->GetValueAsFloat();
	case EVarType::CHOP:
		return GetValueAsCHOP() == Other->GetValueAsCHOP();
	case EVarType::String:
		{
			if (!Other->bIsArray)
			{
				return GetValueAsString() == Other->GetValueAsString();
			}
			else
			{
				// Compare the cells and the shape, not two newly created UTouchEngineDAT objects
				return Count == Other->Count && GetValueAsStringArray() == Other->GetValueAsStringArray();
			}
		}
	case EVarType::Texture:
		return GetValueAsTexture() == Other->GetValueAsTexture();
	case EVarType::Group:
	case EVarType::Sequence:
	case EVarType::NotSet:
		return true; // No value: the parser adds groups and sequences to the inputs, and they must not make two containers differ
	default:
		return false;
	}
}

bool FTouchEngineDynamicVariableStruct::CanResetToDefault() const
{
	if (DefaultValue.IsEmpty())
	{
		return false;
	}
	
	switch (VarType)
	{
	case EVarType::Bool:
		{
			return ensure(DefaultValue.GetType() == EVariantTypes::Bool) && GetValueAsBool() != DefaultValue.GetValue<bool>();
		}
	case EVarType::Int:
		{
			if (!bIsArray)
			{
				return ensure(DefaultValue.GetType() == EVariantTypes::Int32) && GetValueAsInt() != DefaultValue.GetValue<int32>();
			}
			else
			{
				return ensure(DefaultValue.GetType() == TVariantTraits<TArray<int>>::GetType()) && GetValueAsIntTArray() != GetDefaultValueArrayMatchingCount<int>();
			}
		}
	case EVarType::Double:
		{
			if (!bIsArray)
			{
				return ensure(DefaultValue.GetType() == EVariantTypes::Double) && GetValueAsDouble() != DefaultValue.GetValue<double>();
			}
			else
			{
				return ensure(DefaultValue.GetType() == TVariantTraits<TArray<double>>::GetType()) && GetValueAsDoubleTArray() != GetDefaultValueArrayMatchingCount<double>();
			}
		}
	case EVarType::Float:
		{
			if (!bIsArray)
			{
				return ensure(DefaultValue.GetType() == EVariantTypes::Float) && GetValueAsFloat() != DefaultValue.GetValue<float>();
			}
			else
			{
				return ensure(DefaultValue.GetType() == TVariantTraits<TArray<float>>::GetType()) && GetValueAsFloatTArray() != GetDefaultValueArrayMatchingCount<float>();
			}
		}
	case EVarType::CHOP:
		{
			break;
		}
	case EVarType::String:
		{
			if (!bIsArray)
			{
				return ensure(DefaultValue.GetType() == EVariantTypes::String) && GetValueAsString() != DefaultValue.GetValue<FString>();
			}
			break;
		}
	case EVarType::Texture:
		{
			break;
		}
	default:
		break;
	}

	UE_LOG(LogTouchEngineComponent, Error, TEXT("CanResetToDefault is not defined for the type `%s` (called for variable `%s`)"),
		*UEnum::GetValueAsName(VarType).ToString(), *VarLabel);
	return false;
}

bool FTouchEngineDynamicVariableStruct::CanResetToDefault(int Index) const
{
	if (DefaultValue.IsEmpty() || !ensure(bIsArray))
	{
		return false;
	}
	
	switch (VarType)
	{
	case EVarType::Int:
		{
			if (ensure(DefaultValue.GetType() == TVariantTraits<TArray<int>>::GetType()))
			{
				TArray<int> CurrentVal = GetValueAsIntTArray();
				TArray<int> DefaultVal = DefaultValue.GetValue<TArray<int>>();
				return CurrentVal.IsValidIndex(Index) && DefaultVal.IsValidIndex(Index) && CurrentVal[Index] != DefaultVal[Index];
			}
			break;
		}
	case EVarType::Double:
		{
			if (ensure(DefaultValue.GetType() == TVariantTraits<TArray<double>>::GetType()))
			{
				TArray<double> CurrentVal = GetValueAsDoubleTArray();
				TArray<double> DefaultVal = DefaultValue.GetValue<TArray<double>>();
				return CurrentVal.IsValidIndex(Index) && DefaultVal.IsValidIndex(Index) && CurrentVal[Index] != DefaultVal[Index];
			}
			break;
		}
	case EVarType::Float:
		{
			break;
		}
	case EVarType::String:
		{
			break;
		}
	default:
		break;
	}

	UE_LOG(LogTouchEngineComponent, Error, TEXT("CanResetToDefault(int Index) is not defined for the type `%s` (called for variable `%s`)"),
		*UEnum::GetValueAsName(VarType).ToString(), *VarLabel);
	return false;
}

void FTouchEngineDynamicVariableStruct::ResetToDefault()
{
	if (DefaultValue.IsEmpty())
	{
		return;
	}
	
	switch (VarType)
	{
	case EVarType::Bool:
		{
			if (ensure(DefaultValue.GetType() == EVariantTypes::Bool))
			{
				SetValue(DefaultValue.GetValue<bool>());
				return;
			}
			break;
		}
	case EVarType::Int:
		{
			if (!bIsArray && ensure(DefaultValue.GetType() == EVariantTypes::Int32))
			{
				SetValue(DefaultValue.GetValue<int32>());
				return;
			}
			else if (bIsArray && ensure(DefaultValue.GetType() == TVariantTraits<TArray<int32>>::GetType()))
			{
				SetValue(GetDefaultValueArrayMatchingCount<int32>());
				return;
			}
			break;
		}
	case EVarType::Double:
		{
			if (!bIsArray && ensure(DefaultValue.GetType() == EVariantTypes::Double))
			{
				SetValue(DefaultValue.GetValue<double>());
				return;
			}
			else if (bIsArray && ensure(DefaultValue.GetType() == TVariantTraits<TArray<double>>::GetType()))
			{
				SetValue(GetDefaultValueArrayMatchingCount<double>());
				return;
			}
			break;
		}
	case EVarType::Float:
		{
			if (!bIsArray && ensure(DefaultValue.GetType() == EVariantTypes::Float))
			{
				SetValue(DefaultValue.GetValue<float>());
				return;
			}
			else if (bIsArray && ensure(DefaultValue.GetType() == TVariantTraits<TArray<float>>::GetType()))
			{
				SetValue(GetDefaultValueArrayMatchingCount<float>());
				return;
			}
			break;
		}
	case EVarType::CHOP:
		{
			break;
		}
	case EVarType::String:
		{
			if (!bIsArray && ensure(DefaultValue.GetType() == EVariantTypes::String))
			{
				SetValue(DefaultValue.GetValue<FString>());
				return;
			}
			break;
		}
	case EVarType::Texture:
		{
			break;
		}
	default:
		break;
	}

	UE_LOG(LogTouchEngineComponent, Error, TEXT("ResetToDefault is not defined for the type `%s` (called for variable `%s`)"),
		*UEnum::GetValueAsName(VarType).ToString(), *VarLabel);
}

void FTouchEngineDynamicVariableStruct::ResetToDefault(int Index)
{
	if (DefaultValue.IsEmpty() || !ensure(bIsArray))
	{
		return;
	}
	
	switch (VarType)
	{
	case EVarType::Int:
		{
			if (ensure(DefaultValue.GetType() == TVariantTraits<TArray<int>>::GetType()))
			{
				TArray<int> CurrentVal = GetValueAsIntTArray();
				TArray<int> DefaultVal = DefaultValue.GetValue<TArray<int>>();
				if (CurrentVal.IsValidIndex(Index) && DefaultVal.IsValidIndex(Index))
				{
					CurrentVal[Index] = DefaultVal[Index];
					SetValue(CurrentVal);
				}
				return;
			}
			break;
		}
	case EVarType::Double:
		{
			if (ensure(DefaultValue.GetType() == TVariantTraits<TArray<double>>::GetType()))
			{
				TArray<double> CurrentVal = GetValueAsDoubleTArray();
				TArray<double> DefaultVal = DefaultValue.GetValue<TArray<double>>();
				if (CurrentVal.IsValidIndex(Index) && DefaultVal.IsValidIndex(Index))
				{
					CurrentVal[Index] = DefaultVal[Index];
					SetValue(CurrentVal);
				}
				return;
			}
			break;
		}
	case EVarType::Float:
		{
			break;
		}
	case EVarType::String:
		{
			if (!bIsArray && ensure(DefaultValue.GetType() == EVariantTypes::String))
			{
				SetValue(DefaultValue.GetValue<FString>());
				return;
			}
			break;
		}
	default:
		break;
	}

	UE_LOG(LogTouchEngineComponent, Error, TEXT("ResetToDefault(int Index) is not defined for the type `%s` (called for variable `%s`)"),
		*UEnum::GetValueAsName(VarType).ToString(), *VarLabel);
}


#if WITH_EDITORONLY_DATA

void FTouchEngineDynamicVariableStruct::HandleChecked(const ECheckBoxState InState, const UTouchEngineInfo* EngineInfo)
{
	switch (InState)
	{
	case ECheckBoxState::Unchecked:
		{
			SetValue(false);
			SetFrameLastUpdatedFromNextCookFrame(EngineInfo);
			break;
		}
	case ECheckBoxState::Checked:
		{
			SetValue(true);
			SetFrameLastUpdatedFromNextCookFrame(EngineInfo);
			break;
		}
	case ECheckBoxState::Undetermined:
	default:
		break;
	}
}

void FTouchEngineDynamicVariableStruct::HandleTextBoxTextCommitted(const FText& NewText, const UTouchEngineInfo* EngineInfo)
{
	SetValue(NewText.ToString());
	SetFrameLastUpdatedFromNextCookFrame(EngineInfo);
}

void FTouchEngineDynamicVariableStruct::HandleTextureChanged(const UTouchEngineInfo* EngineInfo)
{
	SetValue(TextureProperty);
	SetFrameLastUpdatedFromNextCookFrame(EngineInfo);
}

void FTouchEngineDynamicVariableStruct::HandleFloatBufferChanged(const UTouchEngineInfo* EngineInfo)
{
	// SetValue(FloatBufferProperty);
	SetValue(FloatBufferProperty);
	// SetValue(CHOPProperty);
	SetFrameLastUpdatedFromNextCookFrame(EngineInfo);
}

void FTouchEngineDynamicVariableStruct::HandleStringArrayChanged(const UTouchEngineInfo* EngineInfo)
{
	// The Details panel edits the cells as a flat list, in row order. Value still holds the table from before the edit, so it keeps its columns.
	int32 OldNumRows, OldNumColumns;
	GetDATShape(OldNumRows, OldNumColumns);
	const int32 NumColumns = FMath::Max(OldNumColumns, 1);

	TArray<FString> Cells = StringArrayProperty;
	if (const int32 NumCellsInLastRow = Cells.Num() % NumColumns)
	{
		// Adding or removing one cell leaves an incomplete last row. It is completed with empty cells, so that no text is lost, unless
		// cells were removed and only empty ones are left in it: this is how a row is removed.
		const int32 LastRowStart = Cells.Num() - NumCellsInLastRow;
		const bool bWereCellsRemoved = Cells.Num() < OldNumRows * OldNumColumns;
		const bool bIsLastRowEmpty = !MakeArrayView(Cells).RightChop(LastRowStart).ContainsByPredicate([](const FString& Cell) { return !Cell.IsEmpty(); });
		Cells.SetNum(bWereCellsRemoved && bIsLastRowEmpty ? LastRowStart : LastRowStart + NumColumns);
	}

	SetValueAsDAT(Cells, Cells.Num() / NumColumns, NumColumns);
	SetFrameLastUpdatedFromNextCookFrame(EngineInfo);
}

void FTouchEngineDynamicVariableStruct::HandleDropDownBoxValueChanged(const TSharedPtr<FString>& Arg, const UTouchEngineInfo* EngineInfo)
{
	if (VarIntent == EVarIntent::DropDown)
	{
		const FDropDownEntry* EntryPtr = DropDownData.FindByPredicate([&Arg](const FDropDownEntry& Entry)
		{
			return Entry.Value == *Arg;
		});

		if(EntryPtr)
		{
			if (VarType == EVarType::Int)
			{
				SetValue(EntryPtr->Index);
				SetFrameLastUpdatedFromNextCookFrame(EngineInfo);
			}
			else if (VarType == EVarType::String)
			{
				SetValue(EntryPtr->Value);
				SetFrameLastUpdatedFromNextCookFrame(EngineInfo);
			}
		}
	}
}
#endif


bool FTouchEngineDynamicVariableStruct::Serialize(FArchive& Ar)
{
	if (Ar.IsLoading())
	{
		// Free the current value while VarType and the other fields still describe it
		Clear();
	}

	// write / read all normal variables
	Ar << VarLabel;
	Ar << VarName;
	Ar << VarIdentifier;
	Ar << VarType;
	Ar << VarIntent;
	Ar << Count;
	Ar << Size;
	Ar << bIsArray;

	if (Ar.IsTransacting()) // we only care for the undo/redo buffer
	{
		//todo: this should be saved not just when transacting, so the values would have bounds before the tox file is loaded
		Ar << DefaultValue;
		Ar << ClampMin;
		Ar << ClampMax;
		Ar << UIMin;
		Ar << UIMax;
		
		int DropDownCount = DropDownData.Num();
		Ar << DropDownCount;
		for (int i = 0; i < DropDownCount; ++i)
		{
			if (DropDownData.Num() <= i)
			{
				DropDownData.Add({});
			}
			Ar << DropDownData[i].Index;
			Ar << DropDownData[i].Value;
			Ar << DropDownData[i].Label;
		}
		
		Ar << FrameLastUpdated;

		// The details panel filters by scope and groups by parent, so undo and redo must keep them.
		// The transaction buffer only lives in memory, so adding fields here does not change the saved format.
		Ar << VarScope;
		Ar << ParentIdentifier;
	}

	// write editor variables just in case they need to be used //todo: do we need to?
#if WITH_EDITORONLY_DATA

	Ar << FloatBufferProperty;
	Ar << StringArrayProperty;

	Ar << TextureProperty;

	Ar << Vector2DProperty;
	Ar << VectorProperty;
	Ar << Vector4Property;

	Ar << IntPointProperty;
	Ar << IntVectorProperty;

	Ar << IntVector4Property.X;
	Ar << IntVector4Property.Y;
	Ar << IntVector4Property.Z;
	Ar << IntVector4Property.W;

	Ar << ColorProperty;
	TMap<FString, int> FakeDropDownData = TMap<FString, int>(); //todo: remove from serialize
	Ar << FakeDropDownData;

#else

	TArray<float> FloatBufferProperty = TArray<float>();
	TArray<FString> StringArrayProperty = TArray<FString>();

	UTexture* TextureProperty = nullptr;

	FVector2D Vector2DProperty = FVector2D();
	FVector VectorProperty = FVector();
	FVector4 Vector4Property = FVector4();

	FIntPoint IntPointProperty = FIntPoint();
	FIntVector IntVectorProperty = FIntVector();

	FTouchEngineIntVector4 IntVector4Property = FTouchEngineIntVector4();

	FColor ColorProperty = FColor();
	TMap<FString, int> FakeDropDownData = TMap<FString, int>();


	Ar << FloatBufferProperty;
	Ar << StringArrayProperty;

	Ar << TextureProperty;

	Ar << Vector2DProperty;
	Ar << VectorProperty;
	Ar << Vector4Property;

	Ar << IntPointProperty;
	Ar << IntVectorProperty;

	Ar << IntVector4Property.X;
	Ar << IntVector4Property.Y;
	Ar << IntVector4Property.Z;
	Ar << IntVector4Property.W;

	Ar << ColorProperty;
	Ar << FakeDropDownData;

#endif
	
	// write void pointer
	if (Ar.IsSaving())
	{
		// writing dynamic variable to archive
		switch (VarType)
		{
		case EVarType::Bool:
			{
				// A pulse is an event, not a state: a saved one would fire again on every load
				bool TempBool = GetValueAsBool() && (VarIntent != EVarIntent::Pulse || Ar.IsTransacting());
				Ar << TempBool;
				break;
			}
		case EVarType::Int:
			{
				// The saved format writes one value when Count is 0 or 1, and Count values otherwise. Missing values are written as 0.
				if (Count <= 1)
				{
					int TempInt = GetValueAsInt();
					Ar << TempInt;
				}
				else
				{
					const int* Values = GetValueAsIntArray();
					const int32 NumValues = Values ? ValueNum : 0;
					for (int i = 0; i < Count; i++)
					{
						int TempIntIndex = i < NumValues ? Values[i] : 0;
						Ar << TempIntIndex;
					}
				}
				break;
			}
		case EVarType::Double:
			{
				if (Count <= 1)
				{
					double TempDouble = GetValueAsDouble();
					Ar << TempDouble;
				}
				else
				{
					const double* Values = GetValueAsDoubleArray();
					const int32 NumValues = Values ? ValueNum : 0;
					for (int i = 0; i < Count; i++)
					{
						double TempDoubleIndex = i < NumValues ? Values[i] : 0.0;
						Ar << TempDoubleIndex;
					}
				}
				break;
			}
		case EVarType::Float:
			{
				float TempFloat = GetValueAsFloat();
				Ar << TempFloat;
				break;
			}
		case EVarType::CHOP:
			{
				FTouchEngineCHOP TempChop = GetValueAsCHOP();
				Ar.UsingCustomVersion(FTouchEngineDynamicVariableStructVersion::GUID);
				TempChop.Serialize(Ar);
				break;
			}
		case EVarType::String:
			{
				if (!bIsArray)
				{
					FString TempString = GetValueAsString();
					Ar << TempString;
				}
				else
				{
					TArray<FString> TempStringArray = GetValueAsStringArray();
					Ar << TempStringArray;
				}
				break;
			}
		case EVarType::Texture:
			{
				UTexture* TempTexture = GetValueAsTexture();
				if (!IsValid(TempTexture))
				{
					TempTexture = nullptr;
				}
				Ar << TempTexture;
				break;
			}
		default:
			// unsupported type
			break;
		}
	}
	// read void pointer
	else if (Ar.IsLoading())
	{
		switch (VarType)
		{
		case EVarType::Bool:
			{
				bool TempBool = false;
				Ar << TempBool;
				SetValue(TempBool && (VarIntent != EVarIntent::Pulse || Ar.IsTransacting()));
				break;
			}
		case EVarType::Int:
			{
				// Mirrors the save: one value when Count is 0 or 1, Count values otherwise
				TArray<int> Values;
				Values.SetNumZeroed(FMath::Max(Count, 1));
				for (int& TempInt : Values)
				{
					Ar << TempInt;
				}

				if (!bIsArray)
				{
					SetValue(Values[0]);
				}
				else
				{
					// An empty array (Count 0) still has one placeholder value in the archive
					Values.SetNum(FMath::Max(Count, 0));
					SetValue(Values);
				}
				break;
			}
		case EVarType::Double:
			{
				TArray<double> Values;
				Values.SetNumZeroed(FMath::Max(Count, 1));
				for (double& TempDouble : Values)
				{
					Ar << TempDouble;
				}

				if (!bIsArray)
				{
					SetValue(Values[0]);
				}
				else
				{
					Values.SetNum(FMath::Max(Count, 0));
					SetValue(Values);
				}
				break;
			}
		case EVarType::Float:
			{
				float TempFloat = 0.f;
				Ar << TempFloat;
				if (!bIsArray)
				{
					SetValue(TempFloat);
				}
				else
				{
					// Legacy: the parser never creates Float variables, and only one value was ever saved for them
					SetValue(TArray<float>{TempFloat});
				}
				break;
			}
		case EVarType::CHOP:
			{
				FTouchEngineCHOP TempCHOP;
				
				Ar.UsingCustomVersion(FTouchEngineDynamicVariableStructVersion::GUID);
				const int32 CustomVersion = Ar.CustomVer(FTouchEngineDynamicVariableStructVersion::GUID);

				// we would just discard older data as it is not really needed
				if (CustomVersion >= FTouchEngineDynamicVariableStructVersion::RemovedUTouchEngineCHOP)
				{
					TempCHOP.Serialize(Ar);
				}
				else
				{
					UDEPRECATED_TouchEngineCHOPMinimal* TempUCHOP = nullptr;
					Ar << TempUCHOP;
					if (TempUCHOP)
					{
						UE_LOG(LogTouchEngineComponent, Warning, TEXT("UDEPRECATED_TouchEngineCHOPMinimal is not null in Ar.IsLoading()"));
						// SetValue(TempCHOP->ToCHOP());
					}
				}

				if (TempCHOP.IsValid()) //todo: double check this part
				{
					SetValue(TempCHOP);
				}
#if WITH_EDITORONLY_DATA
				else if(CHOPProperty.IsValid())
				{
					SetValue(CHOPProperty);
				}
				else
				{
					SetValue(FloatBufferProperty);
				}
#endif
				
				break;
			}
		case EVarType::String:
			{
				if (!bIsArray)
				{
					FString TempString = FString("");
					Ar << TempString;
					SetValue(TempString);
				}
				else
				{
					TArray<FString> TempStringArray;
					Ar << TempStringArray;

					// Count is the number of rows and Size the number of cells
					const int32 NumCells = TempStringArray.Num();
					if (Count > 0 && NumCells == Size && NumCells % Count == 0)
					{
						SetValueAsDAT(TempStringArray, Count, NumCells / Count);
					}
					else
					{
						// Saved by an older version. A string array set as a whole has Count = cells and Size in bytes (each string's length + 1):
						// it is a single column. A table with several columns was saved with only its first Count cells: that data is
						// incomplete, so it is cleared, as those versions did when loading it.
						int32 NumBytes = 0;
						for (const FString& Cell : TempStringArray)
						{
							NumBytes += Cell.Len() + 1;
						}
						SetValueAsDAT(Size == NumBytes ? TempStringArray : TArray<FString>(), NumCells, 1);
					}
				}
				break;
			}
		case EVarType::Texture:
			{
				UTexture* TempTexture = nullptr;
				Ar << TempTexture;
				SetValue(TempTexture);
				break;
			}
		default:
			// unsupported type
			break;
		}
	}

	return true;
}

FString FTouchEngineDynamicVariableStruct::ExportValue(const EPropertyPortFlags PortFlags) const
{
	FString ValueStr;
	
	switch (VarType)
	{
	case EVarType::Bool:
		{
			const bool TempValue = GetValueAsBool() && VarIntent != EVarIntent::Pulse; // As when it is saved
			ExportSingleValue<FBoolProperty>(ValueStr, TempValue, PortFlags);
			break;
		}
	case EVarType::Int:
		{
			if (!bIsArray)
			{
				const int TempValue = GetValueAsInt();
				ExportSingleValueWithDefaults<FIntProperty>(ValueStr, TempValue, PortFlags);
			}
			else
			{
				const TArray<int> TempValue = GetValueAsIntTArray();
				ExportArrayValuesWithDefaults<FIntProperty>(ValueStr, TempValue, PortFlags);
			}
			break;
		}
	case EVarType::Double:
		{
			if (!bIsArray)
			{
				const double TempValue = GetValueAsDouble();
				ExportSingleValueWithDefaults<FDoubleProperty>(ValueStr, TempValue, PortFlags);
			}
			else
			{
				const TArray<double> TempValue = GetValueAsDoubleTArray();
				ExportArrayValuesWithDefaults<FDoubleProperty>(ValueStr, TempValue, PortFlags);
			}
			break;
		}
	case EVarType::Float:
		{
			if (!bIsArray)
			{
				const float TempValue = GetValueAsFloat();
				ExportSingleValueWithDefaults<FFloatProperty>(ValueStr, TempValue, PortFlags);
			}
			else
			{
				const TArray<float> TempValue = GetValueAsFloatTArray();
				ExportArrayValuesWithDefaults<FFloatProperty>(ValueStr, TempValue, PortFlags);
			}
			break;
		}
	case EVarType::CHOP:
		{
			const FTouchEngineCHOP TempValue = GetValueAsCHOP();
			ExportStruct(ValueStr, TempValue, PortFlags);
			break;
		}
	case EVarType::String:
		{
			if (!bIsArray)
			{
				const FString TempValue = GetValueAsString();
				ExportSingleValueWithDefaults<FStrProperty>(ValueStr, TempValue, PortFlags);
			}
			else
			{
				const TArray<FString> TempValue = GetValueAsStringArray();
				ExportArrayValues<FStrProperty>(ValueStr, TempValue, PortFlags);
			}
			break;
		}
	case EVarType::Texture:
		{
			const UTexture* TempValue = GetValueAsTexture();
			ExportSingleValue<FObjectProperty>(ValueStr, TempValue, PortFlags);
			break;
		}
	default:
		// unsupported type, leave empty and will not export
		break;
	}
	
	return ValueStr;
}

const TCHAR* FTouchEngineDynamicVariableStruct::ImportValue(const TCHAR* Buffer, const EPropertyPortFlags PortFlags, FOutputDevice* ErrorText)
{
	switch (VarType)
	{
	case EVarType::Bool:
		{
			bool TempValue = false;
			return ImportAndSetSingleValue<FBoolProperty>(Buffer, TempValue, PortFlags, ErrorText);
		}
	case EVarType::Int:
		{
			if (!bIsArray)
			{
				int TempValue = 0;
				return ImportAndSetSingleValueWithDefaults<FIntProperty>(Buffer, TempValue, PortFlags, ErrorText);
			}
			else
			{
				TArray<int> TempValue;
				return ImportAndSetArrayValuesWithDefaults<FIntProperty>(Buffer, TempValue, PortFlags, ErrorText);
			}
		}
	case EVarType::Double:
		{
			if (!bIsArray)
			{
				double TempValue = 0.0;
				return ImportAndSetSingleValueWithDefaults<FDoubleProperty>(Buffer, TempValue, PortFlags, ErrorText);
			}
			else
			{
				TArray<double> TempValue;
				return ImportAndSetArrayValuesWithDefaults<FDoubleProperty>(Buffer, TempValue, PortFlags, ErrorText);
			}
		}
	case EVarType::Float:
		{
			if (!bIsArray)
			{
				float TempValue = 0.f;
				return ImportAndSetSingleValueWithDefaults<FFloatProperty>(Buffer, TempValue, PortFlags, ErrorText);
			}
			else
			{
				TArray<float> TempValue;
				return ImportAndSetArrayValuesWithDefaults<FFloatProperty>(Buffer, TempValue, PortFlags, ErrorText);
			}
		}
	case EVarType::CHOP:
		{
			FTouchEngineCHOP TempValue;
			return ImportAndSetStruct(Buffer, TempValue, PortFlags, ErrorText);
		}
	case EVarType::String:
		{
			if (!bIsArray)
			{
				FString TempValue;
				return ImportAndSetSingleValueWithDefaults<FStrProperty>(Buffer, TempValue, PortFlags, ErrorText);
			}
			else
			{
				// The text holds the cells only. When their number matches the current value, as when a component is duplicated, keep its
				// shape; otherwise the cells are read as a single column
				TArray<FString> Cells;
				Buffer = ImportArrayValues<FStrProperty, FString>(Buffer, Cells, PortFlags, ErrorText);
				if (Buffer)
				{
					int32 NumRows, NumColumns;
					GetDATShape(NumRows, NumColumns);
					if (NumColumns > 1 && Cells.Num() == NumRows * NumColumns)
					{
						SetValueAsDAT(Cells, NumRows, NumColumns);
					}
					else
					{
						SetValue(Cells);
					}
				}
				return Buffer;
			}
		}
	case EVarType::Texture:
		{
			UTexture* TempValue = nullptr;
			return ImportAndSetUObject(Buffer, TempValue, PortFlags, ErrorText);
		}
	default:
		// unsupported type
		break;
	}
	
	return nullptr;
}

bool FTouchEngineDynamicVariableStruct::Identical(const FTouchEngineDynamicVariableStruct* Other, uint32 PortFlags) const
{
	if (!Other)
	{
		return false;
	}
	if (Other == this)
	{
		return true;
	}

	// Compares the type, the shape and the value. Two empty arrays are identical, and float arrays are compared in full.
	return HasSameValue(Other);
}


TFuture<bool> FTouchEngineDynamicVariableStruct::SendInput(UE::TouchEngine::FTouchVariableManager& VariableManager, const FTouchEngineInputFrameData& FrameData)
{
	DECLARE_SCOPE_CYCLE_COUNTER(TEXT("  I.Bb [GT] Cook Frame - Send Input"), STAT_TE_I_Bb, STATGROUP_TouchEngine);

	switch (VarType)
	{
	case EVarType::Bool:
		{
			const bool Op = GetValueAsBool();
			VariableManager.SetBooleanInput(VarIdentifier, Op);
			break;
		}
	case EVarType::Int:
		{
			// For arrays, send the values actually stored. If there are fewer than TouchEngine expects, SetIntegerInput reports it.
			TArray<int32_t> Op;
			if (bIsArray)
			{
				Op = GetValueAsIntTArray();
			}
			else
			{
				Op.Add(GetValueAsInt());
			}
			VariableManager.SetIntegerInput(VarIdentifier, Op);
			break;
		}
	case EVarType::Double:
		{
			TArray<double> Op;
			if (bIsArray)
			{
				Op = GetValueAsDoubleTArray();
			}
			else
			{
				Op.Add(GetValueAsDouble());
			}

			VariableManager.SetDoubleInput(VarIdentifier, Op);
			break;
		}
	case EVarType::Float:
		{
			FTouchEngineCHOPChannel CHOPChannel;
			CHOPChannel.Values.Add(GetValueAsFloat());
			VariableManager.SetCHOPInputSingleSample(VarIdentifier, CHOPChannel);
			break;
		}
	case EVarType::CHOP:
		{
			const FTouchEngineCHOP CHOP = GetValueAsCHOP(); //no need to check if valid as this is checked down the track
			if (CHOP.Channels.IsEmpty() && !bSendEmptyValue && !VariableManager.HasInputValue(VarIdentifier))
			{
				break; // Never set: the In CHOP keeps its own content (see bSendEmptyValue)
			}
			VariableManager.SetCHOPInput(VarIdentifier, CHOP);
			break;
		}
	case EVarType::String:
		{
			if (!bIsArray)
			{
				// The value is already stored as UTF-8, which is what TouchEngine expects
				const char* Op = ValueStorage == EValueStorage::String ? static_cast<const char*>(Value) : "";
				VariableManager.SetStringInput(VarIdentifier, Op);
			}
			else
			{
				int32 NumRows, NumColumns;
				GetDATShape(NumRows, NumColumns);
				if (NumRows == 0 && !bSendEmptyValue && !VariableManager.HasInputValue(VarIdentifier))
				{
					break; // Never set: the In DAT keeps its own content (see bSendEmptyValue)
				}

				FTouchDATFull Op;
				Op.TableData = TouchObject<TETable>::make_take(TETableCreate());
				TETableResize(Op.TableData, NumRows, NumColumns);

				// The cells are stored in row order, already in UTF-8
				const char* const* Cells = static_cast<const char* const*>(Value);
				for (int32 Row = 0; Row < NumRows; ++Row)
				{
					for (int32 Column = 0; Column < NumColumns; ++Column)
					{
						TETableSetStringValue(Op.TableData, Row, Column, Cells[Row * NumColumns + Column]);
					}
				}

				VariableManager.SetTableInput(VarIdentifier, Op);
			}
			break;
		}
	case EVarType::Texture:
		{
			TPromise<bool> Promise;
			TFuture<bool> Future = Promise.GetFuture();
			VariableManager.SetTOPInput(VarIdentifier, GetExportedTexture(), FrameData).Next([Promise = MoveTemp(Promise)](bool bValue) mutable
			{
				Promise.EmplaceValue(bValue);
			});
			return Future;
		}
	default:
		{
			// unimplemented type
			break;
		}
	}

	return MakeFulfilledPromise<bool>(true).GetFuture();
}

void FTouchEngineDynamicVariableStruct::GetOutput(const UTouchEngineInfo* EngineInfo)
{
	if (!EngineInfo)
	{
		return;
	}

	FrameLastUpdated = EngineInfo->GetFrameLastUpdatedForParameter(VarIdentifier);

	switch (VarType)
	{
	case EVarType::Bool:
		{
			const bool Op = EngineInfo->GetBooleanOutput(VarIdentifier);
			SetValue(Op);
			break;
		}
	case EVarType::Int:
		{
			if (bIsArray)
			{
				// Read every value of the output, not only the first one. On a failed read, keep the previous values.
				const TArray<int32> Op = EngineInfo->GetIntegerArrayOutput(VarIdentifier);
				if (!Op.IsEmpty())
				{
					SetValue(Op);
				}
			}
			else
			{
				const int32 Op = EngineInfo->GetIntegerOutput(VarIdentifier);
				SetValue(Op);
			}
			break;
		}
	case EVarType::Double:
		{
			if (bIsArray)
			{
				const TArray<double> Op = EngineInfo->GetDoubleArrayOutput(VarIdentifier);
				if (!Op.IsEmpty())
				{
					SetValue(Op);
				}
			}
			else
			{
				const double Op = EngineInfo->GetDoubleOutput(VarIdentifier);
				SetValue(Op);
			}
			break;
		}
	case EVarType::Float:
		{
			break;
		}
	case EVarType::CHOP:
		{
			FTouchEngineCHOP Chop;
			{
				DECLARE_SCOPE_CYCLE_COUNTER(TEXT("      III.B.1a [GT] Post Cook - DynVar - Get Output CHOP"), STAT_TE_III_B_1_CHOPa, STATGROUP_TouchEngine);
				Chop = EngineInfo->GetCHOPOutput(VarIdentifier); //no need to check if valid as this is checked down the track
			}
			{
				DECLARE_SCOPE_CYCLE_COUNTER(TEXT("      III.B.1b [GT] Post Cook - DynVar - Get Output CHOP - SetValue"), STAT_TE_III_B_1_CHOPb, STATGROUP_TouchEngine);
				SetValue(Chop);
			}

			break;
		}
	case EVarType::String:
		{
			if (!bIsArray)
			{
				const TouchObject<TEString> Op = EngineInfo->GetStringOutput(VarIdentifier);
				if (Op)
				{
					SetValue(FString(UTF8_TO_TCHAR(Op->string)));
				}
			}
			else
			{
				const FTouchDATFull Op = EngineInfo->GetTableOutput(VarIdentifier);
				if (!Op.TableData)
				{
					break;
				}

				const int32 RowCount = TETableGetRowCount(Op.TableData);
				const int32 ColumnCount = TETableGetColumnCount(Op.TableData);

				TArray<FString> Buffer;
				Buffer.Reserve(RowCount * ColumnCount);
				for (int i = 0; i < RowCount; i++)
				{
					for (int j = 0; j < ColumnCount; j++)
					{
						Buffer.Add(UTF8_TO_TCHAR(TETableGetStringValue(Op.TableData, i, j)));
					}
				}

				SetValueAsDAT(Buffer, RowCount, ColumnCount);
			}
			break;
		}
	case EVarType::Texture:
		{
			DECLARE_SCOPE_CYCLE_COUNTER(TEXT("    III.B.1 [GT] Post Cook - DynVar - Get Output TOP"), STAT_TE_III_B_1_TOP, STATGROUP_TouchEngine);
			UTexture2D* TOP = EngineInfo->GetTOPOutput(VarIdentifier);
			SetValue(TOP);
			break;
		}
	default:
		{
			// unimplemented type
			return;
		}
	}
}

FText FTouchEngineDynamicVariableStruct::GetTooltip() const
{
	FFormatNamedArguments Args;
	Args.Add(TEXT("label"), FText::FromString(VarLabel));
	Args.Add(TEXT("name"), FText::FromString(GetCleanVariableName()));
	Args.Add(TEXT("id"), FText::FromString(VarIdentifier));
	Args.Add(TEXT("type"), StaticEnum<EVarType>()->GetDisplayNameTextByValue(static_cast<int64>(VarType))); //FText::FromString(UEnum::GetValueAsString(VarType))
	Args.Add(TEXT("intent"), StaticEnum<EVarIntent>()->GetDisplayNameTextByValue(static_cast<int64>(VarIntent))); //FText::FromString(UEnum::GetValueAsString(VarIntent))
	Args.Add(TEXT("count"), FText::AsNumber(Count));
	FString DefaultValueStr;
	if (!DefaultValue.IsEmpty())
	{
		switch (VarType)
		{
		case EVarType::Bool:
			if (ensure(DefaultValue.GetType() == EVariantTypes::Bool))
			{
				DefaultValueStr = DefaultValue.GetValue<bool>() ? TEXT("On") : TEXT("Off");
			}
			break;
		case EVarType::Int:
			DefaultValueStr = GetDefaultValueTooltipString<int32>();
			break;
		case EVarType::Double:
			DefaultValueStr = GetDefaultValueTooltipString<double>();
			break;
		case EVarType::Float:
			DefaultValueStr = GetDefaultValueTooltipString<float>();
			break;
		case EVarType::String:
			if (ensure(DefaultValue.GetType() == EVariantTypes::String))
			{
				if (!bIsArray)
				{
					DefaultValueStr = DefaultValue.GetValue<FString>();
				}
			}
			break;
		default:
			break;
		}
	}
	Args.Add(TEXT("default"), !DefaultValueStr.IsEmpty() ? FText::FromString(TEXT("\nDefault:   ") + DefaultValueStr) : FText{});

	FString ClampMinValueStr;
	FString ClampMaxValueStr;
	if (!ClampMin.IsEmpty() || !ClampMax.IsEmpty())
	{
		switch (VarType)
		{
		case EVarType::Int:
			ClampMinValueStr = GetMinOrMaxTooltipString<int32>(ClampMin);
			ClampMaxValueStr = GetMinOrMaxTooltipString<int32>(ClampMax);
			break;
		case EVarType::Double:
			ClampMinValueStr = GetMinOrMaxTooltipString<double>(ClampMin);
			ClampMaxValueStr = GetMinOrMaxTooltipString<double>(ClampMax);
			break;
		case EVarType::Float:
			ClampMinValueStr = GetMinOrMaxTooltipString<float>(ClampMin);
			ClampMaxValueStr = GetMinOrMaxTooltipString<float>(ClampMax);
			break;
		default:
			break;
		}
	}
	Args.Add(TEXT("minmax"), (!ClampMinValueStr.IsEmpty() || !ClampMaxValueStr.IsEmpty()) ?
		FText::FromString(TEXT("\nMin < Max:   ") + ClampMinValueStr + TEXT("  <  ") + ClampMaxValueStr) : FText{});
	
	FString UIMinValueStr;
	FString UIMaxValueStr;
	if (!UIMin.IsEmpty() || !UIMax.IsEmpty())
	{
		switch (VarType)
		{
		case EVarType::Int:
			UIMinValueStr = GetMinOrMaxTooltipString<int32>(UIMin);
			UIMaxValueStr = GetMinOrMaxTooltipString<int32>(UIMax);
			break;
		case EVarType::Double:
			UIMinValueStr = GetMinOrMaxTooltipString<double>(UIMin);
			UIMaxValueStr = GetMinOrMaxTooltipString<double>(UIMax);
			break;
		case EVarType::Float:
			UIMinValueStr = GetMinOrMaxTooltipString<float>(UIMin);
			UIMaxValueStr = GetMinOrMaxTooltipString<float>(UIMax);
			break;
		default:
			break;
		}
	}
	Args.Add(TEXT("uiminmax"), (!UIMinValueStr.IsEmpty() || !UIMaxValueStr.IsEmpty()) ?
		FText::FromString(TEXT("\nUI Min < UI Max:   ") + UIMinValueStr + TEXT("  <  ") + UIMaxValueStr) : FText{});
	
	FText Tooltip = FText::Format(INVTEXT("Label:   {label}\nName:   {name}\nIdentifier:   {id}\nCount:   {count}\nType:   {type}\nIntent:   {intent}{default}{minmax}{uiminmax}"),Args);
	return Tooltip;
}

// ---------------------------------------------------------------------------------------------------------------------
// ------------------------- UDEPRECATED_TouchEngineCHOPMinimal
// ---------------------------------------------------------------------------------------------------------------------

TArray<float> UDEPRECATED_TouchEngineCHOPMinimal::GetChannel(const int32 Index) const
{
	if (Index < NumChannels)
	{
		TArray<float> RetVal;

		for (int32 i = Index * NumSamples; i < (Index * NumSamples) + NumSamples; i++)
		{
			RetVal.Add(ChannelsAppended[i]);
		}

		return RetVal;
	}
	return TArray<float>();
}

void UDEPRECATED_TouchEngineCHOPMinimal::FillFromCHOP(const FTouchEngineCHOP& CHOP)
{
	NumChannels = 0;
	NumSamples = 0;
	ChannelNames.Empty();

	if (CHOP.GetCombinedValues(ChannelsAppended)) //if valid
	{
		NumChannels = CHOP.Channels.Num();
		NumSamples = CHOP.Channels.IsEmpty() ? 0 : CHOP.Channels[0].Values.Num();
		ChannelNames = CHOP.GetChannelNames();
	}
}

FTouchEngineCHOP UDEPRECATED_TouchEngineCHOPMinimal::ToCHOP() const
{
	FTouchEngineCHOP CHOP;

	CHOP.Channels.Reserve(NumChannels);

	for (int i = 0; i < NumChannels; ++i)
	{
		FTouchEngineCHOPChannel ChopChannel;
		ChopChannel.Values = GetChannel(i);
		ChopChannel.Name = ChannelNames.IsValidIndex(i) ? ChannelNames[i] : FString();

		CHOP.Channels.Emplace(ChopChannel);
	}

	return CHOP;
}

// ---------------------------------------------------------------------------------------------------------------------
// ------------------------- UTouchEngineDAT
// ---------------------------------------------------------------------------------------------------------------------

TArray<FString> UTouchEngineDAT::GetRow(const int32 Row)
{
	if (Row >= 0 && Row < NumRows)
	{
		TArray<FString> RetVal;

		for (int32 Index = Row * NumColumns; Index < Row * NumColumns + NumColumns; Index++)
		{
			RetVal.Add(ValuesAppended[Index]);
		}

		return RetVal;
	}
	else
	{
		return TArray<FString>();
	}
}

TArray<FString> UTouchEngineDAT::GetRowByName(const FString& RowName)
{
	for (int32 i = 0; i < NumRows; i++)
	{
		TArray<FString> Row = GetRow(i);

		if (Row.Num() != 0)
		{
			if (Row[0] == RowName)
			{
				return Row;
			}
		}
	}
	return TArray<FString>();
}

TArray<FString> UTouchEngineDAT::GetColumn(const int32 Column)
{
	if (Column >= 0 && Column < NumColumns)
	{
		TArray<FString> RetVal;

		for (int Index = Column; Index < NumRows * NumColumns; Index += NumColumns)
		{
			RetVal.Add(ValuesAppended[Index]);
		}

		return RetVal;
	}
	else
	{
		return TArray<FString>();
	}
}

TArray<FString> UTouchEngineDAT::GetColumnByName(const FString& ColumnName)
{
	for (int32 i = 0; i < NumColumns; i++)
	{
		TArray<FString> Col = GetColumn(i);

		if (Col.Num() != 0)
		{
			if (Col[0] == ColumnName)
			{
				return Col;
			}
		}
	}
	return TArray<FString>();
}

FString UTouchEngineDAT::GetCell(const int32 Column, const int32 Row)
{
	if (Column >= 0 && Column < NumColumns && Row >= 0 && Row < NumRows)
	{
		const int32 Index = Row * NumColumns + Column;
		return ValuesAppended[Index];
	}
	else
	{
		return FString();
	}
}

FString UTouchEngineDAT::GetCellByName(const FString& ColumnName, const FString& RowName)
{
	int RowNum = -1, ColNum = -1;

	for (int32 i = 0; i < NumRows; i++)
	{
		TArray<FString> Row = GetRow(i);

		if (!Row.IsEmpty() && Row[0] == RowName)
		{
			RowNum = i;
			break;
		}
	}

	for (int i = 0; i < NumColumns; i++)
	{
		TArray<FString> Col = GetColumn(i);

		if (!Col.IsEmpty() && Col[0] == ColumnName)
		{
			ColNum = i;
			break;
		}
	}

	if (RowNum == -1 || ColNum == -1)
	{
		return FString();
	}

	return GetCell(ColNum, RowNum);
}

void UTouchEngineDAT::CreateChannels(const TArray<FString>& AppendedArray, const int32 RowCount, const int32 ColumnCount)
{
	if (RowCount * ColumnCount != AppendedArray.Num())
	{
		return;
	}

	ValuesAppended = AppendedArray;
	NumRows = RowCount;
	NumColumns = ColumnCount;
}
