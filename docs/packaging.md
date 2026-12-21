# Packaging a project

Check these points before you package a project that uses the TouchEngine plugin.

## 1. Use DirectX 12 only

The plugin only supports DirectX 12. In **Project Settings > Platforms > Windows**:

- Set **Default RHI** to **DirectX 12**.
- Under **Targeted RHIs**, uncheck every format except the DirectX 12 ones:
  - **D3D11 Targeted Shader Formats**: all of them
  - **Vulkan Targeted Shader Formats**: SM5 and SM6

![Vulkan Targeted Shader Formats, both still checked](assets/FAQ/TouchEngineVulkanRHI_could_not_be_found_settings.png?raw=true "Vulkan Targeted Shader Formats, both still checked")

The packaged game then can't fall back to DirectX 11 or Vulkan, where TouchEngine doesn't work. Packaging is also faster, because Unreal doesn't compile shaders for formats you don't use.

## 2. Include your .tox files

`.tox` files are not Unreal assets, so Unreal doesn't package them on its own. Only the Tox Asset, which stores the file path, is packaged.

1. Keep your `.tox` files in a folder inside the project's `Content` folder, for example `Content/Tox`.
2. In **Project Settings > Project > Packaging**, add that folder to **Additional Non-Asset Directories to Copy**. Paths are relative to `Content`, so enter `Tox` for `Content/Tox`.

![Additional Non-Asset Directories to Copy](assets/FAQ/additional_non_assets_dir.png?raw=true "Additional Non-Asset Directories to Copy")

> ⚠️ A Tox Asset that points to a `.tox` outside the `Content` folder still works in the editor, but that `.tox` won't be in the packaged build.

## 3. Blueprint-only projects

A *Blueprint-only project* has no C++ code of its own (no `Source` folder). Unreal packages these projects with its prebuilt game executable, which doesn't contain the TouchEngine plugin. The packaged build then reports that a TouchEngine module is missing.

Unreal only builds a game executable for your project, which includes the plugin, when the project enables a code plugin that is not enabled by default. The plugin declares itself that way with `"EnabledByDefault": false`, but RunUAT BuildPlugin, the tool that builds plugin packages, removes that setting from the packaged copy.

To fix it:

1. Open `Plugins/TouchEngine/TouchEngine.uplugin` in a text editor.
2. If it doesn't contain `"EnabledByDefault": false`, add it with the other top-level settings, for example after the `"SupportURL"` line:

   ```json
   "SupportURL": "support@derivative.ca",
   "EnabledByDefault": false,
   ```

3. Open the project and check, in **Edit > Plugins**, that **TouchEngine** is enabled. This saves the plugin in your `.uproject`, which is what makes Unreal build the game executable. Restart the editor if prompted.
4. Package the project.

Because Unreal now compiles a game executable for your project, packaging requires Visual Studio, as for a C++ project: Visual Studio 2026 (recommended), or Visual Studio 2022 17.14 or newer, with the "Game development with C++" workload.

Alternatively, add any C++ class to the project (**Tools > New C++ Class**), which turns it into a C++ project.

## 4. On the machines that run the packaged build

- TouchDesigner must be installed, with a paid TouchDesigner or TouchPlayer license (Commercial, Pro or Educational). The packaged build uses the TouchDesigner installation to run TouchEngine.
- `TouchEngine.dll` is copied next to the game executable (`<Project>/Binaries/Win64`) automatically. You don't need to copy it yourself.
- To use a specific TouchDesigner build, see [Installation: Choose which TouchDesigner build TouchEngine uses](install.md#choose-which-touchdesigner-build-touchengine-uses).
