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
#include "TouchEngine/TETable.h"
#include "TouchEngine/TouchObject.h"
#include "TouchVariables.generated.h"

class UTexture2D;

/** One channel of a CHOP: a name and a list of samples */
USTRUCT(BlueprintType, DisplayName = "TouchEngine CHOP Channel")
struct TOUCHENGINE_API FTouchEngineCHOPChannel
{
	GENERATED_BODY()

	/** The samples of the channel. All the channels of a CHOP must have the same number of samples. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TouchEngine")
	TArray<float> Values;
	/** The name of the channel */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TouchEngine")
	FString Name;

	FString ToString() const;

	bool operator==(const FTouchEngineCHOPChannel& Other) const;
	bool operator!=(const FTouchEngineCHOPChannel& Other) const;
};

/**
 * The value of a CHOP input or output: a list of channels that all have the same number of samples.
 * Read one with Get TouchEngine Output, and send one with Set TouchEngine Input.
 */
USTRUCT(BlueprintType, DisplayName = "TouchEngine CHOP")
struct TOUCHENGINE_API FTouchEngineCHOP
{
	GENERATED_BODY()

	/** The channels, in the order they have in TouchDesigner */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TouchEngine")
	TArray<FTouchEngineCHOPChannel> Channels;

	void Clear();

	/** Returns the combined values of each Channel. If the FTouchEngineCHOP is not valid, returns false and an empty array. */
	bool GetCombinedValues(TArray<float>& OutValues) const;
	/** Returns the name of each Channel. Does not check if the FTouchEngineCHOP is Valid. */
	TArray<FString> GetChannelNames() const;
	/** Returns the first Channel with the name matching InChannelName. Returns true if found, otherwise false. */
	bool GetChannelByName(const FString& InChannelName, FTouchEngineCHOPChannel& OutChannel);

	/** Returns the number of Channels in the FTouchEngineCHOP, equivalent of breaking the FTouchEngineCHOP structure and getting the length of the Channels array.	*/
	int32 GetNumChannels() const;
	/**
	 * Returns the number of Samples in the FTouchEngineCHOP, equivalent of breaking the FTouchEngineCHOP structure, getting the first Channel and getting the length of the Values array.
	 * It is only guaranteed to be the same for each Channel if the FTouchEngineCHOP is valid.
	 */
	int32 GetNumSamples() const;

	FString ToString() const;

	/**
	 * Check if the FTouchEngineCHOP is valid. An FTouchEngineCHOP is valid when all channels have the same number of samples. An FTouchEngineCHOP with no channels or with only empty channels is valid.
	 */
	bool IsValid() const;

	void SetChannelNames(const TArray<FString>& InChannelNames);

	bool operator==(const FTouchEngineCHOP& Other) const;
	bool operator!=(const FTouchEngineCHOP& Other) const;

	static FTouchEngineCHOP FromChannels(float** FullChannel, int InChannelCount, int InChannelCapacity, const TArray<FString>& InChannelNames);
	
	bool Serialize(FArchive& Ar);
};

/** One row or one column of a TouchEngine DAT Data */
USTRUCT(BlueprintType, DisplayName = "TouchEngine DAT Line")
struct TOUCHENGINE_API FTouchEngineDATLine
{
	GENERATED_BODY()

	/** The cells of the row or column */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TouchEngine")
	TArray<FString> LineData;

	FString ToString() const;

	bool operator==(const FTouchEngineDATLine& Other) const;
	bool operator!=(const FTouchEngineDATLine& Other) const;
};

/** A table of text. The TouchEngine nodes do not use it: Get TouchEngine Output returns a DAT as a TouchEngine DAT object, and Set TouchEngine Input takes a string or a string array. */
USTRUCT(BlueprintType, DisplayName = "TouchEngine DAT Data")
struct TOUCHENGINE_API FTouchEngineDATData
{
	GENERATED_BODY()

	/** If true, Data is an array of rows. Otherwise, it is an array of columns. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TouchEngine")
	bool bIsRowMajor = false;

	/** The rows or the columns of the table, depending on Is Row Major */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TouchEngine")
	TArray<FTouchEngineDATLine> Data;


	TArray<FString> GetCombinedValues() const;
	
	int32 GetNumColumns() const;
	int32 GetNumRows() const;

	// bool GetRow(int32 Row, TArray<FString>& OutRowData) const;
	// bool GetRowByName(const FString& RowName, TArray<FString>& OutRowData) const;
	// bool GetColumn(int32 Column, TArray<FString>& OutColumnData) const;
	// bool GetColumnByName(const FString& ColumnName, TArray<FString>& OutColumnData) const;
	// bool GetCell(int32 Column, int32 Row, FString& OutCellValue) const;
	// bool GetCellByName(const FString& ColumnName, const FString& RowName, FString& OutCellValue) const;
	//
	// bool SetRow(int32 Row, const TArray<FString>& InRowData);
	// bool SetRowByName(const FString& RowName, const TArray<FString>& InRowData);
	// bool SetColumn(int32 Column, const TArray<FString>& InColumnData);
	// bool SetColumnByName(const FString& ColumnName, const TArray<FString>& InColumnData);
	// bool SetCell(int32 Column, int32 Row, const FString& InCellValue);
	// bool SetCellByName(const FString& ColumnName, const FString& RowName, const FString& InCellValue);
	//
	// // Add a Row and returns the index of the new Row
	// int32 AddRow(TArray<FString> InData);
	// // Add a Column and returns the index of the new Column
	// int32 AddColumn(TArray<FString> InData);


	FString ToString() const;

	/**
	 *  An FTouchEngineDATData is valid when there is at least one value, all Rows have the same number of values, and all Columns have the same number of values.
	 */
	bool IsValid() const;

	bool operator==(const FTouchEngineDATData& Other) const;
	bool operator!=(const FTouchEngineDATData& Other) const;

	// static FTouchEngineDATData FromData(const TArray<FString>& AppendedArray, int32 RowCount, int32 ColumnCount);
};

struct FTouchDATFull
{
	TouchObject<TETable> TableData;
	TArray<FString> RowNames;
	TArray<FString> ColumnNames;
};
