# How to work with parameters

The custom parameters of the loaded `.tox` appear in the Details panel, under **Component Settings > Parameters**. A change made there is sent to TouchEngine when the `.tox` is running, in Play mode or in the editor with **Allow Running in Editor**.

In Blueprints, use **Set TouchEngine Parameter** and **Get TouchEngine Parameter**, with the parameter name as identifier. The input and output nodes can also reach a parameter when its name starts with `p/`, but this is [deprecated](../main-features.md#reading-and-writing-values).

## Starting values

A new component starts with the values saved in the `.tox`, which can differ from the default values of the parameters. After that, the component keeps its own values: they are saved in the level or Blueprint, and sent to TouchEngine each time the `.tox` loads. The reset arrow in the Details panel goes back to the parameter's default value in TouchDesigner.

## Supported parameter types

| TouchDesigner type | In Unreal |
|---|---|
| Float, Int (one value) | Float, Integer |
| Float, Int (several values) | Arrays of floats or integers |
| Xy, Xyz, Xyzw, Uv, Uvw, Wh | Vectors (Vector 2D, Vector, Vector 4) or arrays of floats |
| Rgb, Rgba | Linear Color or Color, or arrays of floats. The Details panel shows a color picker. |
| Toggle | Boolean |
| Momentary | Boolean: it stays on while it is true, set it back to false to release it |
| Pulse | Boolean: set it to true to pulse. The Details panel shows a button, enabled while the `.tox` is running. A pulse is never saved with the level. |
| Menu | Integer: the index of the menu item |
| Str, Strmenu, File, Folder | String |

Other parameter types are not supported, or are not useful in Unreal. For example, parameters that refer to an operator don't work, because Unreal has no operators: use an In TOP, In CHOP or In DAT instead.

A parameter with several values must be set with the same number of values. A color is the exception: its alpha is ignored by a parameter with 3 values.

## Sliders and number fields

Number parameters with one value show a slider when TouchDesigner defines both a UI minimum and a UI maximum for them. Otherwise they show a plain number field. Parameters with several values always have sliders, which go from 0 to 1 when TouchDesigner gives no UI range. Colors use a color picker.

- **While you drag a slider**, the value is sent to TouchEngine live.
- **When you release the mouse**, the change is recorded for undo and the actor's construction script runs. Doing this only on release prevents frame drops while you drag.

> ⚠️ Set the range and the clamp of your parameters in TouchDesigner. The range only sets the ends of the slider: only an enabled clamp limits the value. Without one, very small or very large values can be sent to TouchEngine.
