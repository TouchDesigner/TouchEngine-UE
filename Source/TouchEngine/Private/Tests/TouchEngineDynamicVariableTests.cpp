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

// Automation tests for FTouchEngineDynamicVariableStruct: setting and reading values of every type and shape, copying,
// comparing, and saving and loading. They only use the struct, so they need neither TouchDesigner nor a GPU.
// Run them from Tools > Test Automation (filter "TouchEngine"), or from the command line:
//   UnrealEditor-Cmd.exe <Project>.uproject -ExecCmds="Automation RunTests TouchEngine; Quit" -unattended -nullrhi -nosplash

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TouchEngineDynamicVariableStruct.h"
#include "Engine/TouchVariables.h"
#include "Serialization/ObjectReader.h"
#include "Serialization/ObjectWriter.h"

namespace UE::TouchEngine::Tests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FTouchEngineDynamicVariableStruct MakeVar(const EVarType Type, const bool bIsArray, const int32 Count, const EVarScope Scope = EVarScope::Input)
	{
		FTouchEngineDynamicVariableStruct Var;
		Var.VarLabel = TEXT("Test");
		Var.VarName = TEXT("i/test");
		Var.VarIdentifier = TEXT("/test");
		Var.VarScope = Scope;
		Var.VarType = Type;
		Var.bIsArray = bIsArray;
		Var.Count = Count;
		return Var;
	}

	/** Saves the variable to bytes and loads it into a new variable, as a package save and load would. */
	FTouchEngineDynamicVariableStruct SaveAndLoad(FTouchEngineDynamicVariableStruct& Var)
	{
		// Object archives, because the struct also saves object pointers. Marked persistent like a package
		TArray<uint8> Bytes;
		FObjectWriter Writer(Bytes);
		Writer.SetIsPersistent(true);
		Var.Serialize(Writer);

		FObjectReader Reader(Bytes);
		Reader.SetIsPersistent(true);
		Reader.SetCustomVersions(Writer.GetCustomVersions());
		FTouchEngineDynamicVariableStruct Loaded;
		Loaded.Serialize(Reader);
		return Loaded;
	}

	FTouchEngineCHOP MakeCHOP(const TArray<FString>& Names, const TArray<TArray<float>>& Channels)
	{
		FTouchEngineCHOP CHOP;
		for (int32 i = 0; i < Channels.Num(); ++i)
		{
			FTouchEngineCHOPChannel& Channel = CHOP.Channels.AddDefaulted_GetRef();
			Channel.Name = Names.IsValidIndex(i) ? Names[i] : FString();
			Channel.Values = Channels[i];
		}
		return CHOP;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarScalarsTest, "TouchEngine.DynamicVariable.Scalars", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarScalarsTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	FTouchEngineDynamicVariableStruct Bool = MakeVar(EVarType::Bool, false, 1);
	Bool.SetValue(true);
	TestTrue(TEXT("Bool value"), Bool.GetValueAsBool());
	TestTrue(TEXT("Bool after save and load"), SaveAndLoad(Bool).GetValueAsBool());

	FTouchEngineDynamicVariableStruct Int = MakeVar(EVarType::Int, false, 1);
	Int.SetValue(42);
	TestEqual(TEXT("Int value"), Int.GetValueAsInt(), 42);
	TestEqual(TEXT("Int after save and load"), SaveAndLoad(Int).GetValueAsInt(), 42);

	FTouchEngineDynamicVariableStruct Double = MakeVar(EVarType::Double, false, 1);
	Double.SetValue(1.5);
	TestEqual(TEXT("Double value"), Double.GetValueAsDouble(), 1.5);
	TestEqual(TEXT("Double after save and load"), SaveAndLoad(Double).GetValueAsDouble(), 1.5);

	FTouchEngineDynamicVariableStruct String = MakeVar(EVarType::String, false, 1);
	String.SetValue(FString(TEXT("hello")));
	TestEqual(TEXT("String value"), String.GetValueAsString(), FString(TEXT("hello")));
	TestEqual(TEXT("String after save and load"), SaveAndLoad(String).GetValueAsString(), FString(TEXT("hello")));

	// Setting a value of another type is ignored
	Int.SetValue(2.5);
	TestEqual(TEXT("Int ignores a double"), Int.GetValueAsInt(), 42);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarArraysTest, "TouchEngine.DynamicVariable.Arrays", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarArraysTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	FTouchEngineDynamicVariableStruct IntArray = MakeVar(EVarType::Int, true, 3);
	IntArray.SetValue(TArray<int>{1, 2, 3});
	TestEqual(TEXT("Int array value"), IntArray.GetValueAsIntTArray(), TArray<int>{1, 2, 3});
	TestEqual(TEXT("Int array count"), IntArray.Count, 3);
	TestEqual(TEXT("Int array after save and load"), SaveAndLoad(IntArray).GetValueAsIntTArray(), TArray<int>{1, 2, 3});

	FTouchEngineDynamicVariableStruct DoubleArray = MakeVar(EVarType::Double, true, 4);
	DoubleArray.SetValue(TArray<double>{1.5, 2.5, 3.5, 4.5});
	TestEqual(TEXT("Double array value"), DoubleArray.GetValueAsDoubleTArray(), TArray<double>{1.5, 2.5, 3.5, 4.5});
	TestEqual(TEXT("Double array after save and load"), SaveAndLoad(DoubleArray).GetValueAsDoubleTArray(), TArray<double>{1.5, 2.5, 3.5, 4.5});

	// Float values sent to a double array are converted
	FTouchEngineDynamicVariableStruct FromFloats = MakeVar(EVarType::Double, true, 3);
	FromFloats.SetValue(TArray<float>{0.5f, 1.f, 2.f});
	TestEqual(TEXT("Double array set from floats"), FromFloats.GetValueAsDoubleTArray(), TArray<double>{0.5, 1.0, 2.0});

	FTouchEngineDynamicVariableStruct Color = MakeVar(EVarType::Double, true, 4);
	Color.VarIntent = EVarIntent::Color;
	Color.SetValue(FLinearColor(0.1f, 0.2f, 0.3f, 0.4f));
	TestEqual(TEXT("Color value"), Color.GetValueAsLinearColor(), FLinearColor(0.1f, 0.2f, 0.3f, 0.4f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarCHOPTest, "TouchEngine.DynamicVariable.CHOP", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarCHOPTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	const FTouchEngineCHOP CHOP = MakeCHOP({TEXT("tx"), TEXT("ty")}, {{1.f, 2.f, 3.f}, {4.f, 5.f, 6.f}});
	FTouchEngineDynamicVariableStruct Var = MakeVar(EVarType::CHOP, true, 1);
	Var.SetValue(CHOP);
	TestEqual(TEXT("CHOP channel count"), Var.Count, 2);
	TestTrue(TEXT("CHOP value"), Var.GetValueAsCHOP() == CHOP);
	TestTrue(TEXT("CHOP after save and load"), SaveAndLoad(Var).GetValueAsCHOP() == CHOP);

	FTouchEngineDynamicVariableStruct FromFloats = MakeVar(EVarType::CHOP, true, 1);
	FromFloats.SetValueAsCHOP(TArray<float>{1.f, 2.f, 3.f, 4.f}, 2, 2);
	TArray<float> Combined;
	TestTrue(TEXT("CHOP from floats is valid"), FromFloats.GetValueAsCHOP().GetCombinedValues(Combined));
	TestEqual(TEXT("CHOP from floats values"), Combined, TArray<float>{1.f, 2.f, 3.f, 4.f});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarDATTest, "TouchEngine.DynamicVariable.DAT", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarDATTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	const TArray<FString> Column{TEXT("a"), TEXT("b"), TEXT("c")};
	FTouchEngineDynamicVariableStruct Var = MakeVar(EVarType::String, true, 1);
	Var.SetValueAsDAT(Column, 3, 1);
	TestEqual(TEXT("Single-column DAT cells"), Var.GetValueAsStringArray(), Column);

	const UTouchEngineDAT* DAT = Var.GetValueAsDAT();
	if (TestNotNull(TEXT("Single-column DAT object"), DAT))
	{
		TestEqual(TEXT("Single-column DAT rows"), DAT->NumRows, 3);
		TestEqual(TEXT("Single-column DAT columns"), DAT->NumColumns, 1);
	}
	TestEqual(TEXT("Single-column DAT after save and load"), SaveAndLoad(Var).GetValueAsStringArray(), Column);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarCopyTest, "TouchEngine.DynamicVariable.Copy", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarCopyTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	FTouchEngineDynamicVariableStruct DoubleArray = MakeVar(EVarType::Double, true, 3);
	DoubleArray.SetValue(TArray<double>{1.0, 2.0, 3.0});
	FTouchEngineDynamicVariableStruct DoubleCopy = DoubleArray;
	TestTrue(TEXT("Copied double array is identical"), DoubleCopy.Identical(&DoubleArray, 0));
	TestTrue(TEXT("Copied double array has the same value"), DoubleCopy.HasSameValue(&DoubleArray));
	DoubleCopy.SetValue(TArray<double>{7.0, 8.0, 9.0});
	TestEqual(TEXT("Changing the copy leaves the original alone"), DoubleArray.GetValueAsDoubleTArray(), TArray<double>{1.0, 2.0, 3.0});
	TestFalse(TEXT("Changed copy is no longer identical"), DoubleCopy.Identical(&DoubleArray, 0));

	FTouchEngineDynamicVariableStruct String = MakeVar(EVarType::String, false, 1);
	String.SetValue(FString(TEXT("text")));
	const FTouchEngineDynamicVariableStruct StringCopy = String;
	TestEqual(TEXT("Copied string"), StringCopy.GetValueAsString(), FString(TEXT("text")));

	FTouchEngineDynamicVariableStruct CHOP = MakeVar(EVarType::CHOP, true, 1);
	CHOP.SetValue(MakeCHOP({TEXT("a")}, {{1.f, 2.f}}));
	const FTouchEngineDynamicVariableStruct CHOPCopy = CHOP;
	TestTrue(TEXT("Copied CHOP"), CHOPCopy.GetValueAsCHOP() == CHOP.GetValueAsCHOP());

	FTouchEngineDynamicVariableStruct DAT = MakeVar(EVarType::String, true, 1);
	DAT.SetValueAsDAT({TEXT("x"), TEXT("y")}, 2, 1);
	const FTouchEngineDynamicVariableStruct DATCopy = DAT;
	TestEqual(TEXT("Copied DAT"), DATCopy.GetValueAsStringArray(), TArray<FString>{TEXT("x"), TEXT("y")});

	// SetValue(Other) copies the value between variables of the same type and shape
	FTouchEngineDynamicVariableStruct Target = MakeVar(EVarType::Double, true, 3);
	Target.SetValue(&DoubleArray);
	TestEqual(TEXT("SetValue from another variable"), Target.GetValueAsDoubleTArray(), TArray<double>{1.0, 2.0, 3.0});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarExportImportTest, "TouchEngine.DynamicVariable.ExportImport", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarExportImportTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// Copy and paste in the details panel goes through ExportValue and ImportValue
	FTouchEngineDynamicVariableStruct Source = MakeVar(EVarType::Double, true, 3);
	Source.SetValue(TArray<double>{1.0, 2.0, 3.0});
	Source.DefaultValue = TArray<double>{0.0, 0.5, 1.0};
	Source.ClampMin = TArray<TOptional<double>>{0.0, {}, -1.0};

	const FString Exported = Source.ExportValue();
	FTouchEngineDynamicVariableStruct Target = MakeVar(EVarType::Double, true, 3);
	TestNotNull(TEXT("Import succeeds"), Target.ImportValue(*Exported));
	TestEqual(TEXT("Imported value"), Target.GetValueAsDoubleTArray(), TArray<double>{1.0, 2.0, 3.0});
	TestEqual(TEXT("Imported default value"), Target.DefaultValue.GetValue<TArray<double>>(), TArray<double>{0.0, 0.5, 1.0});

	FTouchEngineDynamicVariableStruct IntSource = MakeVar(EVarType::Int, false, 1);
	IntSource.SetValue(7);
	FTouchEngineDynamicVariableStruct IntTarget = MakeVar(EVarType::Int, false, 1);
	TestNotNull(TEXT("Int import succeeds"), IntTarget.ImportValue(*IntSource.ExportValue()));
	TestEqual(TEXT("Imported int"), IntTarget.GetValueAsInt(), 7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarMultiColumnDATTest, "TouchEngine.DynamicVariable.MultiColumnDAT", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarMultiColumnDATTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// 3 rows of 2 columns, in row order
	const TArray<FString> Cells{TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d"), TEXT("e"), TEXT("f")};
	FTouchEngineDynamicVariableStruct Var = MakeVar(EVarType::String, true, 1);
	Var.SetValueAsDAT(Cells, 3, 2);
	TestEqual(TEXT("Multi-column DAT cells"), Var.GetValueAsStringArray(), Cells);
	TestEqual(TEXT("Multi-column DAT count is the number of rows"), Var.Count, 3);

	const UTouchEngineDAT* DAT = Var.GetValueAsDAT();
	if (TestNotNull(TEXT("Multi-column DAT object"), DAT))
	{
		TestEqual(TEXT("Multi-column DAT rows"), DAT->NumRows, 3);
		TestEqual(TEXT("Multi-column DAT columns"), DAT->NumColumns, 2);
	}

	const FTouchEngineDynamicVariableStruct Loaded = SaveAndLoad(Var);
	TestEqual(TEXT("Multi-column DAT cells after save and load"), Loaded.GetValueAsStringArray(), Cells);
	const UTouchEngineDAT* LoadedDAT = Loaded.GetValueAsDAT();
	if (TestNotNull(TEXT("Multi-column DAT object after save and load"), LoadedDAT))
	{
		TestEqual(TEXT("Multi-column DAT columns after save and load"), LoadedDAT->NumColumns, 2);
	}

	const FTouchEngineDynamicVariableStruct Copy = Var;
	const UTouchEngineDAT* CopiedDAT = Copy.GetValueAsDAT();
	if (TestNotNull(TEXT("Copied multi-column DAT object"), CopiedDAT))
	{
		TestEqual(TEXT("Copied multi-column DAT columns"), CopiedDAT->NumColumns, 2);
	}

	// Cells that do not fill the given rows and columns clear the value
	AddExpectedMessagePlain(TEXT("does not match"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	Var.SetValueAsDAT({TEXT("x"), TEXT("y"), TEXT("z")}, 2, 2);
	TestTrue(TEXT("Mismatched DAT shape clears the cells"), Var.GetValueAsStringArray().IsEmpty());
	TestEqual(TEXT("Mismatched DAT shape clears the count"), Var.Count, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarNonASCIITest, "TouchEngine.DynamicVariable.NonASCII", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarNonASCIITest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// Values are stored as UTF-8 for TouchEngine, so accents and other scripts must survive the round trip
	const FString Text = TEXT("caf\u00e9 \u65e5\u672c \u00fc\u00df");
	FTouchEngineDynamicVariableStruct String = MakeVar(EVarType::String, false, 1);
	String.SetValue(Text);
	TestEqual(TEXT("Non-ASCII string"), String.GetValueAsString(), Text);
	TestEqual(TEXT("Non-ASCII string after save and load"), SaveAndLoad(String).GetValueAsString(), Text);
	TestEqual(TEXT("Non-ASCII string after copy"), FTouchEngineDynamicVariableStruct(String).GetValueAsString(), Text);

	const TArray<FString> Cells{Text, TEXT("\u00e0")};
	FTouchEngineDynamicVariableStruct DAT = MakeVar(EVarType::String, true, 1);
	DAT.SetValueAsDAT(Cells, 2, 1);
	TestEqual(TEXT("Non-ASCII DAT cells"), DAT.GetValueAsStringArray(), Cells);
	TestEqual(TEXT("Non-ASCII DAT cells after save and load"), SaveAndLoad(DAT).GetValueAsStringArray(), Cells);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarScalarOnArrayTest, "TouchEngine.DynamicVariable.ScalarSetterOnArray", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarScalarOnArrayTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// A single value cannot fill an array variable: it is refused with a warning, and the array is left alone
	AddExpectedMessagePlain(TEXT("cannot be set from a single"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 4);

	FTouchEngineDynamicVariableStruct IntArray = MakeVar(EVarType::Int, true, 3);
	IntArray.SetValue(TArray<int>{1, 2, 3});
	IntArray.SetValue(5);
	TestEqual(TEXT("Int array ignores a single int"), IntArray.GetValueAsIntTArray(), TArray<int>{1, 2, 3});

	FTouchEngineDynamicVariableStruct DoubleArray = MakeVar(EVarType::Double, true, 2);
	DoubleArray.SetValue(TArray<double>{1.0, 2.0});
	DoubleArray.SetValue(5.0);
	TestEqual(TEXT("Double array ignores a single double"), DoubleArray.GetValueAsDoubleTArray(), TArray<double>{1.0, 2.0});

	FTouchEngineDynamicVariableStruct FloatArray = MakeVar(EVarType::Float, true, 2);
	FloatArray.SetValue(TArray<float>{1.f, 2.f});
	FloatArray.SetValue(5.f);
	TestEqual(TEXT("Float array ignores a single float"), FloatArray.GetValueAsFloatTArray(), TArray<float>{1.f, 2.f});

	FTouchEngineDynamicVariableStruct DAT = MakeVar(EVarType::String, true, 1);
	DAT.SetValueAsDAT({TEXT("a"), TEXT("b")}, 2, 1);
	DAT.SetValue(FString(TEXT("c")));
	TestEqual(TEXT("DAT ignores a single string"), DAT.GetValueAsStringArray(), TArray<FString>{TEXT("a"), TEXT("b")});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarEmptyArraysTest, "TouchEngine.DynamicVariable.EmptyArrays", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarEmptyArraysTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// Setting an empty array clears the value and the count, so that SendInput does not send the old count
	FTouchEngineDynamicVariableStruct IntArray = MakeVar(EVarType::Int, true, 3);
	IntArray.SetValue(TArray<int>{1, 2, 3});
	IntArray.SetValue(TArray<int>{});
	TestTrue(TEXT("Empty int array has no values"), IntArray.GetValueAsIntTArray().IsEmpty());
	TestEqual(TEXT("Empty int array count"), IntArray.Count, 0);
	const FTouchEngineDynamicVariableStruct LoadedInt = SaveAndLoad(IntArray);
	TestTrue(TEXT("Empty int array after save and load"), LoadedInt.GetValueAsIntTArray().IsEmpty());
	TestEqual(TEXT("Empty int array count after save and load"), LoadedInt.Count, 0);

	FTouchEngineDynamicVariableStruct DoubleArray = MakeVar(EVarType::Double, true, 2);
	DoubleArray.SetValue(TArray<double>{1.0, 2.0});
	DoubleArray.SetValue(TArray<double>{});
	TestTrue(TEXT("Empty double array has no values"), DoubleArray.GetValueAsDoubleTArray().IsEmpty());
	TestEqual(TEXT("Empty double array count"), DoubleArray.Count, 0);
	TestTrue(TEXT("Empty double array after save and load"), SaveAndLoad(DoubleArray).GetValueAsDoubleTArray().IsEmpty());

	FTouchEngineDynamicVariableStruct FloatArray = MakeVar(EVarType::Float, true, 2);
	FloatArray.SetValue(TArray<float>{1.f, 2.f});
	FloatArray.SetValue(TArray<float>{});
	TestTrue(TEXT("Empty float array has no values"), FloatArray.GetValueAsFloatTArray().IsEmpty());
	TestEqual(TEXT("Empty float array count"), FloatArray.Count, 0);

	FTouchEngineDynamicVariableStruct DAT = MakeVar(EVarType::String, true, 1);
	DAT.SetValueAsDAT({TEXT("a")}, 1, 1);
	DAT.SetValue(TArray<FString>{});
	TestTrue(TEXT("Empty DAT has no cells"), DAT.GetValueAsStringArray().IsEmpty());
	TestEqual(TEXT("Empty DAT count"), DAT.Count, 0);

	// Two empty arrays are identical
	FTouchEngineDynamicVariableStruct OtherEmpty = MakeVar(EVarType::Int, true, 0);
	TestTrue(TEXT("Empty int arrays are identical"), IntArray.Identical(&OtherEmpty, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarCopyOtherTypeTest, "TouchEngine.DynamicVariable.CopyOtherType", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarCopyOtherTypeTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// Assigning a variable of another type frees the old value as its own type before taking the new one
	FTouchEngineDynamicVariableStruct DoubleArray = MakeVar(EVarType::Double, true, 3);
	DoubleArray.SetValue(TArray<double>{1.0, 2.0, 3.0});

	FTouchEngineDynamicVariableStruct Target = MakeVar(EVarType::String, true, 1);
	Target.SetValueAsDAT({TEXT("a"), TEXT("b")}, 2, 1);
	Target = DoubleArray;
	TestTrue(TEXT("DAT replaced by a double array: type"), Target.VarType == EVarType::Double);
	TestEqual(TEXT("DAT replaced by a double array: value"), Target.GetValueAsDoubleTArray(), TArray<double>{1.0, 2.0, 3.0});
	TestEqual(TEXT("DAT replaced by a double array: count"), Target.Count, 3);
	TestTrue(TEXT("DAT replaced by a double array: no cells left"), Target.GetValueAsStringArray().IsEmpty());

	FTouchEngineDynamicVariableStruct String = MakeVar(EVarType::String, false, 1);
	String.SetValue(FString(TEXT("text")));
	Target = String;
	TestTrue(TEXT("Double array replaced by a string: type"), Target.VarType == EVarType::String);
	TestFalse(TEXT("Double array replaced by a string: not an array"), Target.bIsArray);
	TestEqual(TEXT("Double array replaced by a string: value"), Target.GetValueAsString(), FString(TEXT("text")));
	TestTrue(TEXT("Double array replaced by a string: no doubles left"), Target.GetValueAsDoubleTArray().IsEmpty());

	FTouchEngineDynamicVariableStruct CHOP = MakeVar(EVarType::CHOP, true, 1);
	const FTouchEngineCHOP CHOPValue = MakeCHOP({TEXT("c")}, {{1.f, 2.f}});
	CHOP.SetValue(CHOPValue);
	Target = CHOP;
	TestTrue(TEXT("String replaced by a CHOP"), Target.GetValueAsCHOP() == CHOPValue);

	// SetValue(Other) only copies between variables of the same type and shape
	FTouchEngineDynamicVariableStruct Int = MakeVar(EVarType::Int, false, 1);
	Int.SetValue(4);
	Int.SetValue(&String);
	TestEqual(TEXT("SetValue from a variable of another type is ignored"), Int.GetValueAsInt(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarSelfAssignTest, "TouchEngine.DynamicVariable.SelfAssignment", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarSelfAssignTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	FTouchEngineDynamicVariableStruct DoubleArray = MakeVar(EVarType::Double, true, 3);
	DoubleArray.SetValue(TArray<double>{1.0, 2.0, 3.0});
	// Through a reference, so the compiler does not see a self-assignment
	const FTouchEngineDynamicVariableStruct& Alias = DoubleArray;
	DoubleArray = Alias;
	TestEqual(TEXT("Self-assignment keeps the value"), DoubleArray.GetValueAsDoubleTArray(), TArray<double>{1.0, 2.0, 3.0});
	DoubleArray.SetValue(&Alias);
	TestEqual(TEXT("SetValue from itself keeps the value"), DoubleArray.GetValueAsDoubleTArray(), TArray<double>{1.0, 2.0, 3.0});

	FTouchEngineDynamicVariableStruct DAT = MakeVar(EVarType::String, true, 1);
	DAT.SetValueAsDAT({TEXT("a"), TEXT("b")}, 1, 2);
	const FTouchEngineDynamicVariableStruct& DATAlias = DAT;
	DAT = DATAlias;
	TestEqual(TEXT("Self-assignment keeps the DAT cells"), DAT.GetValueAsStringArray(), TArray<FString>{TEXT("a"), TEXT("b")});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarCHOPNamesTest, "TouchEngine.DynamicVariable.CHOPEmptyNames", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarCHOPNamesTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// Channels without names are valid, and keep their empty names through save, load and copy
	const FTouchEngineCHOP Unnamed = MakeCHOP({}, {{1.f, 2.f}, {3.f, 4.f}});
	FTouchEngineDynamicVariableStruct Var = MakeVar(EVarType::CHOP, true, 1);
	Var.SetValue(Unnamed);
	TestEqual(TEXT("Unnamed CHOP channel count"), Var.Count, 2);
	TestTrue(TEXT("Unnamed CHOP value"), Var.GetValueAsCHOP() == Unnamed);
	TestTrue(TEXT("Unnamed CHOP after save and load"), SaveAndLoad(Var).GetValueAsCHOP() == Unnamed);
	TestTrue(TEXT("Unnamed CHOP after copy"), FTouchEngineDynamicVariableStruct(Var).GetValueAsCHOP() == Unnamed);

	// Some channels named, some not
	const FTouchEngineCHOP PartlyNamed = MakeCHOP({TEXT("tx")}, {{1.f}, {2.f}});
	Var.SetValue(PartlyNamed);
	const FTouchEngineCHOP Stored = Var.GetValueAsCHOP();
	TestTrue(TEXT("Partly named CHOP value"), Stored == PartlyNamed);
	if (TestEqual(TEXT("Partly named CHOP channel count"), Stored.Channels.Num(), 2))
	{
		TestEqual(TEXT("Named channel"), Stored.Channels[0].Name, FString(TEXT("tx")));
		TestTrue(TEXT("Unnamed channel"), Stored.Channels[1].Name.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarIdenticalTest, "TouchEngine.DynamicVariable.Identical", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarIdenticalTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// Variables that were never set have no value. Comparing them must not read through a null pointer
	FTouchEngineDynamicVariableStruct UnsetA = MakeVar(EVarType::Double, false, 1);
	FTouchEngineDynamicVariableStruct UnsetB = MakeVar(EVarType::Double, false, 1);
	TestTrue(TEXT("Two unset doubles are identical"), UnsetA.Identical(&UnsetB, 0));
	UnsetB.SetValue(2.0);
	TestFalse(TEXT("Unset and set doubles differ"), UnsetA.Identical(&UnsetB, 0));
	TestFalse(TEXT("Nothing to compare with"), UnsetA.Identical(nullptr, 0));

	FTouchEngineDynamicVariableStruct UnsetString = MakeVar(EVarType::String, false, 1);
	FTouchEngineDynamicVariableStruct UnsetString2 = MakeVar(EVarType::String, false, 1);
	TestTrue(TEXT("Two unset strings are identical"), UnsetString.Identical(&UnsetString2, 0));
	FTouchEngineDynamicVariableStruct UnsetCHOP = MakeVar(EVarType::CHOP, true, 0);
	FTouchEngineDynamicVariableStruct UnsetCHOP2 = MakeVar(EVarType::CHOP, true, 0);
	TestTrue(TEXT("Two unset CHOPs are identical"), UnsetCHOP.Identical(&UnsetCHOP2, 0));

	// Float arrays are compared in full, not only their first value
	FTouchEngineDynamicVariableStruct FloatsA = MakeVar(EVarType::Float, true, 3);
	FTouchEngineDynamicVariableStruct FloatsB = MakeVar(EVarType::Float, true, 3);
	FloatsA.SetValue(TArray<float>{1.f, 2.f, 3.f});
	FloatsB.SetValue(TArray<float>{1.f, 2.f, 3.f});
	TestTrue(TEXT("Same float arrays are identical"), FloatsA.Identical(&FloatsB, 0));
	FloatsB.SetValue(TArray<float>{1.f, 2.f, 4.f});
	TestFalse(TEXT("Float arrays that differ in the last value"), FloatsA.Identical(&FloatsB, 0));
	FloatsB.SetValue(TArray<float>{1.f, 2.f});
	TestFalse(TEXT("Float arrays of different lengths"), FloatsA.Identical(&FloatsB, 0));

	// Same value, different type
	FTouchEngineDynamicVariableStruct Int = MakeVar(EVarType::Int, false, 1);
	FTouchEngineDynamicVariableStruct Double = MakeVar(EVarType::Double, false, 1);
	Int.SetValue(1);
	Double.SetValue(1.0);
	TestFalse(TEXT("An int and a double differ"), Int.Identical(&Double, 0));

	// DATs with the same cells but another shape differ
	FTouchEngineDynamicVariableStruct Column = MakeVar(EVarType::String, true, 1);
	FTouchEngineDynamicVariableStruct Row = MakeVar(EVarType::String, true, 1);
	Column.SetValueAsDAT({TEXT("a"), TEXT("b")}, 2, 1);
	Row.SetValueAsDAT({TEXT("a"), TEXT("b")}, 1, 2);
	TestFalse(TEXT("DATs of different shapes differ"), Column.Identical(&Row, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarContainerIdenticalTest, "TouchEngine.DynamicVariable.ContainerIdentical", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarContainerIdenticalTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	FTouchEngineDynamicVariableStruct Input = MakeVar(EVarType::Double, false, 1);
	Input.SetValue(1.0);
	FTouchEngineDynamicVariableStruct Output = MakeVar(EVarType::Double, false, 1, EVarScope::Output);
	Output.VarName = TEXT("o/out");
	Output.VarIdentifier = TEXT("/out");

	FTouchEngineDynamicVariableContainer A;
	FTouchEngineDynamicVariableContainer B;
	A.DynVars_Input.Add(Input);
	B.DynVars_Input.Add(Input);
	Output.SetValue(5.0);
	A.DynVars_Output.Add(Output);
	Output.SetValue(6.0);
	B.DynVars_Output.Add(Output);
	// Outputs change on every cook, so a running component must still match its Blueprint default
	TestTrue(TEXT("Containers that differ only in outputs are identical"), A.Identical(&B, 0));

	// Inputs are matched by identifier, not by position
	FTouchEngineDynamicVariableStruct Second = MakeVar(EVarType::Int, false, 1);
	Second.VarName = TEXT("i/second");
	Second.VarIdentifier = TEXT("/second");
	Second.SetValue(3);
	A.DynVars_Input.Add(Second);
	B.DynVars_Input.Insert(Second, 0);
	TestTrue(TEXT("Inputs in another order are identical"), A.Identical(&B, 0));

	B.DynVars_Input[1].SetValue(2.0);
	TestFalse(TEXT("A changed input makes the containers differ"), A.Identical(&B, 0));

	B.DynVars_Input.RemoveAt(1);
	TestFalse(TEXT("A missing input makes the containers differ"), A.Identical(&B, 0));

	// The parser adds groups to the inputs. They hold no value and must not make containers differ
	FTouchEngineDynamicVariableStruct Group = MakeVar(EVarType::Group, false, 0);
	Group.VarName = TEXT("i/Inputs");
	Group.VarIdentifier = TEXT("/Inputs");
	FTouchEngineDynamicVariableContainer C;
	FTouchEngineDynamicVariableContainer D;
	C.DynVars_Input = {Group, Input};
	D.DynVars_Input = {Group, Input};
	TestTrue(TEXT("Containers with a group are identical"), C.Identical(&D, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarColorTest, "TouchEngine.DynamicVariable.Color", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarColorTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// An RGB parameter keeps 3 values when set from a color
	FTouchEngineDynamicVariableStruct RGB = MakeVar(EVarType::Double, true, 3);
	RGB.VarIntent = EVarIntent::Color;
	RGB.SetValue(FLinearColor(0.25f, 0.5f, 0.75f, 1.f));
	TestEqual(TEXT("RGB color count"), RGB.Count, 3);
	TestEqual(TEXT("RGB color values"), RGB.GetValueAsDoubleTArray(), TArray<double>{0.25, 0.5, 0.75});

	// Older versions saved an RGB color with 4 values: loading the tox keeps the color and drops the alpha
	FTouchEngineDynamicVariableStruct Saved = MakeVar(EVarType::Double, true, 4);
	Saved.VarName = TEXT("p/Color");
	Saved.VarIntent = EVarIntent::Color;
	Saved.SetValue(TArray<double>{0.1, 0.2, 0.3, 1.0});
	FTouchEngineDynamicVariableStruct Declared = MakeVar(EVarType::Double, true, 3);
	Declared.VarName = TEXT("p/Color");
	Declared.VarIntent = EVarIntent::Color;
	Declared.SetValue(TArray<double>{1.0, 1.0, 1.0});

	FTouchEngineDynamicVariableContainer Container;
	Container.DynVars_Input.Add(Saved);
	Container.ToxParametersLoaded({Declared}, {});
	if (TestEqual(TEXT("One input after loading"), Container.DynVars_Input.Num(), 1))
	{
		TestEqual(TEXT("Legacy RGBA color kept as RGB"), Container.DynVars_Input[0].GetValueAsDoubleTArray(), TArray<double>{0.1, 0.2, 0.3});
		TestEqual(TEXT("Legacy RGBA color count"), Container.DynVars_Input[0].Count, 3);
	}

	// Other number arrays whose size changed take the new default
	FTouchEngineDynamicVariableStruct SavedVector = MakeVar(EVarType::Double, true, 2);
	SavedVector.VarName = TEXT("p/Size");
	SavedVector.SetValue(TArray<double>{5.0, 6.0});
	FTouchEngineDynamicVariableStruct DeclaredVector = MakeVar(EVarType::Double, true, 3);
	DeclaredVector.VarName = TEXT("p/Size");
	DeclaredVector.SetValue(TArray<double>{1.0, 2.0, 3.0});
	FTouchEngineDynamicVariableContainer VectorContainer;
	VectorContainer.DynVars_Input.Add(SavedVector);
	VectorContainer.ToxParametersLoaded({DeclaredVector}, {});
	if (TestEqual(TEXT("One vector input after loading"), VectorContainer.DynVars_Input.Num(), 1))
	{
		TestEqual(TEXT("Resized vector takes the new default"), VectorContainer.DynVars_Input[0].GetValueAsDoubleTArray(), TArray<double>{1.0, 2.0, 3.0});
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarDATPasteTest, "TouchEngine.DynamicVariable.DATPaste", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarDATPasteTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// Copy and paste (and duplicating a component) export the cells only: a target with the same number of cells keeps its shape
	const TArray<FString> Cells{TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d"), TEXT("e"), TEXT("f")};
	FTouchEngineDynamicVariableStruct Source = MakeVar(EVarType::String, true, 1);
	Source.SetValueAsDAT(Cells, 3, 2);
	FTouchEngineDynamicVariableStruct Duplicate = Source;
	TestNotNull(TEXT("DAT import succeeds"), Duplicate.ImportValue(*Source.ExportValue()));
	TestEqual(TEXT("Pasted DAT cells"), Duplicate.GetValueAsStringArray(), Cells);
	const UTouchEngineDAT* DAT = Duplicate.GetValueAsDAT();
	if (TestNotNull(TEXT("Pasted DAT object"), DAT))
	{
		TestEqual(TEXT("Pasted DAT rows"), DAT->NumRows, 3);
		TestEqual(TEXT("Pasted DAT columns"), DAT->NumColumns, 2);
	}

	// Without a matching value, the cells are read as a single column
	FTouchEngineDynamicVariableStruct Empty = MakeVar(EVarType::String, true, 1);
	TestNotNull(TEXT("DAT import into an empty variable succeeds"), Empty.ImportValue(*Source.ExportValue()));
	TestEqual(TEXT("DAT pasted into an empty variable"), Empty.GetValueAsStringArray(), Cells);
	TestEqual(TEXT("DAT pasted into an empty variable has one column"), Empty.Count, 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarPulseTest, "TouchEngine.DynamicVariable.Pulse", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarPulseTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// A pulse is an event: saving or copying it must not make it fire again later
	FTouchEngineDynamicVariableStruct Pulse = MakeVar(EVarType::Bool, false, 1, EVarScope::Parameter);
	Pulse.VarIntent = EVarIntent::Pulse;
	Pulse.SetValue(true);
	TestTrue(TEXT("Pulse value"), Pulse.GetValueAsBool());
	TestFalse(TEXT("Pulse after save and load"), SaveAndLoad(Pulse).GetValueAsBool());

	FTouchEngineDynamicVariableStruct Pasted = MakeVar(EVarType::Bool, false, 1, EVarScope::Parameter);
	TestNotNull(TEXT("Pulse import succeeds"), Pasted.ImportValue(*Pulse.ExportValue()));
	TestFalse(TEXT("Pulse after copy and paste"), Pasted.GetValueAsBool());

	FTouchEngineDynamicVariableStruct Momentary = MakeVar(EVarType::Bool, false, 1, EVarScope::Parameter);
	Momentary.VarIntent = EVarIntent::Momentary;
	Momentary.SetValue(true);
	TestTrue(TEXT("Momentary after save and load"), SaveAndLoad(Momentary).GetValueAsBool());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarBoolDefaultTest, "TouchEngine.DynamicVariable.BoolDefault", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarBoolDefaultTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	FTouchEngineDynamicVariableStruct Bool = MakeVar(EVarType::Bool, false, 1, EVarScope::Parameter);
	Bool.SetValue(false);
	TestFalse(TEXT("Nothing to reset to without a default"), Bool.CanResetToDefault());
	Bool.DefaultValue = true;
	TestTrue(TEXT("Can reset when the value differs"), Bool.CanResetToDefault());
	Bool.ResetToDefault();
	TestTrue(TEXT("Value after the reset"), Bool.GetValueAsBool());
	TestFalse(TEXT("Nothing to reset when the value is the default"), Bool.CanResetToDefault());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarSendEmptyTest, "TouchEngine.DynamicVariable.SendEmptyValue", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarSendEmptyTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// The cook works on copies: they must remember that an empty DAT or CHOP was given on purpose
	FTouchEngineDynamicVariableStruct DAT = MakeVar(EVarType::String, true, 0);
	TestFalse(TEXT("Not set by default"), DAT.bSendEmptyValue);
	DAT.bSendEmptyValue = true;
	TestTrue(TEXT("Kept by a copy"), FTouchEngineDynamicVariableStruct(DAT).bSendEmptyValue);
	FTouchEngineDynamicVariableStruct Target = MakeVar(EVarType::String, true, 0);
	Target.SetValue(&DAT);
	TestTrue(TEXT("Kept by SetValue from another variable"), Target.bSendEmptyValue);
	TestFalse(TEXT("Not saved"), SaveAndLoad(DAT).bSendEmptyValue);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarDATIndicesTest, "TouchEngine.DynamicVariable.DATIndices", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarDATIndicesTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	FTouchEngineDynamicVariableStruct Var = MakeVar(EVarType::String, true, 1);
	Var.SetValueAsDAT({TEXT("name"), TEXT("score"), TEXT("ann"), TEXT("12")}, 2, 2);
	UTouchEngineDAT* DAT = Var.GetValueAsDAT();
	if (!TestNotNull(TEXT("DAT object"), DAT))
	{
		return true;
	}
	TestEqual(TEXT("Cell"), DAT->GetCell(1, 1), FString(TEXT("12")));
	TestEqual(TEXT("Cell by name"), DAT->GetCellByName(TEXT("score"), TEXT("ann")), FString(TEXT("12")));
	// Blueprints can pass any index: outside of the table there is nothing to return
	for (const int32 Outside : {-1, 2})
	{
		TestTrue(FString::Printf(TEXT("Row %d"), Outside), DAT->GetRow(Outside).IsEmpty());
		TestTrue(FString::Printf(TEXT("Column %d"), Outside), DAT->GetColumn(Outside).IsEmpty());
		TestTrue(FString::Printf(TEXT("Cell in column %d"), Outside), DAT->GetCell(Outside, 0).IsEmpty());
		TestTrue(FString::Printf(TEXT("Cell in row %d"), Outside), DAT->GetCell(0, Outside).IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchEngineDynVarSameVariablesTest, "TouchEngine.DynamicVariable.SameVariables", UE::TouchEngine::Tests::TestFlags)
bool FTouchEngineDynVarSameVariablesTest::RunTest(const FString& Parameters)
{
	using namespace UE::TouchEngine::Tests;

	// The variables of a component are compared with the ones of the loaded file, whatever their values
	FTouchEngineDynamicVariableStruct Loaded = MakeVar(EVarType::Double, false, 1);
	FTouchEngineDynamicVariableStruct Current = Loaded;
	Current.SetValue(3.0);
	FTouchEngineDynamicVariableContainer Container;
	Container.DynVars_Input.Add(Current);
	TestTrue(TEXT("Same variable, other value"), Container.HasSameVariables({Loaded}, {}));
	TestFalse(TEXT("Variable removed"), Container.HasSameVariables({}, {}));
	TestFalse(TEXT("Output added"), Container.HasSameVariables({Loaded}, {MakeVar(EVarType::Double, false, 1, EVarScope::Output)}));
	TestFalse(TEXT("Type changed"), Container.HasSameVariables({MakeVar(EVarType::Int, false, 1)}, {}));

	// The blocks of a sequence all have the same name: each variable gets the data of the one with its identifier
	auto MakeBlock = [](const TCHAR* Identifier, const TCHAR* Parent)
	{
		FTouchEngineDynamicVariableStruct Block = MakeVar(EVarType::Double, false, 1, EVarScope::Parameter);
		Block.VarName = TEXT("p/");
		Block.VarIdentifier = Identifier;
		Block.ParentIdentifier = Parent;
		return Block;
	};
	FTouchEngineDynamicVariableContainer Sequence;
	Sequence.DynVars_Input = {MakeBlock(TEXT("block0"), TEXT("")), MakeBlock(TEXT("block1"), TEXT(""))};
	Sequence.EnsureMetadataIsSet({MakeBlock(TEXT("block0"), TEXT("first")), MakeBlock(TEXT("block1"), TEXT("second"))}, {});
	TestEqual(TEXT("Parent of the first block"), Sequence.DynVars_Input[0].ParentIdentifier, FString(TEXT("first")));
	TestEqual(TEXT("Parent of the second block"), Sequence.DynVars_Input[1].ParentIdentifier, FString(TEXT("second")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
