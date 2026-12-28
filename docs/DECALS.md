# Decals

Blood, rust, signs, cracks, wet footprints: pictures laid on whatever is there, a wall, the land,
a moving lift. A decal is a box that puts a material on every surface inside it. It changes
colour, roughness, metal and relief, and is lit like the surface it lies on.

## In a scene

```
dai scene.add name=Sign kind=decal size='[0.4,0.4,0.2]' position='[0,1.6,-1]' props='{"material":"signs/danger.daimat"}'
```

The picture stands in the node's x-y plane and is seen from its +z side; `size` is width, height and
how deep the box reaches (half into the wall, half out of it). As the child of a node that moves it sticks to that
node. `decal.opacity` fades it.

## In a game

```js
const hit = physics.raycast(eye, forward, 5);
const spot = kit.decal("marks/blood.daimat", {
    at: hit.point, normal: hit.normal, on: hit.node,   // on: moves with that node
    size: [0.6, 0.6], turn: 0.4, life: 60, fade: 5 });
kit.wipe(spot, 1);                                     // gone within a second

kit.trail(self, "marks/footprint.daimat", { wet: in_the_puddle, length: 12 });   // every tick
```

`kit.trail` leaves left and right soles in turn; after `length` prints the feet are dry.
Life and fading go by the time of the game, so a replay shows the same marks.

## The pictures

Any material does, so any picture: a PNG of your own with alpha is two lines of `.daimat`. Normal and ORM maps
are optional, and the size does not matter. The alpha of the base colour map says where it covers.

```
daidalos-material 1
base_color_map signs/keep_out.png
```

What the engine ships are only starting points, textures to edit
(docs/DAITEX.md): `blood`, `rust_run`, `slime_streak`, `footprint`, `crack`, `grime`. Signs are drawn
with the nodes `patch` and `text`.

```
dai texture.new template=blood out=marks/blood.daitex
dai texture.bake texture=marks/blood.daitex material=marks/blood.daimat
```

## Limits

- 1024 at a time; the oldest laid by scripts makes room for a new one.
- A decal does not lie on surfaces it sees from the side: turn it, or give each side its own.
- Rays, mirrors of rays and `light.bake` do not see decals; particles, water and slime carry none.
- Laid in the lit pass: no draw call, the price goes with the pixels covered. 200 of them
  cost about 0.3 ms at 1080p (RTX 3060, quality high).

Code: `src/game/decals/`, `src/rhi_vulkan_decals.cpp`, `shaders/include/decals.glsl`.
Tests: `tests/test_decals.cpp`, `tests/agent_decals.py`.
