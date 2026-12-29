# Under water: diving, flooding rooms, leaks

The surface from above is docs/SEA.md (and the lake of `water`). This is everything else:
the view under it, rooms that hold water or keep it out, doors, pumps, swimming.

## The view

Nothing to switch on. With the eye near or below water, or a room with water in the scene,
one pass draws: colour and murk by distance and depth, the line across the picture when the
eye is half in (waves included), the surface from below, light patterns and drifting specks.

| Field (on a `water` node or a room) | |
|---|---|
| `water.color`, `water.deepColor` | what far water looks like near the surface and far down |
| `water.deepAt` | metres down at which it is all the deep colour (open water) |
| `water.clarity` | metres one can see |
| `water.motes` | 0..1, specks |
| `water.caustics` | 0..1, dancing light on what is below |

## Rooms

A node with `room.size` (metres, around the node, axis aligned) is a room. It is dry until
water is in it, below sea level too: the open water ends at its walls. So a lab, a glass
cabin or a lift cabin (the box moves with its node) stays dry. `room.water` is the metres
above its floor at the start. At most 16 rooms nearest to the eye are drawn.

## Openings and pumps

A node with `opening.a` is a door, hatch or hole, standing where the node is:

| Field | |
|---|---|
| `opening.a`, `opening.b` | names of rooms; `b` empty = the open water outside. While a named room is not there (its part is not loaded) the opening lets nothing through; pumps likewise |
| `opening.size` | width, height |
| `opening.open` | 0 shut and tight .. 1 |
| `opening.holds` | newtons of water above which a shut one is `held` |
| `pump.from`, `pump.to`, `pump.rate` | rooms (`to` empty = away), m^3/s; needs power (docs/POWER.md) |

Water runs through an opening as through a hole (Torricelli) until both sides are level.
The engine does not lock doors: the game asks `water.opening(n).held` before it opens one.
Bodies with `float.enabled` float in rooms as in the sea.

## In a script

```js
water.depth([x, y, z])        // metres below the surface, null where there is none
water.room(n)                 // metres of water in a room; water.room(n, metres) sets it
water.opening(n)              // { flow, load, held }
kit.leak(self, { pane: glass });   // every tick on an opening node of kind=jet
```

`kit.leak` runs the jet (an emitter leaving along its +y) as fast as the water is pushed
through and cracks the pane (docs/GLASS.md). Lay a `kit.decal` for damage that stays.

## Swimming and breath

`kit.walk` and `kit.firstPerson` swim by themselves in water above the chest: W goes where
one looks, Space up, C down, without keys one rises slowly and floats with the head out.

```js
kit.firstPerson(self, { camera: eyes, dive: {
    speed: 1.8, air: 30, lowAir: 10, recover: 8, rise: 0.15,
    breath: function (what, state) { /* "under", "surfaced", "low", "out" */ } } });
kit.breath(self)              // { air, full, under, low, out }
```

What running out of air does is the game's business.

## Sound

While the camera is under water the mix state `underwater` of the project's bank is on
(docs/SOUND.md); declare it to dull the buses. `state.events` lists the changes.

## Limits

- Rooms are boxes. Water in them is level and does not slosh.
- A pane or wall does not keep water out by itself: the room's box does.
- Creatures do not swim.

Code: `src/game/flood/`, `src/rhi_vulkan_underwater.cpp`, `shaders/underwater.frag`,
`include/kit/{swim,leak}.inl`. Tests: `tests/agent_diving.py`, `tests/agent_swim.py`.
