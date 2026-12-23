# Installation

## Requirements

- **Windows and Unreal Engine 5.9**, with DirectX 12 as the default RHI. See [Set DirectX 12 as the default RHI](#set-directx-12-as-the-default-rhi).
- **TouchDesigner 2025.33550 or newer**, installed on every machine that runs the project, including machines that only run a packaged build.
- **A paid license**: TouchDesigner or TouchPlayer (Commercial, Pro or Educational). TouchEngine does not work with Non-Commercial licenses.
- **Only to build the plugin from source:** Visual Studio 2026 (recommended), or Visual Studio 2022 17.14 or newer, with the "Game development with C++" workload.

## Install a release (recommended)

1. Download `TouchEngine-UE_<version>.zip` from the [Releases page](https://github.com/TouchDesigner/TouchEngine-UE/releases). Pick the release that matches your Unreal Engine version.
2. Go to your project folder, the one that contains the `.uproject` file. Create a `Plugins` folder if there isn't one.
3. Unzip the archive into `Plugins`. Check the result: it must be `Plugins/TouchEngine/TouchEngine.uplugin`, not `Plugins/TouchEngine/TouchEngine/TouchEngine.uplugin`.
4. [Enable the plugin](#enable-the-plugin).

A release contains prebuilt binaries, so you don't need a compiler to use it, even in a Blueprint-only project.

## Install from source

Clone the branch that matches your engine version into your project's `Plugins` folder, in a folder named `TouchEngine`:

```
git clone --branch UE5.9-Release https://github.com/TouchDesigner/TouchEngine-UE.git Plugins/TouchEngine
```

> 💡 Without the last argument, Git names the folder `TouchEngine-UE`. Rename it to `TouchEngine`.

The repository doesn't contain the plugin's compiled modules, so the plugin has to be built:

- **C++ projects** (projects with a `Source` folder): open the `.uproject`. Unreal reports that modules are missing or out of date and offers to rebuild them. Accept, or build the project from Visual Studio.
- **Blueprint-only projects**: Unreal doesn't offer to build the plugin on startup for these projects. Build a plugin package with RunUAT, then install that package like a release:

  ```
  call "<UE folder>\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin -Plugin="<repository folder>\TouchEngine.uplugin" -Package="<output folder>\TouchEngine" -TargetPlatforms=Win64 -Rocket
  ```

  - `<UE folder>` is your engine installation, for example `C:\Program Files\Epic Games\UE_5.9`.
  - `<output folder>` must be outside the repository and outside your project.
  - When the build finishes, copy `<output folder>\TouchEngine` into your project's `Plugins` folder.

Then [enable the plugin](#enable-the-plugin).

### Run the automated tests

If you change the plugin's source, run the plugin's automation tests:

| Tests | What they check | What they need |
|---|---|---|
| `TouchEngine.DynamicVariable` | How values are stored, copied, compared, saved and loaded | Nothing else |
| `TouchEngine.BlueprintNodes` | The types that each Blueprint node takes, and the warnings about deprecated names | Nothing else |
| `TouchEngine.Documentation` | That every node, pin, function, property and event that Blueprints can use has a tooltip | Nothing else |
| `TouchEngine.Integration` | Loading a `.tox`, parameters, CHOPs, DATs, TOPs and timeouts, with a real TouchEngine | TouchDesigner, its license, and DirectX 12 |

The integration tests are skipped when TouchDesigner isn't installed, or when the editor doesn't run on DirectX 12.

- In the editor: open **Tools > Test Automation**, filter on `TouchEngine`, and run the tests.
- From a command line, all the tests:

  ```
  "<UE folder>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<project>.uproject" -ExecCmds="Automation RunTests TouchEngine; Quit" -unattended -nosplash -RenderOffscreen -dx12
  ```

- On a machine without a GPU, replace `-RenderOffscreen -dx12` with `-nullrhi`. The integration tests are then left out.

The tests are in `Source/TouchEngine/Private/Tests` and `Source/TouchEngineEditor/Private/Tests`. The integration tests use the `.tox` files in the `Tox` folder next to them.

## Enable the plugin

1. Open the project in Unreal Engine.
2. Open **Edit > Plugins** and select the **Project** category on the left, or search for `TouchEngine`.
3. Make sure **Enabled** is checked for **TouchEngine**. Depending on how the plugin was installed, it can start disabled.
4. Restart the editor when prompted.

## Set DirectX 12 as the default RHI

TouchEngine only works with DirectX 12. In **Project Settings > Platforms > Windows > Targeted RHIs**, set **Default RHI** to **DirectX 12**.

With DirectX 11 or Vulkan, the editor shows a warning when it starts, and loading a `.tox` fails with "TouchEngine requires DirectX 12, but the current RHI is ...". The message is in the Message Log.

Before you package, also remove the DirectX 11 and Vulkan shader formats. See [Packaging](packaging.md#1-use-directx-12-only).

## Update the plugin

1. Close Unreal Engine.
2. Delete the `Plugins/TouchEngine` folder.
3. Install the new version as described above.

If you installed from source and pull new changes instead, delete `Plugins/TouchEngine/Binaries/Win64` and `Plugins/TouchEngine/Intermediate` before opening the project, so that everything is rebuilt. Don't delete `Binaries/ThirdParty`: it contains `TouchEngine.dll`.

## Choose which TouchDesigner build TouchEngine uses

By default, TouchEngine uses the TouchDesigner build that was installed most recently on the machine.

To use a specific build, place one of the following next to the `.tox` you're loading, named `TouchEngine`:

- a Windows shortcut (`.lnk`) to a TouchDesigner installation;
- a symbolic link to a TouchDesigner installation;
- a full TouchDesigner installation.

You can also set the `TOUCHENGINE_APP_PATH` environment variable to the TouchDesigner installation to use.

---

Next: [Getting Started](getting-started.md)
