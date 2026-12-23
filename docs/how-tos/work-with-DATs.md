# How to work with DATs

DAT support is more limited than CHOP support.

## Send data to a DAT input

Pass an array of strings to **Set TouchEngine Input**. TouchEngine receives it as a table with a single column, one row per string. A single string becomes a table with one cell.

Until an array is sent, the In DAT keeps its own content, like an In DAT that isn't connected in TouchDesigner. To clear the input on purpose, pass an empty array.

## Read a DAT output

**Get TouchEngine Output** returns a DAT object. A table keeps its rows and columns. A Text DAT arrives as a table with one cell, which holds the whole text. An empty DAT arrives as a DAT object with 0 rows and 0 columns.

The **Value** pin has to be connected to a **TouchEngine DAT** variable or to one of the nodes below. It can't be connected to an array of strings: use **Get Column** or **Get Row** to get one.

Read the DAT object with these nodes:

- **Get Cell**: returns the cell at the given column and row.
- **Get Cell by Name**: like **Get Cell**, but finds the row and the column by the text in their first cell.
- **Get Row**: returns a row, as an array of strings.
- **Get Row by Name**: like **Get Row**, but finds the row by the text in its first cell.
- **Get Column**: returns a column, as an array of strings.
- **Get Column by Name**: like **Get Column**, but finds the column by the text in its first cell.

The DAT sample in the [samples project](https://github.com/TouchDesigner/TouchEngine-UE-Samples/) reads a table cell by cell to display a leaderboard.
