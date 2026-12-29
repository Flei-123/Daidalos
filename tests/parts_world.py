"""A tower for tests and measurements: a lift in a shaft and four furnished
floors, each a scene of its own that loads as a part (docs/STREAMING.md)."""

FLOORS = 4
HEIGHT = 5.0
CABIN = "Cabin"

LIFT = """
var CYCLE = 0;          // ticks between calls, 0: the lift waits to be told
function moveFloors() {
    var floors = [%s];
    if (CYCLE > 0 && game.tick() %% CYCLE === 0)
        kit.liftCall(self, 1 + Math.floor(game.tick() / CYCLE) %% (floors.length - 1));
    kit.share("scene-lift", kit.lift(+self, {floors: floors, speed: 4, accel: 3, doors: []}));
}
"""

# counts the ticks a part's behaviour has run
TICKER = 'function frame() { kit.share("scene-ticks-" + +self, kit.shared("scene-ticks-" + +self, 0) + 1); }'

WALL = [0.62, 0.6, 0.55]
WOOD = [0.45, 0.32, 0.2]


def part_name(k):
    return "Floor%d" % (k + 1)


def part_scene(k):
    return "scenes/floor%d.daidalos" % (k + 1)


def furnish(add, k, props):
    """A room east of the shaft, behind a wall with a doorway; crates, shelves
    behind that wall, a lamp. Positions are local to the part's anchor."""
    tag = part_name(k)
    add(tag + "Slab", [10, 0.4, 14], [7, -0.2, 0], color=WALL)
    for side, z in (("N", -7), ("S", 7)):
        add(tag + "Outer" + side, [10, 4.4, 0.3], [7, 2.2, z], color=WALL)
    add(tag + "OuterE", [0.3, 4.4, 14], [12, 2.2, 0], color=WALL)
    # the inner wall in pieces, as a modular kit would build it
    for i, z in enumerate((-6, -4, -2, 2, 4, 6)):
        add(tag + "Inner%d" % i, [0.3, 4.4, 2], [5, 2.2, z], color=WALL)
    add(tag + "Lintel", [0.3, 1.8, 2], [5, 3.5, 0], color=WALL)
    for i in range(props):
        x, z, y = 6.5 + (i % 5) * 1.1, -6 + (i // 5 % 11) * 1.2, 0.4 + (i // 55) * 0.8
        add(tag + "Box%d" % i, [0.7, 0.8, 0.7], [x, y, z], color=WOOD)
    add(tag + "Crate", [0.8, 0.8, 0.8], [3, 0.4, 2], motion="dynamic", color=[0.7, 0.5, 0.2])
    add(tag + "Lamp", None, [4, 3.6, 0], kind="light", range=12, intensity=2.0)


def build(dai, project, props=40, cycle=0):
    dai.ok("project.create", path=project)

    def adder(scene):
        def add(name, size, position, motion="static", **more):
            if size is not None:
                more["size"] = size
            dai.ok("scene.add", project=project, scene=scene, name=name, position=position,
                   motion=motion, **more)
        return add

    for k in range(FLOORS):
        dai.ok("scene.create", project=project, scene=part_scene(k))
        furnish(adder(part_scene(k)), k, props)
        dai.ok("script.write", project=project, scene=part_scene(k), path="ticker.js", source=TICKER,
               attach=part_name(k) + "Lintel")
    main = adder("scenes/main.daidalos")
    main(CABIN, [3, 0.3, 3], [0, -0.15, 0], motion="kinematic", color=[0.3, 0.32, 0.35])
    main("Camera", None, [0, 1.7, 1], kind="camera")
    main("Base", [30, 0.4, 30], [0, -3, 0], color=WALL)
    for side, x, z, size in (("W", -1.8, 0, [0.3, 24, 4]), ("N", 0, -1.8, [3.4, 24, 0.3])):
        main("Shaft" + side, size, [x, 10, z], color=WALL)
    for k in range(FLOORS):
        main(part_name(k), None, [0, k * HEIGHT, 0], kind="empty",
             props={"part.file": part_scene(k)})
    floors = ", ".join('{name: "%d", y: %g, part: "%s"}' % (k + 1, k * HEIGHT - 0.15, part_name(k))
                       for k in range(FLOORS))
    script = LIFT.replace("var CYCLE = 0;", "var CYCLE = %d;" % cycle) % floors
    dai.ok("script.write", project=project, scene="scenes/main.daidalos", path="lift.js",
           source=script, attach=CABIN)
