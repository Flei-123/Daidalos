"""Two films. walk.film: 15 seconds through the gate and up main street while the lights wake up.
visit.film: the same, then the carousel, the theatre, the lake shore and a ride over the park.

Nobody whistles in a film, so lamps.js keeps the lights off: these keys wake them instead."""
import math
import os
import re

import coaster

GROUPS = {"RoadLights": 1.2, "ArchLights": 1.6, "StreetLights4": 5.0, "StreetLights3": 6.0, "StreetLights0": 7.0,
          "StreetLights1": 7.8, "StreetLights2": 8.5}         # seconds at which a group wakes
STUTTER = [(0, True), (0.12, False), (0.2, True), (0.26, False), (0.55, True)]
HEAD = """size 1920x1080
fps 30
scene scenes/park.daidalos
effects quality=ultra look=lamplight
"""
WALK = """shot walk 0 15 warmup=8 fade_in=0.8 fade_out=0.6
  cam.eye 0:0.7,1.7,58 3:0.5,1.75,47 6:0,1.9,32 8:-0.2,2,21 11:0.3,2.1,5 15:0,3.3,-9
  cam.target 0:0,3.2,30 4:0,3.1,22 6.5:-1.6,2.5,14 8.5:1.6,2.4,4 11:0,2.8,-14 15:0,5.2,-40
  cam.lens 24
  cam.shake 0.006
  cam.far 6000
  ParkGate.transform.position 2.4:{shut} 5:{open}
"""
# Name, scene, seconds, tracks. The lights burn from the start.
VISIT = [
    ("carousel", "park", 8, """  cam.eye 0:6.4,1.5,-41 8:12.6,2.6,-49
  cam.target 0:-0.5,2.6,-54 8:-1.5,2.4,-55
  cam.lens 26
  Carousel.transform.rotation ease=linear 0:0,0,0 8:0,-150,0
"""),
    ("theatre", "park", 6, """  cam.eye 0:-5.5,1.6,-65.5 6:3.2,1.9,-69
  cam.target 0:1.5,3.6,-80 6:-0.6,4.4,-80
  cam.lens 24
"""),
    ("shore", "lake", 7, """  cam.eye 0:27,1.5,-7.5 7:39.4,1.9,-16.5
  cam.target 0:36,0.6,-19 7:40,1.2,-46
  cam.lens 26
""")]
RIDE = 20                       # seconds on the coaster, past its top and down the first slope
SEAT = 1.5                      # height of the eyes above the rail


def nodes_of(scene):
    """Every node of a scene file as {key: rest of the line}, with its number under `id`."""
    for number, body in re.findall(r"^node (\d+)\n(.*?)^end$", scene, re.M | re.S):
        node = {"id": number}
        node.update((line.strip() + " ").split(" ", 1) for line in body.splitlines())
        yield {key: value.strip() for key, value in node.items()}


def keys(wakes, on, off):
    return " ".join("%.2f:%s" % (at, value) for at, value in [(0, off)] + [(wakes + d, on if lit else off) for d, lit in STUTTER])


def switch(node):
    """The property that switches a string, a lamp or a bulb, and what it says on and off."""
    if "lights" in node:
        return node["name"] + ".lights.lit", 1, 0
    if "light" in node:
        return node["name"] + ".light.enabled", 1, 0
    return node["name"] + ".material", "bulb.daimat", "bulb_off.daimat"


def wake(node, wakes):
    target, on, off = switch(node)
    return "  %s ease=hold %s\n" % (target, keys(wakes, on, off))


def burn(node):
    return "  %s %s\n" % switch(node)[:2]


def lamps(nodes):
    """What lies below a mark with lamps.js: bulbs and lamps."""
    groups = {node["id"] for node in nodes if "lamps.js" in node.get("script", "")}
    return [node for node in nodes if node.get("parent") in groups]


def ride():
    """The camera along the first two fifths of the track, a little ahead of itself with the eyes."""
    samples = coaster.line()
    seen = samples[4:len(samples) * 2 // 5]
    step = max(1, len(seen) // 40)
    keys_of = {"eye": [], "target": []}
    for k in range(0, len(seen), step):
        ahead = samples[min(len(samples) - 1, 4 + k + 14)][1]
        at = RIDE * math.sqrt(k / len(seen))            # slowly up, fast down
        for track, (x, y, z) in (("eye", seen[k][1]), ("target", ahead)):
            keys_of[track].append("%.2f:%.2f,%.2f,%.2f" % (at, x, y + SEAT, z))
    return "".join("  cam.%s ease=linear %s\n" % (track, " ".join(points)) for track, points in keys_of.items()) + "  cam.lens 20\n  cam.shake 0.01\n"


def scene_nodes(project, scene):
    with open(os.path.join(project, "scenes", scene + ".daidalos")) as f:
        return list(nodes_of(f.read()))


def walk(nodes):
    named = {node["name"]: node for node in nodes}
    x, y, z = map(float, named["ParkGate"]["pos"].split())
    film = WALK.format(shut="%g,%g,%g" % (x, y, z), open="%g,%g,%g" % (x - 4.3, y, z))
    for group, wakes in GROUPS.items():
        film += "".join(wake(node, wakes) for node in nodes if node.get("parent") == named[group]["id"])
    return film


def write_films(project):
    nodes = {scene: scene_nodes(project, scene) for scene in ("park", "lake")}
    start = HEAD + walk(nodes["park"])
    visit = start
    for name, scene, seconds, tracks in VISIT + [("ride", "lake", RIDE, ride())]:
        visit += "shot %s - +%ds scene=scenes/%s.daidalos warmup=3 dissolve=0.6\n%s  cam.far 6000\n" % (name, seconds, scene, tracks)
        visit += "".join(map(burn, lamps(nodes[scene])))
    for name, film in (("walk", start), ("visit", visit)):
        with open(os.path.join(project, name + ".film"), "w") as f:
            f.write(film)
