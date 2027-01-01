"""Walls, rooms and working things as plain shapes: what the places of the park are built of.

Metres, Y up, north is -Z. Plain grey is scenery; everything the player can use has a
colour of its own (USE, KEY, HIDE), so a grey-box can be read without being told."""
import contextlib
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
from project_builder import ProjectBuilder  # noqa: E402

WALL, DARK, FLOOR = [0.52, 0.53, 0.56], [0.3, 0.31, 0.34], [0.36, 0.36, 0.38]
SNOW = [1, 1, 1]            # a colour tints the material: any other would set the floors off from the terrain
WOOD, RED, TEAL, CREAM = [0.42, 0.33, 0.26], [0.62, 0.16, 0.13], [0.13, 0.45, 0.46], [0.8, 0.74, 0.6]
USE, KEY, HIDE = [0.95, 0.45, 0.08], [1.0, 0.8, 0.1], [0.45, 0.25, 0.6]
WARM = [1, 0.72, 0.4]

BODY = [0.5, 0.4, 0.5]                  # a capsule, 0.9 m with its ends: no higher than a ducked player
STAND = 0.45                            # its origin above the floor
EYES = 1.1
THICK = 0.3
UPRIGHT = 40             # rigidbody.freeze: does not tip over x and z
LOWEST = -0.85           # the bulbs in the middle of a garland
GARLAND = 12.0                          # metres a span is when it hangs SAG low
SAG, BULB_APART = 0.75, 0.4
GLOW, GLOW_STRENGTH = [1.0, 0.36, 0.07], 2.4      # as bulb.daimat


def attach(script, **values):
    """A behaviour with its fields, as a scene stores it."""
    fields = ",".join("%s=%s" % (name, value) for name, value in values.items())
    return script + ("{%s}" % fields if fields else "")


