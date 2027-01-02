# Destruction: collapse, craters, spreading fire

Three independent blocks a behaviour can call. Example: `examples/cooling_tower`.

## Breakable structures

Any node whose children are the pieces. A piece is a box-shaped node (or model) with
**its physics switched off** (`rigidbody.enabled 0`): the structure owns all collision.

```js
kit.breakable.make(scene.find("Tower"), { reserve: 2.5, span: 2 });   // once
kit.breakable.hit(x, y, z, radius, speed);                            // a blow
kit.breakable.stats();   // { standing, fallen, crumbled, waiting, bodies, highest, rubble, dust }
```

Pieces that touch hold each other; those touching the lowest level stand on the ground.
**What a break looks like.** A piece that is a bare box (no model) is shown cracked into
shards when it comes loose, loose bits fly off it and lie on the ground (pictures only), and
dust rises. The dust is copied from an emitter node of yours, best a switched-off one with a
thick shader such as `tools/effects/dust_cloud.glsl` (`ProjectBuilder.dust_cloud`):

```js
kit.breakable.make(scene.find("Tower"), { dust: scene.find("Dust") });
```

Its `emitter.burst` is what one small break raises; without a node the built-in dust is used.

Every 8 ticks the structure is asked again, so a collapse runs in waves:

- a piece carrying more than `reserve` times its intact load is crushed to dust,
- a piece hanging more than `span` steps sideways from its support falls,
- a part whose weight no longer sits over what carries it tips off as a whole.

Falling pieces become at most 32 compound bodies, one new one per tick; above that they
turn to dust. A body that hits hard splits in two.

## Craters

`kit.crater(x, z, radius, depth, soil)` digs a bowl with a torn rim into the terrain: physics,
picture and ground height, with thrown earth and dust, and lays the decal material `soil` over it if named. The files stay as they are and every run starts from them again.

## Wildfire

```js
kit.wildfire.field(x, z, { size: 90, speed: 2, burns: 20, wind: [2, 0], scorch: "scorch.daimat" });
kit.wildfire.ignite(x, z);
kit.wildfire.stats();    // { burning, burnt }   cells of 1.5 m
```

Fire spreads cell by cell, faster downwind, and dies when a cell has burnt. `scorch` is a
material laid as a decal where it has been. It does not set nodes alight: a burning piece
of a model is still a matter of an emitter and `charred` (docs/EFFECTS.md).
