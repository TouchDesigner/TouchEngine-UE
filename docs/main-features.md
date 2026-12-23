# Main Features

## Details Panel

![The TouchEngine Component in the Details panel](assets/main-features/touchengine_component_panel.png?raw=true)

The Details panel is where you set up the TouchEngine Component.

| Setting | Default | What it does |
|---|---|---|
| Tox Asset | | The Tox Asset to load, which points to a `.tox` file. See [Getting Started](getting-started.md#2-save-your-component-as-a-tox-and-import-it). |
| Reload Tox | | Button. Reloads the `.tox`, for example after you saved a new version from TouchDesigner or changed its parameters, inputs or outputs. To reload it for every component that uses it, right-click its Tox Asset in the Content Browser and choose **Reimport**. |
| Allow Running in Editor | Off | Loads the `.tox` in the editor, without pressing Play. In Blueprints, use the component's own **Begin Play** and **End Play** events in this case. See [How to use the plugin in editor mode](how-tos/work-in-editor.md). |
| Load On Begin Play | On | In Play In Editor and in packaged builds, starts TouchEngine and loads the `.tox` when play begins. Turn it off to load it yourself with **Start TouchEngine** or **Load Tox**. |
| Cook Mode | Independent | How TouchEngine's time follows Unreal's, and whether Unreal waits for each cook. TouchEngine's time changes the next time the `.tox` loads; whether Unreal waits changes right away. Reload the `.tox` after changing the mode. See [Sync Modes](sync-modes.md). |
| TE Frame Rate | 60 | The frame rate at which the TouchEngine process runs. A change applies the next time the `.tox` loads. |
| Input Buffer Limit | 10 | In Independent and Delayed Synchronized modes, how many cooks can wait while another one is being processed. See [Sync Modes](sync-modes.md#input-buffer-limit). |
| Component Settings | | The parameters, inputs and outputs of the loaded `.tox`, created when it loads. A new component starts with the values saved in the `.tox`. Parameters are read and written with **Get / Set TouchEngine Parameter**. Inputs are read and written with **Get / Set TouchEngine Input**, and outputs are read with **Get TouchEngine Output**. Changes made here can be undone with **Ctrl+Z**. |

**Advanced settings** (expand the section to see them):

| Setting | Default | What it does |
|---|---|---|
| Pause On End Frame | Off | Pauses the editor each time a frame has been processed. For debugging only; it has no effect outside the editor. |
| Exported Texture Pool Size | 20 | How many temporary textures are kept for TOP inputs (textures sent to TouchEngine). Only applies if changed before the `.tox` loads. |
| Imported Texture Pool Size | 20 | How many textures are kept for TOP outputs (textures received from TouchEngine). Only applies if changed before the `.tox` loads. |
| Tox Load Timeout | 30 s | How long to wait for the `.tox` to load before giving up. |
| Cook Timeout | 0.3 s | How long a cook can take before it's cancelled. The component then reports a **Touch Engine Cook Timeout** result and keeps running. In Synchronized mode, Unreal waits for each cook, so a high value can make the application unresponsive. See [Sync Modes](sync-modes.md#timeouts). |
| First Cook Timeout | 5 s | How long the first cook after the `.tox` loads can take. That cook is slower than the next ones. Only used when longer than the Cook Timeout. See [Sync Modes](sync-modes.md#timeouts). |

## Events

![TouchEngine Component events](assets/main-features/touchengine_component_events.png?raw=true)

To add an event to a Blueprint, select the TouchEngine Component in the **Components** panel, then click **+** next to the event in the Details panel.

**Loading**

- **On Tox Started Loading**: the `.tox` has started loading.
- **On Tox Loaded**: the `.tox` has loaded successfully.
- **On Tox Failed Load**: the `.tox` failed to load.
  - **Error Message**: why it failed.
- **On Tox Reset**: the TouchEngine instance was reset and its data cleared.
- **On Tox Unloaded**: the `.tox` was unloaded. It can be called more than once, and it is also called after **On Tox Failed Load**.

**Frames**

- **On Start Frame**: called before the inputs are sent to TouchEngine.
  - **Frame Data > Frame ID**: identifies this frame. It is unique for this component until the component restarts. Use it to match an **On End Frame** with its **On Start Frame**.
- **On End Frame**: called after the outputs have been received from TouchEngine.
  - **Is Successful**: true when **Result** is **Success** and the frame was not dropped.
  - **Result** (use a **Switch** node on it):
    - **Success**: the cook succeeded. Check **Was Frame Dropped** to know whether the outputs were updated.
    - **Inputs Discarded**: the input buffer was full, so these inputs were merged into the next frame. See [Sync Modes](sync-modes.md#input-buffer-limit).
    - **Internal TouchEngine Error**: TouchEngine failed to cook the frame.
    - **Cancelled**: TouchEngine was shut down while the frame was cooking.
    - **Bad Request**: the request was invalid, or the TouchEngine instance was not valid when the cook started.
    - **Failed To Start Cook**: TouchEngine returned an error when the frame was started.
    - **Touch Engine Cook Timeout**: TouchEngine didn't finish the cook within the **Cook Timeout**, or the **First Cook Timeout** for the first cook.
  - **Frame Data**:
    - **Frame ID**: the same ID as in the matching **On Start Frame**.
    - **Tick Latency**: how many Unreal ticks passed since the matching **On Start Frame**.
    - **Latency**: how many seconds passed since the matching **On Start Frame**.
    - **Was Frame Dropped**: true when TouchEngine skipped these inputs, which can happen when Unreal runs faster than TouchEngine. The cook can still be successful, but the outputs were not updated.
    - **Frame Last Updated**: the Frame ID of the last frame for which TouchEngine produced new outputs.
    - **Cook Start Time** and **Cook End Time**: TouchEngine's internal start and end time for this cook.

**Component**

- **Begin Play** and **End Play**: the component's own versions of Begin Play and End Play. Unlike the Blueprint events, they also fire in the editor when **Allow Running in Editor** is turned on or off. Prefer them when the actor runs both in the editor and in Play mode.
- **On Component Activated**: the component was activated.
  - **Component**: the component.
  - **Reset**: whether the activation follows a reset.
- **On Component Deactivated**: the component was deactivated.
  - **Component**: the component.

## Nodes

![TouchEngine nodes](assets/main-features/touchengine_nodes01.png?raw=true)
![TouchEngine nodes](assets/main-features/touchengine_nodes02.png?raw=true)
![TouchEngine nodes](assets/main-features/touchengine_nodes03.png?raw=true)
![TouchEngine nodes](assets/main-features/touchengine_nodes04.png?raw=true)

### Controlling the component

- **Start TouchEngine**: starts TouchEngine and loads the `.tox`. **On Tox Loaded** or **On Tox Failed Load** is called when it's done.
- **Stop TouchEngine**: stops and deletes the TouchEngine instance.
- **Load Tox**: loads or reloads the current `.tox`. Check **Force Reload Tox** to reload it even if it is already loaded. If a load is already running, the new one starts when it ends. If you request several loads meanwhile, only the last one runs.
- **Can Start**: whether **Start TouchEngine** can be called now, that is, TouchEngine isn't already running or loading. Useful to enable or disable a start button.
- **Is Running**: whether TouchEngine is running and ready to cook frames.

### Reading and writing values

- **Set TouchEngine Parameter**: sends a value to a parameter. Changes made in the Details panel are also sent to TouchEngine. A parameter with several values, such as a 3-value float or a color, must be set with an array, a vector or a color that has the same number of values: anything else is refused, reported in the Message Log, and the node returns false.
- **Get TouchEngine Parameter**: returns the current value of a parameter.
- **Set TouchEngine Input**: sends a value to an input. It must be a valid value for the input's type: CHOP, DAT or TOP. For TOPs, the texture is copied when the node runs.
- **Get TouchEngine Input**: returns the value currently set for an input.
- **Get TouchEngine Output**: returns the value of an output: a CHOP structure, a DAT object or a texture (TOP). An empty DAT is returned as a DAT object with 0 rows.
- **Get TouchEngine Component**: returns the TouchEngine Component of a TouchEngine Actor.

The **Value** pin takes the type of the pin you connect to it. The type has to fit the parameter, input or output:

| In the `.tox` | Types for **Value** |
|---|---|
| Parameters | See [How to work with parameters](how-tos/work-with-Pars.md#supported-parameter-types). |
| CHOP input | TouchEngine CHOP. Also TouchEngine CHOP Channel or an array of floats, for a single channel. |
| DAT input | Array of strings, for a column of cells. **Set TouchEngine Input** also takes a string, for a single cell. |
| TOP input | To write: any texture, including render targets. To read: Texture or Texture 2D. |
| CHOP output | TouchEngine CHOP |
| DAT output | TouchEngine DAT |
| TOP output | Texture or Texture 2D |

You can't connect a type that the node never supports. The other types are checked when the node runs: if the type doesn't fit, the node returns false and the Message Log tells what is needed.

Pass these nodes the name shown on the **Name** line of the tooltip when you hover over a parameter, input or output in the Details panel.

> ⚠️ **Names that start with `p/`, `i/` or `o/` are deprecated.** Older versions of the plugin used these prefixes, and let the input and output nodes reach parameters with `p/`. They still work, but compiling the Blueprint gives a warning that tells which node and name to use instead. Use **Get / Set TouchEngine Parameter** for parameters, and remove the prefix from the name.

### CHOPs

- **Get Channel**: returns a CHOP channel by index.
- **Get Channel by Name**: returns a CHOP channel by name.
- **Get Num Channels**: returns the number of channels in a CHOP. You get the same result by breaking the CHOP and using **Length** on its Channels array.
- **Get Num Samples**: returns the number of samples in a CHOP. You get the same result by breaking a channel and using **Length** on its Values array.
- **CHOP Clear**: removes all channels and samples from a CHOP.
- **Is CHOP Input Valid**: checks that a CHOP is valid, meaning all its channels have the same number of samples. A CHOP with no channels, or with only empty channels, is valid. A CHOP returned by **Get TouchEngine Output** is always valid.

See [How to work with CHOPs](how-tos/work-with-CHOPs.md).

### TOPs

- **Keep Frame Texture**: keeps a texture returned by **Get TouchEngine Output**. For performance, TOP outputs use temporary textures that go back into a pool once a newer value has been received. Call this node to take the texture out of the pool so it is not overwritten. From then on, use the texture of the **Texture** output pin. If the texture was already reused for a newer frame, or doesn't come from this component, the node returns false and **Texture** is empty.
- **Refresh Texture Sampler**: recreates the texture's sampler from its current Filter, Address X, Address Y, Address Z and Mip Bias settings. It works on any texture, including ones not created by TouchEngine, but might not work with texture types that have their own implementation. Returns true if the texture and its resource were valid.

See [How to work with TOPs](how-tos/work-with-TOPs.md).

### DATs

- **Get Cell**: returns the cell at the given column and row.
- **Get Cell by Name**: like **Get Cell**, but finds the row and the column by the text in their first cell.
- **Get Row**: returns a row, as an array of strings.
- **Get Row by Name**: like **Get Row**, but finds the row by the text in its first cell.
- **Get Column**: returns a column, as an array of strings.
- **Get Column by Name**: like **Get Column**, but finds the column by the text in its first cell.

See [How to work with DATs](how-tos/work-with-DATs.md).

### Debugging

- **CHOP To Debug String**: converts a CHOP to a string.
- **CHOP Channel To Debug String**: converts a CHOP channel to a string.

These are slow and meant for debugging only.
