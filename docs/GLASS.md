# Glass

A material with `transparency` above 0 is glass. There is one way to draw it with two depths:

| | `thickness` 0 | `thickness` above 0, or cracks, or drops |
|---|---|---|
| looks like | a thin, flat pane | a pipe, a block, a lens, frosted or broken glass |
| light behind it | dimmed per colour | bent by `refraction`, blurred by `roughness` |
| cost | a blended draw | the frame stops once and copies its picture |

```
daidalos-material 1
transparency 0.95
color 0.80 0.93 0.86
roughness 0.03
thickness 0.02
refraction 1.5
```

In a model recipe: `"glass": {"gradient": [[...], [...]], "transparency": 0.95, "thickness": 0.014}`.
glTF brings `KHR_materials_transmission`, `_volume` and `_ior`; exported models carry them.

- **Colour** is what white light has become after 1 cm of the glass. It dims by the way the
  light takes, so the edge of a thick pane is darker and black behind glass stays black.
- **`transparency`** below 0.85 turns milky: only then does the glass scatter light of its own.
  Between that and 1 the missing share is swallowed.
- **`thickness`** is metres of glass on the way of the light. For a pipe take the wall, for a full
  rod its diameter.
- The rim reflects more than the middle (Fresnel), as on every surface.

## Cracks and drops

`cracks` and `drops` (0..1) belong to the material; `glass.cracks` and `glass.drops` to one node, so a
script breaks one pane of many. The larger of the two counts.

```js
node.setNum(pane, "glass.cracks", 0.55);   // 0.2 a first star, 0.5 several, 1 shattered
node.setNum(pane, "glass.drops", 0.7);     // some of them run down with the time of the game
```

Cracks lie on the body, turn with it and only ever grow, so stages are just larger numbers.
They have the colour of the lamp that shines on them: a cold one from the side of the camera
reads as broken glass, a warm one as gold wire.

## What it costs

RTX 3060, 1080p, quality high, `examples/pump_room`: a pipe, a gauge and a cracked pane together
1.2 to 1.4 ms, a large pipe filling the picture 2.2 ms. Of that 0.7 ms is the copy of the picture
and what is read from it, the rest is light on the glass. Panes that cover each other each cost
their own copy, at most three.

## Limits

- What is outside the picture cannot show in the glass: bending fades out near its edge.
- What stands in front of the glass never shows inside it.
- Light shafts and depth of field take the depth of what lies straight behind the glass, not of
  what it shows there. In thick haze that is a pale rim beside a dark filling: thin the air there
  (`env.fog 0.004` for one shot of a film).
- Bending glass in front of other bending glass takes another copy, only where the two
  overlap on the screen.
- Glass casts no shadow and is left out of rays and `light.bake`.

`dai perf` lists the pass as `glass`. Code: `src/rhi_vulkan_glass*.cpp`,
`shaders/include/behind_glass.glsl`, `glass_wear.glsl`. Test: `tests/test_glass.cpp`.