class Place(ProjectBuilder):
    """One scene of the park."""

    HIDDEN = {"renderer.enabled": 0}

    def __init__(self, project, scene):
        super().__init__(project, scene)
        self.skin = {}                  # what blocks wear at the moment
        self.depth = 0.0                # metres things are put lower at the moment

    @contextlib.contextmanager
    def wearing(self, props):
        """Blocks made inside get these props: a material, or HIDDEN where models stand around the plain shape."""
        before, self.skin = self.skin, props
        yield
        self.skin = before

    @contextlib.contextmanager
    def lowered(self, metres):
        """Everything placed inside lies that much deeper: what is seen from above, built where the visitor walks elsewhere."""
        self.depth += metres
        yield
        self.depth -= metres

    def add(self, name, **more):
        if self.depth and "position" in more and "parent" not in more:
            x, y, z = more["position"]
            more["position"] = [x, y - self.depth, z]
        super().add(name, **more)

    # ---- scenery

    def block(self, name, size, position, color=WALL, **more):
        self.add(name, size=size, position=position, color=color, motion=more.pop("motion", "static"),
                 props={**self.skin, **more.pop("props", {})}, **more)

    def ornament(self, name, size, position, color=WALL, **more):
        """Seen, but nobody bumps into it."""
        self.add(name, size=size, position=position, color=color,
                 props={"rigidbody.enabled": 0, **self.skin, **more.pop("props", {})}, **more)

    def model(self, name, recipe, position, turn=0, scale=1.0, part="", tilt=0, **more):
        """A model of examples/models without a body; `part` names some of its materials."""
        self.models([recipe])
        asset = "models/%s.glb%s" % (recipe.split("/")[-1], "#" + part if part else "")
        self.add(name, size=[scale] * 3, position=position, rotation=[0, turn, tilt],
                 props={"node.asset": asset, "rigidbody.enabled": 0, "renderer.enabled": 1, **more.pop("props", {})}, **more)

    def dress(self, name, recipe, down=0.0, turn=0, scale=1.0):
        """A model in the place of a hidden block, `down` metres below its middle."""
        self.model(name + "Model", recipe, [0, -down, 0], turn, scale, parent=name)

    def wall(self, name, start, end, height=3.0, gaps=(), color=WALL, base=0.0, lintel=2.2):
        """A straight wall along x or z. Each gap: (metres from its start, width)."""
        length = math.dist(start, end)
        along = [(end[0] - start[0]) / length, (end[1] - start[1]) / length]

        def piece(part, a, b, low, high):
            if b - a < 0.01 or high - low < 0.01:
                return
            middle = (a + b) / 2
            size = [abs(along[0]) * (b - a) or THICK, high - low, abs(along[1]) * (b - a) or THICK]
            self.block("%s%s" % (name, part), size, [start[0] + along[0] * middle, base + (low + high) / 2,
                                                     start[1] + along[1] * middle], color)

        at = 0.0
        for i, (begin, width) in enumerate(sorted(gaps)):
            piece("_%d" % i, at, begin, 0, height)
            piece("_over%d" % i, begin, begin + width, lintel, height)
            at = begin + width
        piece("_end", at, length, 0, height)

    def room(self, name, x0, x1, z0, z1, height=3.0, color=WALL, roof=True, ceiling=(DARK, {}), **gaps):
        """Four walls; gaps: north=[(from the west, width)], west=[(from the north, width)] and so on.
        `ceiling`: its colour, and what it wears if not the same as the walls."""
        self.wall(name + "North", [x0, z0], [x1, z0], height, gaps.get("north", ()), color)
        self.wall(name + "South", [x0, z1], [x1, z1], height, gaps.get("south", ()), color)
        self.wall(name + "West", [x0, z0], [x0, z1], height, gaps.get("west", ()), color)
        self.wall(name + "East", [x1, z0], [x1, z1], height, gaps.get("east", ()), color)
        if roof:
            self.block(name + "Roof", [x1 - x0 + THICK, 0.2, z1 - z0 + THICK], [(x0 + x1) / 2, height + 0.1, (z0 + z1) / 2],
                       ceiling[0], props=ceiling[1])

    def floor(self, name, west, east, north, south, color=FLOOR):
        self.block(name, [east - west, 1, south - north], [(west + east) / 2, -0.5, (north + south) / 2], color)

    # ---- what works

    def mark(self, name, position, script=None):
        """A named spot without a body."""
        self.add(name, kind="empty", position=position, **({"script": script} if script else {}))

    def door(self, name, size, position, slide, color=RED, script="door.js", **values):
        """Slides aside by `slide` metres; the fields are those of the behaviour."""
        self.block(name, size, position, color, motion="kinematic",
                   script=attach(script, sx=slide[0], sy=slide[1], sz=slide[2], **values))

    def thing(self, name, size, position, script, color=USE, **values):
        self.block(name, size, position, color, script=attach(script, **values))

    def spot(self, name, position, script, size=(0.3, 0.2, 0.3), **values):
        """Something to use on what already stands there: no shape of its own, so nothing more is drawn."""
        with self.wearing(self.HIDDEN):
            self.thing(name, list(size), position, script, **values)

    def scare(self, name, position, after, **values):
        """A fright that happens once; see scare.js."""
        self.mark(name, position, attach("scare.js", after=after, **values))

    def hideout(self, name, position, back):
        """A cupboard with an open front. `back`: which side its rear is on, [x, z]."""
        x, z = position
        self.mark(name, [x, STAND, z], attach("hideout.js"))
        self.model(name + "Model", "park_kit/locker", [x, 0, z], turn=math.degrees(math.atan2(-back[0], -back[1])))
        side = [abs(back[1]), abs(back[0])]
        depth = [abs(back[0]), abs(back[1])]
        with self.wearing(self.HIDDEN):
            self.block(name + "Rear", [0.1 + side[0] * 0.9, 2.1, 0.1 + side[1] * 0.9],
                       [x + back[0] * 0.45, 1.05, z + back[1] * 0.45], HIDE)
            for i in (-1, 1):
                self.block("%sSide%d" % (name, i), [0.08 + depth[0] * 0.8, 2.1, 0.08 + depth[1] * 0.8],
                           [x + side[0] * 0.47 * i, 1.05, z + side[1] * 0.47 * i], HIDE)

    def television(self, name, position, turn=0, parent=None, motion="static"):
        """A tube television; tilly.js decides which one is on. With a `parent` or a dynamic
        `motion` the screen hangs on its case and goes wherever that goes."""
        case = name + "Case"
        attached = parent is not None or motion != "static"
        self.add(case, size=[0.72, 0.62, 0.5], position=position, rotation=[0, turn, 0], color=WOOD, motion=motion,
                 props={**self.skin, **self.HIDDEN}, **({"parent": parent} if parent else {}))
        self.dress(case, "park_kit/tube_television")
        away = math.radians(turn)
        front = [position[0] + math.sin(away) * 0.27, position[1], position[2] + math.cos(away) * 0.27]
        place = {"parent": case, "position": [0, 0, 0.27]} if attached else {"position": front, "rotation": [0, turn, 0]}
        self.add(name, size=[0.6, 0.46, 0.03], color=[0.02, 0.02, 0.03], tag="television",
                 props={"rigidbody.enabled": 0, "screen.enabled": 1, "screen.source": "Tilly", "screen.tube": 1,
                        "screen.width": 320, "screen.height": 240, "screen.fps": 12, "screen.background": [0.05, 0.06, 0.08],
                        "screen.brightness": 0}, **place)

    def bulbs(self, name, start, end, lamp=11, script="lamps.js", **values):
        """A garland with one real lamp of the brightness `lamp` below its middle, asleep until a whistle or a flag."""
        middle = [(a + b) / 2 for a, b in zip(start, end)]
        self.mark(name, middle, attach(script, **values))
        self.string(name + "Glass", [start, end], middle, parent=name)
        if lamp:
            self.add(name + "Lamp", kind="light", position=[0, LOWEST, 0], intensity=lamp, range=15, parent=name,
                     props={"light.color": WARM})

    def litter(self, name, start, end, width, per_metre, seed):
        """What people dropped and the wind left along a way; start and end are x, z."""
        self.add(name, kind="dirt", props={"dirt.points": "%g,%g %g,%g" % (*start, *end), "dirt.width": width,
                                           "dirt.litter": per_metre, "dirt.mud": 0, "dirt.puddles": 0,
                                           "dirt.ruts": 0, "dirt.seed": seed})

    def string(self, name, hooks, middle=(0, 0, 0), parent=None):
        """Bulbs on a wire between the hooks, which hang through like real ones; hooks are places of the scene."""
        points = " ".join(",".join("%.2f" % (a - b) for a, b in zip(hook, middle)) for hook in hooks)
        span = math.dist(hooks[0], hooks[1])
        where = {"parent": parent} if parent else {"position": list(middle)}
        self.add(name, kind="lights", props={"lights.points": points, "lights.sag": round(SAG * span / GARLAND, 2),
                                             "lights.spacing": BULB_APART, "lights.color": GLOW,
                                             "lights.brightness": GLOW_STRENGTH, "lights.lamps": 0}, **where)

    def lit(self, group, model, offset, turn=0, scale=1.0, part="bulb", number=0):
        """The glass of a model's lamps, which `group` (a mark with lamps.js) switches."""
        self.model("%sGlass%d" % (group, number), "park_kit/" + model, offset, turn, scale, part=part, parent=group,
                   props={"material": "bulb.daimat"})

    def lamp(self, name, position, intensity=5, reach=9, color=WARM, **props):
        self.add(name, kind="light", position=position, intensity=intensity, range=reach,
                 props={"light.color": color, **{key.replace("_", "."): value for key, value in props.items()}})

    def pin(self, number, position):
        """One of the twelve enamel pins."""
        with self.wearing(self.HIDDEN):
            self.thing("Pin%d" % number, [0.12, 0.12, 0.05], position, "key.js", KEY, item="pin %d" % number, text="@take.pin", extra="true")
        self.dress("Pin%d" % number, "park_kit/enamel_pin")

    def note(self, number, position):
        """One of the six papers; nobody has to read them."""
        with self.wearing(self.HIDDEN):
            self.thing("Note%d" % number, [0.3, 0.02, 0.22], position, "note.js", CREAM, words="@note.%d" % number)
        self.dress("Note%d" % number, "park_kit/note_paper")

    def glimpse(self, name, position, watched_from, **values):
        """The other one, for a moment and far off; see glimpse.js. `watched_from`: where one must stand, x and z."""
        self.models(["park/parade"])
        self.mark(name + "From", [watched_from[0], STAND, watched_from[1]])
        self.add(name, kind="empty", position=[position[0], 0, position[1]],
                 script=attach("glimpse.js", **{"from": name + "From"}, **values),
                 props={"node.asset": "models/parade.glb", "renderer.enabled": 1})

    # ---- what every scene has

    def inhabitants(self, start, facing=0, light="dusk"):
        """The player, the camera, the chapter, and the one on the screens, far below the ground."""
        self.add("Player", kind="capsule", size=BODY, position=[start[0], STAND, start[1]],
                 rotation=[0, facing, 0], motion="dynamic", script="player.js", props={"renderer.enabled": 0})
        self.add("Eyes", kind="camera", position=[start[0], STAND + EYES, start[1]], rotation=[0, facing, 0], tag="MainCamera",
                 props={"camera.fov": 68})
        # held a little low and right, so that near things are not lit from the eye itself
        self.add("Torch", kind="light", light="spot", position=[0.18, -0.16, 0], parent="Eyes", intensity=5, range=16,
                 props={"light.color": TORCH, "light.enabled": 0})
        self.mark("Chapter", [0, 0, 0], "chapter.js")
        self.mark("Mood", [0, 0, 0], "mood.js")
        self.screen_star("tilly.js")
        self.daylight(light)

    def screen_star(self, script=None):
        """The one on the screens stands far below the ground; `script` decides what she does, a film keys it."""
        self.models(["park/tilly"])
        self.add("Tilly", kind="empty", position=[0, -60, 0], **({"script": script} if script else {}),
                 props={"node.asset": "models/tilly.glb", "renderer.enabled": 1})
        self.lamp("TillyLamp", [0.8, -58.2, 2], 5, 6)

    def daylight(self, light):
        surroundings, sky = LIGHTS[light]
        self.add("Surroundings", kind="empty", props={"environment": surroundings})
        if sky:
            self.add("Dusk", kind="light", light="sun", look_at=[-0.5, 0.45, -0.6], intensity=0.35,
                     props={"light.color": [0.45, 0.6, 1.0]})
            self.add("Sky", kind="sky", props=sky)

    def parade(self, position, facing=0, **values):
        """The other one. Its body is a post the walls stop; what is seen hangs below it."""
        self.models(["park/parade"])
        self.add("Parade", kind="capsule", size=[0.7, 1.2, 0.7], position=[position[0], 0.95, position[1]],
                 rotation=[0, facing, 0], motion="dynamic", script=attach("parade.js", **values),
                 props={"renderer.enabled": 0, "rigidbody.freeze": UPRIGHT})
        self.add("ParadeModel", kind="empty", position=[0, -0.95, 0], rotation=[0, 180, 0], parent="Parade",
                 props={"node.asset": "models/parade.glb", "renderer.enabled": 1})
        self.add("ParadeLamp", kind="light", position=[0, 1.2, -0.5], intensity=1.2, range=5, parent="Parade",
                 props={"light.color": WARM, "light.flicker": 0.3})


