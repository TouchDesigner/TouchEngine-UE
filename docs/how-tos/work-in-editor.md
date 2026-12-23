# How to use the plugin in editor mode

## Start and stop

1. In the editor, select a TouchEngine Actor, or an actor reparented to have a TouchEngine Component.
2. In the Details panel, turn on **Allow Running in Editor**.

   ![The Allow Running in Editor setting](../assets/how-tos-editor-mode/in_editor_mode_toggle.png?raw=true)

3. After a few seconds (1 to 10, depending on your hardware), the `.tox` is loaded in a TouchEngine process. You can now change its parameters and inputs, and see its outputs, without pressing Play.

Turn **Allow Running in Editor** off to stop it.

In the Blueprint editor, compiling or saving the Blueprint unloads and reloads the `.tox`.

## Begin Play and End Play events

The TouchEngine Component has its own **Begin Play** and **End Play** events. Unlike the standard Blueprint events, they also fire when **Allow Running in Editor** is turned on or off. Use them for logic that must run both in the editor and in Play mode.

## Breakpoints and debugging

Blueprint breakpoints don't stop execution while **Allow Running in Editor** is on, because the component runs in the editor world, without a play session.

You can still watch the data flow on a running component, as in the screenshot below, and the Output Log shows when a breakpoint is reached.

![Data flow on a component running in the editor](../assets/how-tos-editor-mode/in_editor_mode_debug.png?raw=true)
