#!/usr/bin/env python3
"""cad.* commands and kit.cad scripts through the agent tool, files read back.

    python3 tests/agent_cad.py [build/dai]        (also part of tests/test_agent.py)

With FREECADCMD=/path/to/freecadcmd every STEP file is also opened in FreeCAD and
checked there (valid closed solid, volume, no geometry errors)."""
import json
import math
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BRACKET = str(ROOT / "examples" / "cad" / "bracket.json")
FLANGE = str(ROOT / "examples" / "cad" / "flange.js")
HINGE = str(ROOT / "examples" / "cad" / "hinge.js")


def near(got, want, relative=1e-5):
    return abs(got - want) <= relative * abs(want)


def stl_volume(path):
    data = Path(path).read_bytes()
    total = 0.0
    for t in range(struct.unpack_from("<I", data, 80)[0]):
        v = struct.unpack_from("<9f", data, 84 + t * 50 + 12)
        a, b, c = v[0:3], v[3:6], v[6:9]
        total += sum(a[i] * (b[(i + 1) % 3] * c[(i + 2) % 3] - b[(i + 2) % 3] * c[(i + 1) % 3]) for i in range(3))
    return total / 6


FREECAD_PROBE = """
import json, Part
out = {}
for path in %r:
    shape = Part.Shape()
    shape.read(path)
    try:
        shape.check(True)
        errors = ""
    except Exception as e:
        errors = str(e)[:200]
    out[path] = {"valid": shape.isValid(), "solids": len(shape.Solids), "errors": errors,
                 "closed": all(s.isClosed() for s in shape.Solids), "volume": sum(s.Volume for s in shape.Solids)}
open(%r, "w").write(json.dumps(out))
"""


def freecad(check, folder, volumes):
    program = os.environ.get("FREECADCMD")
    if not program:
        print("  (no FREECADCMD: STEP files are not opened in FreeCAD)")
        return
    probe, answer = folder / "probe.py", folder / "freecad.json"
    probe.write_text(FREECAD_PROBE % (list(volumes), str(answer)))
    subprocess.run([program, str(probe)], capture_output=True, timeout=600)
    check(answer.exists(), "FreeCAD ran")
    for path, seen in (json.loads(answer.read_text()) if answer.exists() else {}).items():
        name = Path(path).name
        check(seen["valid"] and seen["closed"] and seen["solids"] == 1, "%s is one valid solid in FreeCAD" % name)
        check(not seen["errors"], "%s passes FreeCAD's geometry check: %s" % (name, seen["errors"]))
        check(near(seen["volume"], volumes[path]), "%s volume in FreeCAD %f" % (name, seen["volume"]))


def part_commands(dai, check, folder, volumes):
    step, stl = str(folder / "bracket.step"), str(folder / "bracket.stl")
    built = dai.raw("cad.build", part=BRACKET, save=[step, stl])
    check(built["ok"], "cad.build: %s" % built.get("error"))
    if not built["ok"]:
        return
    data = built["data"]
    volumes[step] = data["volume_mm3"]
    check(near(data["mass_g"], data["volume_mm3"] * 0.0027), "mass from the material")
    check(near(stl_volume(stl), data["volume_mm3"], 0.005), "the STL holds the part's volume")
    check(data["size_mm"] == [60, 40, 20], "box %s" % data["size_mm"])
    wider = dai.raw("cad.build", part=BRACKET, set={"width": 80})
    # Twenty more millimetres of an 8 x 40 plate, less its chamfered and filleted rims.
    check(wider["ok"] and wider["data"]["size_mm"][0] == 80 and
          6300 < wider["data"]["volume_mm3"] - data["volume_mm3"] < 6400, "a changed dimension rebuilds the part")
    check(not dai.raw("cad.build", part=BRACKET, set={"nope": 1})["ok"], "unknown parameter")


def script_commands(dai, check, folder, volumes):
    built = dai.raw("cad.build", script=FLANGE, dir=str(folder))
    check(built["ok"], "cad.build script: %s" % built.get("error"))
    if built["ok"]:
        flange = built["data"]["parts"][-1]
        volumes[str(folder / "flange.step")] = flange["volume_mm3"]
        check(near(stl_volume(folder / "flange.stl"), flange["volume_mm3"], 0.005), "the flange's STL")
    script = folder / "loop.js"
    script.write_text("""
var p = kit.cad.part("spacer", { params: { h: 1 } });
p.extrude({ height: "h", sketch: { shapes: [ kit.cad.circle(0, 0, 20), kit.cad.circle(0, 0, 8) ] } });
var h = 1;
while (p.measure({ h: h }).volume_mm3 < 2000) h++;
p.save("spacer.step", { h: h });
""")
    looped = dai.raw("cad.build", script=str(script))
    wanted = math.pi * (100 - 16) * 8
    check(looped["ok"] and near(looped["data"]["parts"][-1]["volume_mm3"], wanted),
          "a script decides by measuring: %s" % looped.get("error"))
    script.write_text('kit.cad.part("x").extrude({height:1,sketch:{shapes:[kit.cad.rect(0,0,1,1)]}}).save("../x.stl");')
    escaped = dai.raw("cad.build", script=str(script))
    check(not escaped["ok"] and "output folder" in escaped["error"]["message"], "save stays in its folder")


def assembly_commands(dai, check, folder):
    built = dai.raw("cad.build", script=HINGE, dir=str(folder))
    check(built["ok"], "cad.build assembly: %s" % built.get("error"))
    if not built["ok"]:
        return
    hinge = built["data"]["parts"][-1]
    check(hinge["placed_parts"] == 3 and hinge["overlaps"] == [], "the hinge's parts do not run into each other: %s" % hinge)
    text = (folder / "hinge.step").read_text()
    check(text.count("MANIFOLD_SOLID_BREP(") == 3 and text.count("NEXT_ASSEMBLY_USAGE_OCCURRENCE(") == 3, "three placed solids in the STEP file")
    check((folder / "hinge.glb").read_bytes()[:4] == b"glTF", "a GLB beside it")


def render(dai, check, folder):
    picture = folder / "bracket.png"
    seen = dai.raw("cad.render", part=BRACKET, out=str(picture), width=320, height=240)
    check(seen["ok"] and picture.exists() and picture.stat().st_size > 3000, "cad.render: %s" % seen.get("error"))


def cad_checks(dai, check, folder):
    folder = Path(folder).resolve()
    folder.mkdir(parents=True, exist_ok=True)
    volumes = {}
    part_commands(dai, check, folder, volumes)
    script_commands(dai, check, folder, volumes)
    assembly_commands(dai, check, folder)
    render(dai, check, folder)
    freecad(check, folder, volumes)


if __name__ == "__main__":
    import test_agent

    agent = test_agent.Dai()
    with tempfile.TemporaryDirectory() as scratch:
        cad_checks(agent, test_agent.check, scratch)
        agent.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)
