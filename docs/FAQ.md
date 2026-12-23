# FAQ and troubleshooting

When something goes wrong, check these first:

- **Message Log** (**Window > Message Log**, under the TouchEngine category): the plugin reports loading and cooking errors there.
- **Output Log** (**Window > Output Log**): filter on `LogTouchEngine` for details. For more, enter `log LogTouchEngine Verbose` in the console. `log LogTouchEngineTECalls Log` also logs every call to the TouchEngine API, which is a lot of output. To log from startup, or to report a freeze (when the console can't be reached), start the editor with `-LogCmds="LogTouchEngine Verbose, LogTouchEngineTECalls Log"` instead; the log is written to the project's `Saved/Logs` folder.

Sections:

- [Known issues](#known-issues)
- [Installing and building](#installing-and-building)
- [Loading .tox files](#loading-tox-files)
- [At runtime](#at-runtime)
- [Packaging](#packaging)

## Known issues

These issues affect the current release.

1. **Reset Instance Changes to Blueprint Default** can behave unexpectedly.
2. **Apply Instance Changes to Blueprint** can behave unexpectedly.

   Both are caused by the TouchEngine Component's values not being regular Unreal properties, and by Unreal not sending the component any event when these commands run. If the Details panel looks wrong afterwards, or TouchDesigner doesn't receive the new values, click **Reload Tox** on the component.

3. **Blueprint-only projects** need an extra step before packaging, otherwise the packaged build reports that a TouchEngine module is missing. See [Packaging: Blueprint-only projects](packaging.md#3-blueprint-only-projects).

See also the release notes on the [Releases page](https://github.com/TouchDesigner/TouchEngine-UE/releases).

## Installing and building

### I have placed the plugin in the plugin folder, but my project doesn't start anymore.

Unreal needs the tools required to compile a C++ project, in specific versions. When the plugin or the project needs to be compiled, opening the `.uproject` shows a dialog that offers to rebuild them.

![One of the dialogs you might see, or something similar.](assets/FAQ/rebuild_dialog.png)

If the rebuild fails, Unreal usually says which tool or version is missing. The usual ones are:

- Visual Studio 2026 (recommended), or Visual Studio 2022 17.14 or newer, for Unreal Engine 5.9, with the "Game development with C++" workload. Download it from [visualstudio.microsoft.com/downloads](https://visualstudio.microsoft.com/downloads/).
- The .NET runtimes that Unreal's build tools require.

The build logs are in your project's `Saved/Logs` folder, or in `AppData/Local/UnrealBuildTool` in your user folder. The cause of the error is usually mentioned there.

If you don't want to compile anything, install a [release package](install.md#install-a-release-recommended) instead of the source.

### TouchEngine doesn't appear in Edit > Plugins, or is disabled.

- Check the folder layout: the plugin descriptor must be at `<Project>/Plugins/TouchEngine/TouchEngine.uplugin`.
- Search for `TouchEngine` in **Edit > Plugins**, check **Enabled**, and restart the editor. Depending on how it was installed, the plugin can start disabled.

### "The TouchEngine library (TouchEngine.dll) could not be loaded"

The plugin couldn't load `TouchEngine.dll`. The Output Log shows the path it tried.

- In the editor, the file must be at `Plugins/TouchEngine/Binaries/ThirdParty/Win64/TouchEngine.dll`. If it's missing, reinstall the plugin.
- In a packaged build, it must be at `<Project>/Binaries/Win64/TouchEngine.dll`. It is copied there when packaging; if it's missing, package again.

## Loading .tox files

### Loading takes a long time, or "seems to load forever".

The first load takes a few seconds (typically 5 to 10, depending on the hardware), because TouchEngine starts a TouchDesigner process in the background. A complex `.tox` can take longer.

If loading takes longer than the component's **Tox Load Timeout** (30 seconds by default, in the advanced settings), it is cancelled and reported as failed. Raise the timeout for heavy `.tox` files.

### Loading fails with "TouchEngine requires DirectX 12".

The project isn't running on DirectX 12, which TouchEngine requires. The editor also shows this warning when it starts. Set the default RHI to DirectX 12; see [Installation](install.md#set-directx-12-as-the-default-rhi).

### Loading fails and I don't know why.

- Check the Message Log and the Output Log (see the top of this page).
- Make sure TouchDesigner is installed and runs with a paid license (TouchDesigner or TouchPlayer; Commercial, Pro or Educational) on this machine. Non-Commercial licenses don't work with TouchEngine.
- Open the `.tox` in TouchDesigner to check that it loads there without errors.

### I changed my .tox in TouchDesigner, but Unreal still shows the old parameters.

Click **Reload Tox** on the component. To reload the `.tox` for every component that uses it, right-click its Tox Asset in the Content Browser and choose **Reimport**.

When a `.tox` fails to load, the editor remembers the failure and doesn't load the file again until you save a new version of it or click **Reload Tox**.

### I see TouchEngine processes in the Task Manager while nothing is running.

That's expected: the plugin starts TouchEngine processes in the background, for example to read the parameters of a `.tox` for the Details panel. If Unreal crashed, some processes can be left behind; you can end them in the Task Manager.

## At runtime

### On End Frame reports "Touch Engine Cook Timeout".

TouchEngine didn't finish the cook within the component's **Cook Timeout** (0.3 seconds by default, in the advanced settings). Raise the timeout for a heavy `.tox`, or use Independent or Delayed Synchronized mode. See [Sync Modes: Timeouts](sync-modes.md#timeouts).

The first cook after a `.tox` loads is slower than the next ones, so it has its own setting, **First Cook Timeout** (5 seconds by default). Raise it if the timeout only happens right after loading, for example when a heavy `.tox` or several `.tox` files load at once.

Each timeout adds an entry to the Message Log. The **TouchEngine Warning** notification only shows for the first warning after each load.

### Compiling a Blueprint warns that names that start with "p/" are deprecated.

The name on a TouchEngine node starts with `p/`, `i/` or `o/`, as in older versions of the plugin. It still works. To remove the warning, use the node and the name that the warning gives, for example **Get TouchEngine Parameter** with the name `Speed` instead of **Get TouchEngine Output** with `p/Speed`. When the name comes from a variable, the compiler can't check it: the warning is then in the Message Log when the node runs.

### A texture input only updates once.

Textures are copied when **Set TouchEngine Input** runs. Call it on every frame you want the texture sent. See [Sync Modes](sync-modes.md#frames-and-frame-ids).

### The colors of a TOP output don't match TouchDesigner.

This is usually a color space difference between TouchDesigner and Unreal. See [How to work with TOPs: Texture format, sampler, materials](how-tos/work-with-TOPs.md#texture-format-sampler-materials).

## Packaging

The [Packaging](packaging.md) page lists everything to check before packaging.

### I package a project making use of the TouchEngine Plugin but none of my .tox assets come with it.

`.tox` files are not Unreal assets, so they must be listed in the project's **Additional Non-Asset Directories to Copy**. See [Packaging: Include your .tox files](packaging.md#2-include-your-tox-files).

### Packaging is slow or fails.

- The plugin only supports DirectX 12. Uncheck the DirectX 11 and Vulkan shader formats; see [Packaging: Use DirectX 12 only](packaging.md#1-use-directx-12-only). This also avoids compiling shaders you don't need.
- If the packaged build reports that a TouchEngine module is missing and your project is Blueprint-only, see [Packaging: Blueprint-only projects](packaging.md#3-blueprint-only-projects).
