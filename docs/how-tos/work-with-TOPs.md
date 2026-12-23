# How to work with TOPs

TOPs are exchanged with Unreal as textures. You use them like any other texture in Unreal.

## Send a texture to TouchEngine (TOP inputs)

- Use **Set TouchEngine Input** with a texture or a render target, or pick a texture in the Details panel.
- The texture is copied when **Set TouchEngine Input** runs. To stream a texture that changes, such as a render target, call **Set TouchEngine Input** on every frame you want it sent. See [Sync Modes](../sync-modes.md#frames-and-frame-ids).
- Not every texture format can be shared with TouchEngine. The Details panel's texture picker hides unsupported formats for textures that are already loaded. If you pick a texture whose format isn't supported, an error is logged in the Output Log when it is sent.

## Get a texture from TouchEngine (TOP outputs)

**Get TouchEngine Output** returns a **Texture 2D**. For performance, this is a temporary texture that goes back into a pool once a newer value has been received from TouchEngine. The pool size is the **Imported Texture Pool Size** setting.

- **Keep Frame Texture**: takes a texture out of the pool so that it is not overwritten. Call it if you need to keep a frame longer than until the next output, and use its **Texture** output pin.
- **Refresh Texture Sampler**: recreates the texture's sampler after you change its Filter, Address X, Address Y, Address Z or Mip Bias settings. It works on any texture, including ones not created by TouchEngine, but might not work with texture types that have their own implementation. Returns true if the texture and its resource were valid.

The cook mode affects when outputs are updated. See [Sync Modes](../sync-modes.md).

## Texture format, sampler, materials

Set texture formats, samplers and materials according to the content: what is displayed, and what is passed in and out of TouchEngine.

As a rule of thumb, textures meant to be displayed, and textures that don't need high precision, should use **Color** / sRGB. Textures that carry data, such as positions, should use linear formats and samplers.

> ⚠️ **TouchDesigner TOPs are not sRGB by default.** See [sRGB in TouchDesigner](https://docs.derivative.ca/SRGB).
>
> Unreal only treats a texture as sRGB when TouchEngine shares it in an sRGB pixel format. Otherwise its values are read as linear, for 8-bit textures too, so a picture can look brighter in Unreal than in TouchDesigner.

To get matching results, either:

- choose sRGB where appropriate at the TOP level, in your `.tox`; or
- in Unreal, choose the matching sampler type in your materials, and convert between color spaces where needed with `sRGBToLinear` or `LinearTosRGB`.

The materials in the [samples project](https://github.com/TouchDesigner/TouchEngine-UE-Samples/) show both approaches for each sample that displays a TOP.
