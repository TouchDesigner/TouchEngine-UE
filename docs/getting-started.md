# Getting Started

This page takes you from a TouchDesigner component to a working actor in Unreal. It assumes the plugin is [installed and enabled](install.md).

## 1. Create a TouchEngine Actor

The TouchEngine Actor is an actor with a TouchEngine Component already set up. It's the easiest and recommended starting point.

1. In the Content Browser, right-click an empty space and select **Blueprint Class**.

   ![The Blueprint Class menu item](assets/getting-started/select_blueprint_class.png?raw=true)

2. Expand **All Classes**, search for `touchengine` and select **TouchEngine Actor**.

   ![TouchEngine Actor in the class picker](assets/getting-started/new_blueprint_class_touchengine_actor.png?raw=true)

3. Name the new Blueprint. A `TE` or `TouchEngine` prefix helps you recognize TouchEngine actors later.

   ![A new TouchEngine Actor in the Content Browser](assets/getting-started/new_touchengine_actor.png?raw=true)

4. Double-click it to open it. It already contains a TouchEngine Component, ready to use.

   ![A new TouchEngine Actor Blueprint](assets/getting-started/vanilla_touchengine_actor_bp.png?raw=true)

## 2. Save your component as a .tox and import it

1. In TouchDesigner, go to the network that contains the component you want to use. Right-click the component and select **Save Component .tox...**.
2. Save the file inside your Unreal project's `Content` folder, for example in a `Content/Tox` folder.

   ![Save Component .tox in TouchDesigner](assets/getting-started/save_as_tox.png?raw=true)

3. Unreal detects the new file and offers to import it. Click **Import**. You can also drag a `.tox` file into the Content Browser.

   ![Unreal's import prompt](assets/getting-started/import_prompt_unreal.png?raw=true)

4. Unreal creates a **Tox Asset**, a small asset that stores the path to the `.tox` file.

   ![A Tox Asset in the Content Browser](assets/getting-started/toxAsset.png?raw=true)

### About Tox Assets

- You can also create an empty Tox Asset (right-click in the Content Browser, then **TouchEngine > Tox Asset**) and set its file path afterwards.

  ![Creating a Tox Asset from the Content Browser](assets/getting-started/create_toxAsset.png?raw=true)

- When the `.tox` is inside the project's `Content` folder, its path is stored relative to that folder, so the project can be moved or shared.
- Keep your `.tox` files inside `Content`. A `.tox` stored anywhere else is not included when you package the project. See [Packaging](packaging.md#2-include-your-tox-files).

## 3. Assign the .tox to the actor

Select the TouchEngine Component, in the Blueprint or on an actor placed in a level, and set its **Tox Asset** property: drag the Tox Asset onto it, or pick it from the dropdown.

![Assigning a Tox Asset in the Details panel](assets/getting-started/toxAsset_to_UnrealComponentDetailsPanel.png?raw=true)

The `.tox` then loads:

- when you press Play, if **Load On Begin Play** is checked (the default);
- in the editor, without Play, if you check **Allow Running in Editor**. See [How to use the plugin in editor mode](how-tos/work-in-editor.md).

The first load takes a few seconds, because TouchEngine starts a TouchDesigner process in the background.

## 4. Read and write values

Once the `.tox` is loaded, the **Component Settings** section of the Details panel lists its parameters, inputs and outputs.

![The TouchEngine Component in the Details panel](assets/getting-started/touchengine_component_panel.png?raw=true)

- You can edit parameters and inputs directly in the Details panel.
- Hover over a name to see its details. The **Name** line is the name to use in Blueprints. For parameters, it is the parameter name in TouchDesigner. For inputs and outputs, it is the name of the In or Out operator.
- In Blueprints, pass that name to these nodes:
  - **Set TouchEngine Parameter** and **Get TouchEngine Parameter**
  - **Set TouchEngine Input** and **Get TouchEngine Input**
  - **Get TouchEngine Output**

The [how-tos](how-tos.md) cover each type of data, and the [samples project](https://github.com/TouchDesigner/TouchEngine-UE-Samples/) has a working example of every supported parameter type.

## 5. React to events

The TouchEngine Component raises events such as **On Tox Loaded**, **On Tox Failed Load** and **On End Frame**. To use one, select the TouchEngine Component in the Blueprint's **Components** panel, then click **+** next to the event in the Details panel.

![TouchEngine Component events in the Details panel](assets/getting-started/touchengine_component_events.png?raw=true)

Every event and the data it provides are described in [Main Features: Events](main-features.md#events).

## Add a TouchEngine Component to an existing actor

The TouchEngine Component can't be added from the Blueprint editor's **Add** button. To give an existing actor a TouchEngine Component, either:

- add the component in the actor's C++ base class; or
- reparent the Blueprint to **TouchEngineActor**, or to a C++ class that has a TouchEngine Component.

> ⚠️ Reparenting can cause issues and data loss. We don't recommend reparenting Pawns or Characters, because they are not plain Actors.

To reparent a Blueprint:

1. Open the Blueprint and select **File > Reparent Blueprint**.

   ![The Reparent Blueprint menu item](assets/getting-started/reparent_menu_item.png?raw=true)

2. Select **TouchEngineActor**, the default Actor class with a TouchEngine Component, or your own C++ class.

   ![Selecting TouchEngineActor as the new parent](assets/getting-started/reparent_touchengineactor.png?raw=true)

3. The TouchEngine Component now appears in the Blueprint's **Components** panel.

   ![The TouchEngine Component after reparenting](assets/getting-started/reparent_new_component.png?raw=true)

   All its settings are visible in the Details panel.

   ![The TouchEngine Component settings in the Details panel](assets/getting-started/details_panel_view.png?raw=true)

## Animate TouchEngine values with Sequencer

Sequencer can't animate TouchEngine parameters directly. Animate a Blueprint variable instead, and pass its value on:

1. In the Blueprint that holds the TouchEngine Component, add a variable of the matching type.
2. On that variable, check **Instance Editable** and **Expose to Cinematics**.

   ![Variable settings for Sequencer](assets/getting-started/variable_for_sequencer.png?raw=true)

3. Animate the variable in the Level Sequencer.
4. In the Blueprint, send its value to TouchEngine with **Set TouchEngine Parameter** or **Set TouchEngine Input**, for example on Tick.

## Using a specific build of TouchEngine

See [Installation: Choose which TouchDesigner build TouchEngine uses](install.md#choose-which-touchdesigner-build-touchengine-uses).
