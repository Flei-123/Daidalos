# Power and darkness

A power grid written into the scene: generators, fuses, cables and consumers.
When a branch loses power everything on it goes out through one input, lamps
with their glowing parts and their baked light included.

## The grid is node values

| property | |
|---|---|
| `power.supply` | a generator: watts it can give |
| `power.from` | the name of the node that feeds this one (the cable) |
| `power.fuse` | watts it carries; more and it trips |
| `power.load` | watts a consumer takes |
| `power.off` | 1 = switched off, itself and all behind it |
| `power.delay` | seconds it stays up after its feed went: floors go dark one by one |
| `power.start` | seconds it flickers when power comes back |
| `power.battery` | seconds it lasts without its feed; refills four times slower |
| `power.emergency` | 1 = works only while the feed is gone, from the battery |

A node with `power.from` or `power.supply` is on the grid. Every other node is
always powered, and a node below a grid node shares its fate. Demand is added up
from the consumers towards the generator; the fuse deepest down trips first.

    add Generator  power.supply=2000
    add "Fuse 2"   power.from=Generator power.fuse=600 power.delay=0.5
    add Lamp       kind=light power.from="Fuse 2" power.load=20 power.start=1

## Behaviours

    kit.powered(n)              // the one input of every consumer
    function powerChanged() {}  // on the node or below it, when that answer flips
    kit.power.set(n, false);    // a switch
    kit.power.route(n, "Fuse 1");
    kit.power.reset(n);         // a tripped fuse back in
    kit.power.tripped(n), kit.power.demand(n), kit.power.battery(n), kit.power.level(n)

A door, pump or lift does `if (!kit.powered(self)) return;`, no special case per
device. From C++: `daigame::node_powered(node)`, `power_level(node)`.

What the engine switches off by itself: the node's lamp, glowing materials and
`emissive` shapes, glowing glass, lamp strings, screens. Reflection boxes keep the
pictures they took with the lamps on.

## Baked light

Lamps and glowing things are baked and dimmed in groups: `light.group`, else the
`power.from` that feeds them (emergency lamps: `"<feed> emergency"`). Set
`light.group` on lamps that are not on the grid but should die with their echo.
See docs/LIGHTING.md.

## Flashlight

    function frame() { kit.flashlight(scene.find("Torch"), {key: "f", seconds: 300}); }

The node is a spot lamp. `light.pattern` (0..1) is how much of its glass shows in
the beam; the battery empties while it is on and it stutters below `low`.
`kit.flashlight.refill(n, seconds)` gives it more.

## Eyes

    function frame() { kit.eyes(self, {strength: 1, dark: 5, bright: 0.6}); }

The exposure follows the light at that node: `dark` and `bright` are the seconds
it takes. Off unless asked for, `strength: 0` switches it off again, films ignore
it unless `films: true`. The brightness is worked out from the lamps and the
surroundings, not from the picture, and walls are not counted.

Example: `examples/power/scene.py` (60 lamps, three floors). Tests:
`tests/test_power.cpp`, `tests/agent_power.py`.
