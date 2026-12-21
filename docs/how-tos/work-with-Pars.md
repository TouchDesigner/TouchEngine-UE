# How to work with parameters

The custom parameters of the loaded `.tox` appear in the Details panel, under **Component Settings > Parameters**. A change made there is sent to TouchEngine when the `.tox` is running, in Play mode or in the editor with **Allow Running in Editor**.

In Blueprints, use **Set TouchEngine Parameter** and **Get TouchEngine Parameter**, with the parameter name as identifier.

## Supported parameter types

| TouchDesigner type | In Unreal |
|---|---|
| Float, Int (one value) | Float, Integer |
| Float, Int (several values) | Arrays of floats or integers |
| Xy, Xyz, Xyzw, Uv, Uvw, Wh | Vectors (Vector 2D, Vector, Vector 4) or arrays of floats |
| Rgb, Rgba | Linear Color or Color, or arrays of floats. The Details panel shows a color picker. |
| Toggle | Boolean |
| Pulse | Boolean: set it to true to pulse |
| Menu | Integer: the index of the menu item |
| Str, Strmenu, File, Folder | String |

Other parameter types are not supported, or are not useful in Unreal.

## Sliders and number fields

Number parameters show a slider when TouchDesigner defines both a UI minimum and a UI maximum for them. Otherwise they show a plain number field.

- **While you drag a slider**, the value is sent to TouchEngine live.
- **When you release the mouse**, the change is recorded for undo and the actor's construction script runs. Doing this only on release prevents frame drops while you drag.

> ⚠️ Set the range and clamp values of your parameters in TouchDesigner. Without them, very small or very large values can be passed between Unreal and TouchEngine.
