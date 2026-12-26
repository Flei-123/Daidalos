"""The film walk.film: 15 seconds through the gate and up main street while the lights wake up.

No behaviour runs in a film, so what lamps.js does in the game is written down here as keys."""
import os
import re

GROUPS = {"RoadLights": 1.2, "ArchLights": 1.6, "StreetLights4": 5.0, "StreetLights3": 6.0, "StreetLights0": 7.0,
          "StreetLights1": 7.8, "StreetLights2": 8.5}         # seconds at which a group wakes
STUTTER = [(0, True), (0.12, False), (0.2, True), (0.26, False), (0.55, True)]
CAMERA = """size 1920x1080
fps 30
scene scenes/park.daidalos
effects quality=ultra
shot walk 0 15 warmup=8 fade_in=0.8 fade_out=0.6
  cam.eye 0:0.7,1.7,58 3:0.5,1.75,47 6:0,1.9,32 8:-0.2,2,21 11:0.3,2.1,5 15:0,3.3,-9
  cam.target 0:0,3.2,30 4:0,3.1,22 6.5:-1.6,2.5,14 8.5:1.6,2.4,4 11:0,2.8,-14 15:0,5.2,-40
  cam.lens 24
  cam.shake 0.006
  cam.far 6000
  ParkGate.transform.position 2.4:{shut} 5:{open}
"""


def nodes_of(scene):
    """Every node of a scene file as {key: rest of the line}, with its number under `id`."""
    for number, body in re.findall(r"^node (\d+)\n(.*?)^end$", scene, re.M | re.S):
        node = {"id": number}
        node.update((line.strip() + " ").split(" ", 1) for line in body.splitlines())
        yield {key: value.strip() for key, value in node.items()}


def keys(wakes, on, off):
    return " ".join("%.2f:%s" % (at, value) for at, value in [(0, off)] + [(wakes + d, on if lit else off) for d, lit in STUTTER])


def wake(node, wakes):
    if "light" in node:
        return "  %s.light.intensity ease=hold %s\n" % (node["name"], keys(wakes, node["lpower"], 0))
    return "  %s.material ease=hold %s\n" % (node["name"], keys(wakes, "bulb.daimat", "bulb_off.daimat"))


def write_film(project):
    with open(os.path.join(project, "scenes", "park.daidalos")) as f:
        nodes = list(nodes_of(f.read()))
    named = {node["name"]: node for node in nodes}
    x, y, z = map(float, named["ParkGate"]["pos"].split())
    film = CAMERA.format(shut="%g,%g,%g" % (x, y, z), open="%g,%g,%g" % (x - 4.3, y, z))
    for group, wakes in GROUPS.items():
        film += "".join(wake(node, wakes) for node in nodes if node.get("parent") == named[group]["id"])
    with open(os.path.join(project, "walk.film"), "w") as f:
        f.write(film)
