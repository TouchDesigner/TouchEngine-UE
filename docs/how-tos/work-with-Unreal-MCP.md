# How to use the plugin with the Unreal MCP

Unreal Engine 5.9 includes an experimental plugin, **Unreal MCP**, that lets AI agents work in the editor. An agent can use the TouchEngine plugin through it: import a `.tox`, set up a TouchEngine Actor, and create Blueprints with every TouchEngine node.

> ⚠️ Unreal MCP is made by Epic Games and is experimental, so its tools can change between engine versions. This page was checked with Unreal Engine 5.9.

## Set up

1. In **Edit > Plugins**, make sure **Unreal MCP** and **Blueprint Toolsets** are enabled, then restart the editor if prompted.
2. In **Editor Preferences > Plugins > Model Context Protocol**, turn on **Auto Start Server** and restart the editor. By default, the server's address is `http://127.0.0.1:8000/mcp`.
3. Connect your agent to that address.

## What to tell the agent

Agents find the TouchEngine nodes by searching for `TouchEngine`, and can read the description of each node, with its pins, and of each setting. These points aren't obvious from the tools, so give them to the agent, for example in its instructions:

- **Node names.** The nodes that read and write values are `SetTouchEngineInput`, `SetTouchEngineParameter`, `GetTouchEngineInput`, `GetTouchEngineParameter` and `GetTouchEngineOutput`.
- **Start from a TouchEngine Actor.** Create the Blueprint with the parent class `/Script/TouchEngine.TouchEngineActor`. Its component is `TouchEngineComponent`.
- **Import the `.tox` with Python.** Use an `unreal.AssetImportTask` with **automated** set to true. It creates the Tox Asset.
- **Set the Tox Asset on the Blueprint's default component**, which is named `<Blueprint>.Default__<Blueprint>_C:TouchEngine Component`.
- **Read the names after loading.** The parameters, inputs and outputs only exist once the `.tox` has loaded. They are in the component's **Dynamic Variables** property.
- **Use the component's events.** Set values from **On Tox Loaded** or later, and read outputs from **On End Frame**.
- **Give the Value pin a type.** Its type comes from what is connected to it, so a value that is read has to go to a pin that has a type. See [the types each input and output takes](../main-features.md#reading-and-writing-values).

This event, in the format of the **Blueprint Toolsets** plugin, sets a parameter and a CHOP input when the `.tox` has loaded:

```
(event `self.TouchEngineComponent.OnToxLoaded`
  (bind _te (`self.TouchEngineComponent`))
  (`SetTouchEngineParameter` _te "Speed" 1.5)
  (`SetTouchEngineInput` _te "in1" (`|MakeArray` 4.0 5.0)))
```

This one reads a DAT output after each cook, and prints its first cell:

```
(event `self.TouchEngineComponent.OnEndFrame`
  (params (IsSuccessful) (Result) (FrameData))
  (bind _te (`self.TouchEngineComponent`))
  (bind (dat ok) (`GetTouchEngineOutput` _te "out1"))
  (if ok
    (bind cell (`TouchEngineDAT.GetCell` dat 0 0))
    (`KismetSystemLibrary.PrintString` cell)))
```

## Check the result

Compile the Blueprint, then start Play In Editor. The agent sees the plugin's compile errors and warnings. Loading and cooking errors are in the Message Log, and in the Output Log under `LogTouchEngine`.
