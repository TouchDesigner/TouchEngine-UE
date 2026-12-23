# Sync Modes

## Frames and Frame IDs

Each round trip, in which the component sends inputs to TouchEngine and receives the outputs, is a *frame* (also called a *cook*). Each frame gets a `Frame ID` that identifies its inputs and the outputs they produced.

- **On Start Frame** gives you the Frame ID of the inputs being sent.
- **On End Frame** gives you the same Frame ID together with the outputs. Use it to match outputs with the inputs that produced them.

Inputs and parameters get the next Frame ID when you call **Set TouchEngine Input** or **Set TouchEngine Parameter**. A cook only sends the values that were set since the previous cook.

> ⚠️ **Texture inputs are copied when Set TouchEngine Input runs.** To stream a texture to TouchEngine, call **Set TouchEngine Input** on every frame where you want it sent. If you call it once, TouchEngine receives that one copy only.

## Cook modes

The cook modes differ in two ways: whether TouchEngine's time follows Unreal's, and whether Unreal waits for the outputs.

| | Independent (default) | Delayed Synchronized | Synchronized |
|---|---|---|---|
| TouchEngine's time | Runs on its own | Follows Unreal's | Follows Unreal's |
| Unreal waits for the outputs | No | No | Yes |
| Outputs arrive | When the cook is ready, usually on a later tick | When the cook is ready, usually on a later tick | Before the tick ends |
| Uses the input buffer | Yes | Yes | No |

### Independent

Starts the cook and gets the outputs when the cook is ready. TouchEngine runs in the background, on its own time. This is the default mode.

### Delayed Synchronized

Starts the cook and gets the outputs when the cook is ready. TouchEngine's internal time follows Unreal's.

### Synchronized

Starts the cook and waits for the outputs before the frame completes. TouchEngine's internal time follows Unreal's.

The whole frame is processed within the same Unreal tick, so an **On Start Frame** is always followed by its **On End Frame** before the next frame starts. Because Unreal waits for each cook, a slow cook lowers Unreal's frame rate.

In the other modes, there can be several **On Start Frame** events before the first **On End Frame** arrives.

## Choosing the TE Frame Rate

In Synchronized and Delayed Synchronized modes, TouchEngine's time follows Unreal's, but it only moves in steps of one TouchEngine frame. When Unreal runs faster than **TE Frame Rate**, several Unreal frames fall into the same TouchEngine frame. TouchEngine then skips the cook: **On End Frame** still reports **Success**, with **Was Frame Dropped** set to true, and the outputs keep their previous values. The outputs are never from the wrong frame, but they change less often than Unreal does.

To get a new output on every Unreal frame, set **TE Frame Rate** at least as high as the highest frame rate Unreal can reach, for example 240. TouchEngine still cooks only once for each Unreal frame. In the `.tox`, use `absTime.seconds` and not `absTime.frame` for anything that has to move at a constant speed.

## Input buffer limit

In Independent and Delayed Synchronized modes, a frame is sent on every tick, but TouchEngine processes only one at a time. The other frames wait in a queue, and the next one starts when the current cook is done.

The **Input Buffer Limit** setting (10 by default) sets the size of that queue. When it is full, the oldest waiting frame is dropped and its values are merged into the next frame, so that they are still sent. The dropped frame's **On End Frame** reports the result **Inputs Discarded**.

The queue also adds a delay. In Independent mode, when Unreal runs as fast as TouchEngine or faster, the queue fills up and stays full, so the outputs are about as many TouchEngine frames late as the limit: around 170 ms with the default of 10 at 60 fps. When the outputs have to react quickly, set the limit to 1. Values that were set in a dropped frame are still sent, as described above.

For example, with this queue:

* Frame 20: set the Pulse parameter `Pulse` to true, and the Int parameter `Count` to 10
* Frame 21: set the Float parameter `Speed` to 20.0
* Frame 22: set the Pulse parameter `Pulse` to true, and the Float parameter `Speed` to 15.0

If frame 20 is dropped, its values move to frame 21, which becomes:

* Frame 21: set `Pulse` to true, `Count` to 10, and `Speed` to 20.0

If frame 21 is then dropped too, its values move to frame 22, which becomes:

* Frame 22: set `Pulse` to true, `Count` to 10, and `Speed` to 15.0

The value of `Pulse` from frame 20 and the value of `Speed` from frame 21 were discarded, because frame 22 sets them too. This also means that `Pulse` is only pulsed once, not twice.

## Timeouts

Three settings in the component's advanced settings limit how long the component waits for TouchEngine:

- **Tox Load Timeout** (30 s by default): if the `.tox` takes longer to load, the load is cancelled and reported as failed.
- **Cook Timeout** (0.3 s by default): if a cook takes longer, it is cancelled, **On End Frame** reports **Touch Engine Cook Timeout**, and the component keeps running with the next frame. The time is counted from when the component starts processing the cook, so time spent waiting in the input buffer doesn't count.
- **First Cook Timeout** (5 s by default): replaces the Cook Timeout for the first cook after the `.tox` loads. That cook is slower than the next ones, because TouchEngine creates its resources and compiles its shaders. This setting is ignored when it is shorter than the Cook Timeout.

In Synchronized mode, Unreal waits for each cook, up to the Cook Timeout. Keep the timeout low in that mode, or the application can become unresponsive. Unreal also waits for the first cook, up to the First Cook Timeout, once each time the `.tox` loads. If that pause is visible, load the `.tox` earlier, for example behind a loading screen.

TouchEngine can still be busy with a cook that timed out. The component starts the next cook when TouchEngine is done with it. In Synchronized mode, Unreal doesn't wait during that time, and the values you set are sent with the next cook.

If a heavy `.tox` regularly times out, raise the Cook Timeout, or use Independent or Delayed Synchronized mode.