TORCH = [1.0, 0.93, 0.82]
DUSK = ("sky=0.075,0.11,0.21 ground=0.06,0.07,0.11 ambient=0.75 exposure=1.25 fog=0.004 fog_color=0.05,0.07,0.13 "
        "shadow_extent=60")
INDOORS = "sky=0.05,0.055,0.07 ground=0.04,0.04,0.045 ambient=1.0 exposure=2.2 fog=0 shadow_extent=40"
SKY = {"sky.sunward": "0:0.36,0.17,0.13;0.06:0.22,0.14,0.15;0.2:0.06,0.08,0.17;1:0.012,0.02,0.06",
       "sky.away": "0:0.05,0.06,0.11;0.2:0.03,0.045,0.1;1:0.012,0.02,0.06", "sky.clouds": 0.2, "sky.stars": 0.5,
       "sky.glowBegins": 85, "sky.glowFull": 10}
VALLEY = DUSK.replace("fog=0.004", "fog=0.0003 ground_fog=0.0012 ground_fog_height=30").replace("shadow_extent=60", "shadow_extent=70").replace("exposure=1.25", "exposure=1.55")
# Mountains hide the horizon: the last light has to reach above them.
VALLEY_SKY = dict(SKY, **{"sky.sunward": "0:0.40,0.17,0.12;0.25:0.34,0.15,0.13;0.45:0.17,0.11,0.17;0.7:0.05,0.07,0.16;1:0.015,0.025,0.07"})
# The mist lies on the water, the summits stand clear of it.
LAKE = VALLEY.replace("ground_fog=0.0012 ground_fog_height=30", "ground_fog=0.010 ground_fog_height=14").replace("fog_color=0.05,0.07,0.13", "fog_color=0.055,0.075,0.13")
LIGHTS = {"lake": (LAKE, VALLEY_SKY), "dusk": (DUSK, SKY), "valley": (VALLEY, VALLEY_SKY), "indoors": (INDOORS, None), "window": (INDOORS, SKY)}
