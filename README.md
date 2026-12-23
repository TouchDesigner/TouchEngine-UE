# The TouchEngine for UE Plugin

## TouchEngine Plugin for Unreal Engine

* **Current Unreal Engine version:** `5.9.x`
* **Current TouchEngine version:** `2025.33550+`
* **Current Plugin version:** `1.9.1`
* **Supported platform:** Windows (Win64)
* **Supported RHI:** DirectX 12 only. DirectX 11 and Vulkan are not supported.

TouchEngine for UE runs TouchDesigner components (`.tox` files) inside Unreal Engine. From Blueprints and the Details panel, you can set most custom parameters, send CHOP, DAT and TOP inputs, and read CHOP, DAT and TOP outputs.

This repository contains the plugin. For a project with ready-to-run examples of every feature, see the [samples repository](https://github.com/TouchDesigner/TouchEngine-UE-Samples/).

## Requirements

- **TouchDesigner 2025.33550 or newer installed** on every machine that runs the project, including machines that only run a packaged build. We recommend the [latest official version](https://derivative.ca/download).
- **A paid license**: TouchDesigner or TouchPlayer (Commercial, Pro or Educational). TouchEngine does not work with Non-Commercial licenses.
- **Unreal Engine 5.9 on Windows**, with DirectX 12 as the default RHI.
- **Visual Studio 2026** (recommended), or Visual Studio 2022 17.14 or newer, only if you build the plugin from source or package a Blueprint-only project. See [Packaging](docs/packaging.md#3-blueprint-only-projects).

## Quick install

1. Download `TouchEngine-UE_<version>.zip` from the [Releases page](https://github.com/TouchDesigner/TouchEngine-UE/releases). Pick the release that matches your Unreal Engine version.
2. Unzip it into your project's `Plugins` folder (create the folder next to your `.uproject` file if there isn't one). You should end up with `Plugins/TouchEngine/TouchEngine.uplugin`.
3. Open the project. In **Edit > Plugins**, make sure **TouchEngine** is enabled, then restart the editor.
4. In **Project Settings > Platforms > Windows**, set the **Default RHI** to **DirectX 12**.

To install from source, update the plugin, or choose which TouchDesigner build is used, see [Installation](docs/install.md).

## Documentation

- [Installation](docs/install.md): requirements, installing a release or from source, updating.
- [Getting Started](docs/getting-started.md): create a TouchEngine Actor, import a `.tox`, read and write values.
- [Main Features](docs/main-features.md): Details panel settings, events and Blueprint nodes.
- [How-tos](docs/how-tos.md): working in the editor, with parameters, CHOPs, TOPs and DATs, and with AI agents through the Unreal MCP.
- [Sync Modes](docs/sync-modes.md): cook modes, frame IDs, the input buffer and timeouts.
- [Packaging](docs/packaging.md): what to set up before packaging a project.
- [FAQ and troubleshooting](docs/FAQ.md), including the [known issues](docs/FAQ.md#known-issues).
- [Samples project](https://github.com/TouchDesigner/TouchEngine-UE-Samples/)
