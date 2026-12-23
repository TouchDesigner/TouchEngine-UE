# Files for the integration tests

Used by the tests in [TouchEngineIntegrationTests.cpp](../TouchEngineIntegrationTests.cpp). You can open and edit them in TouchDesigner 2025.33550 or newer. If you change a name or a saved value, update the tests too.

## TouchEngineTest.tox

| Operator | What it does |
|---|---|
| `in_chop` → `out_chop` | Sends the CHOP back unchanged. Until Unreal sends one: the channels `a`, `b` and `c`. |
| `in_dat` → `out_dat` | Sends the DAT back unchanged. Until Unreal sends one: a table with 3 rows and 2 columns. |
| `in_top` → `out_top` | Sends the texture back unchanged. Until Unreal sends one: a plain color, 64x64 pixels. |
| `out_text` | A Text DAT, which isn't a table. |
| `out_wait` | A CHOP that makes each cook last at least as long as the parameter **Delay**, and gives its value. |

The parameters are saved with other values than their defaults, because a component has to start from the saved ones.

| Page | Parameter | Default value | Saved value |
|---|---|---|---|
| Values | Float | 1.25 | 2.5 |
| Values | Int | 0 | 1 |
| Values | Toggle | On | Off |
| Values | Menu | First | Third |
| Values | Str | Empty | 日本 |
| Values | Strmenu | Empty | été, the first entry of the menu |
| Values | Rgb | 1, 0.1, 0.03 | 0.5, 0.1, 0.03 |
| Values | Rgba, Xyz, Xyzw | 0 | Same as the default |
| Values | Pulse | | |
| Timing | Delay | 0 seconds | Same as the default |

## TouchEngineTestOther.tox

Another file to switch to. It has the parameter **Other**, which is 0.5, and the output `out_other`, which gives its value.
