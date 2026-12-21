# How to work with DATs

DAT support is more limited than CHOP support.

## Send data to a DAT input

Pass an array of strings to **Set TouchEngine Input**. TouchEngine receives it as a table with a single column, one row per string.

## Read a DAT output

**Get TouchEngine Output** returns a DAT object. Read it with these nodes:

- **Get Cell**: returns the cell at the given column and row.
- **Get Cell by Name**: like **Get Cell**, but finds the row and the column by the text in their first cell.
- **Get Row**: returns a row, as an array of strings.
- **Get Row by Name**: like **Get Row**, but finds the row by the text in its first cell.
- **Get Column**: returns a column, as an array of strings.
- **Get Column by Name**: like **Get Column**, but finds the column by the text in its first cell.

The DAT sample in the [samples project](https://github.com/TouchDesigner/TouchEngine-UE-Samples/) reads a table cell by cell to display a leaderboard.
