# Moving floors and the parts built on them

## Riding
Whoever stands on a body physics does not simulate goes where it goes: move it by
position, rotation or (kinematic) velocity. Players (`kit.stride`, `kit.walk`,
`kit.firstPerson`), creatures and loose crates ride alike. A jump keeps the
floor's speed; `body.getVel` / `setVel` stay relative to the floor.

Move floors in `moveFloors()`: it runs before `frame()`, so riders and cameras are
already in place. A floor moved in `frame()` is carried too, but a camera placed
earlier in that tick lags by one tick. A step of more than 2 m in a tick is a
teleport and takes nobody along.

A heading a script keeps itself needs `physics.groundTurn(n)` added to it
(`kit.firstPerson` does). `physics.moved(n)` answers the metres `[x, y, z]` a walker came by
itself in the last tick, whatever its floor did; a wall in the way shows there. `physics.load(n)` answers `{count, speed}` of what
stands on a node.

## Lift
```js
function moveFloors() {
    kit.lift(self, {
        floors: [{ name: "Deck", y: 0, button: scene.find("CallDeck"), doors: [] },
                 { name: "Level 1", y: -65, button: scene.find("CallDeep") }],
        buttons: [{ node: scene.find("ButtonDeep"), floor: 1 }],
        doors: [{ node: scene.find("CabinDoor"), slide: [1.6, 0, 0] }],
        stop: scene.find("RedButton"), display: [scene.find("FloorSign")],
        speed: 6, accel: 1.5, powered: kit.flag("lift-power") });
}
```
`y` is the height of the node the script is on. A lift fed by the power grid
(`power.from`, `power.load`, docs/POWER.md) asks `kit.powered` itself; `powered: false`
cuts it too. Without power it brakes and the buttons are dead. From other behaviours: `kit.liftCall(node, floor)`,
`kit.liftStop(node, on)`. Cabin walls can be children of that node.

## Gangway and stairs
```js
function moveFloors() { kit.gangway(self, [p0, p1, p2, p3], { sag: 0.05, sway: 0.06, axis: [1, 0, 0] }); }
```

## Doors, hatches, valves, crowbar
- `kit.door(n, { hinge: { axis: "y", degrees: 100 } })` swings about its node; a
  hatch is the same about `"x"`, with the panel as a child beside the hinge.
- `kit.door(n, { needs: "crowbar", hold: 2, text: "Pry open" })` is prying.
- `kit.valve(n, { seconds: 3, turns: 2, flag: "flooded" })` in `frame()`.

## Floating
Set `float.enabled` on a node with a body; `float.buoyancy` (6, spring 1/s²),
`float.damping` (1.5, 1/s), `float.draft` (0.5, share below the surface). A
static or kinematic node is a boat that can be boarded; a dynamic one is a loose
barrel that also hits things. Steer a boat by setting its x and z in `moveFloors()`
(or from a film): the water only decides how high it rides and how it leans. The
surface is `daigame::water_height`.

## Parts of moving bodies
A child without its own simulation (static, or a trigger) below a dynamic or
kinematic body follows it and never collides with it. At most 30 such assemblies
per scene have a collision group of their own.
