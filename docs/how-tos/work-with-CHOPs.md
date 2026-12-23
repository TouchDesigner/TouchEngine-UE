# How to work with CHOPs

In Unreal, a CHOP is a **TouchEngine CHOP** structure: an array of **CHOP Channels**, each with a name and an array of sample values. The [samples project](https://github.com/TouchDesigner/TouchEngine-UE-Samples/) has several commented CHOP samples that show the workflows below.

## CHOPs in the Details panel

When the loaded `.tox` has CHOP inputs or outputs, select the TouchEngine Actor in the World Outliner and look at the **Component Settings** section of the Details panel. It shows each CHOP's name and its number of channels and samples.

![CHOP information in the Details panel](../assets/how-tos-CHOPs/chop_input_channels_data.png?raw=true)

## Send a CHOP to TouchEngine

### Name channels

To name a channel, create it explicitly with a **Make TouchEngine CHOP Channel** node and fill in its **Name**.

![A named CHOP channel](../assets/how-tos-CHOPs/chops_channel_named.png?raw=true)

Channels without a name follow TouchDesigner's default naming.

### Combine channels

Build each channel, put the channels in an array with the standard array nodes, then make a CHOP from the array.

![Combining channels into a CHOP](../assets/how-tos-CHOPs/chop_input_channels_merge.png?raw=true)

### Pass other types directly

**Set TouchEngine Input** also accepts simpler types and converts them to a CHOP:

- an array of floats becomes one channel with one sample per value;
- a single CHOP Channel becomes a CHOP with that channel. To send several channels, make a CHOP from the array of channels first (see [Combine channels](#combine-channels)).

### CHOP inputs that are not set

Until a CHOP is sent, the In CHOP keeps its own content, like an In CHOP that isn't connected in TouchDesigner. Use it for default values in your `.tox`. To send an empty CHOP on purpose, pass an empty one to **Set TouchEngine Input**.

## Read a CHOP from TouchEngine

**Get TouchEngine Output** returns a CHOP structure. You can break it into channels and samples, or use these nodes:

- **Get Channel** and **Get Channel by Name** return one channel.
- **Get Num Channels** and **Get Num Samples** return the CHOP's size.

> ⚠️ **Get Channel**, **Get Num Channels** and **Get Num Samples** come at a performance cost. Use them on small CHOPs (few channels, few samples). For larger CHOPs, break the structure and work on the arrays by reference.

You don't need **Is CHOP Input Valid** right after **Get TouchEngine Output**: use the node's Boolean result to know whether the output is valid.

## Is CHOP Input Valid

**Is CHOP Input Valid** differs from the regular **Is Valid** node. A CHOP is valid when all its channels have the same number of samples, so a CHOP with no channels, or with empty channels, is still valid.

## Break, make and split pins

You don't have to use nodes to work with these structures. You can split and recombine pins, on CHOPs and on CHOP Channels, whichever reads best in your graph. These approaches give the same result:

![Splitting CHOP pins](../assets/how-tos-CHOPs/chop_splitting.png?raw=true)

## Performance

> ⚠️ CHOPs are structures. When you pass them from one Blueprint to another, pass them **by reference** unless you need a copy: each copy has a cost, especially inside loops. The screenshots below show a CHOP passed by reference to a function of another Blueprint.

![Passing a CHOP to another Blueprint](../assets/how-tos-CHOPs/chops_to_other_bp_method.png?raw=true)
![A function that takes a CHOP by reference](../assets/how-tos-CHOPs/chops_reference_in_method.png?raw=true)

## Debugging

**CHOP To Debug String** and **CHOP Channel To Debug String** convert a CHOP or a channel to a string that you can print or log. They are slow, so keep them for debugging.
