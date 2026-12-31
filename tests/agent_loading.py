"""The first load of a scene with big pictures (src/game/loading.cpp, src/gputex/ahead.cpp): the
shipped runtime keeps its loading picture moving while they are decoded and compressed, and side
by side they come out exactly as one after another.

    DAI=build/dai python3 tests/agent_loading.py <out folder>

The runtime draws its loading pictures without a window too and logs the longest gap between two.
"""
import os
import random
import re
import struct
import subprocess
import zlib

from agent_scene_memory import add_scene, colors, write_glb

EDGE = 2048                 # one of these takes far longer to compress than the gap allowed
MODELS = 3
PICTURES_PER_MODEL = 2
IDLE_GAP_MS = 100.0
# On a busy machine the thread that draws waits for a core; what it must not do at all, compress,
# is counted instead of timed.
BUSY_GAP_MS = 1500.0
REPORT = re.compile(r"loading: (\d+) pictures in ([\d.]+) s, longest gap (\d+) ms, (\d+) textures made beside")


def noise_png(seed):
    """Different in every pixel: nothing for an encoder to take a short cut with."""
    source = random.Random(seed)
    rows = b"".join(b"\x00" + source.randbytes(EDGE * 3) for _ in range(EDGE))
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", EDGE, EDGE, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 1)) + chunk(b"IEND", b""))


def build_gallery(dai, project):
    dai.ok("project.create", path=project)
    assets = os.path.join(project, "assets")
    os.makedirs(assets, exist_ok=True)
    for model in range(MODELS):
        pictures = [noise_png(10 * model + i) for i in range(PICTURES_PER_MODEL)]
        write_glb(os.path.join(assets, "wall%d.glb" % model), colors(4, model * 0.3), pictures)
    with open(os.path.join(assets, "floor.png"), "wb") as f:     # and one of a project material
        f.write(noise_png(99))
    with open(os.path.join(assets, "floor.daimat"), "w") as f:
        f.write("daidalos-material 1\ncolor 0.9 0.4 0.2\nbase_color_map floor.png\n")
    add_scene(dai, project, "main", "wall0.glb", extra=[
        dict(name="Wall%d" % m, motion="static", props={"node.asset": "wall%d.glb" % m}, position=[0, -0.9 * m, 0])
        for m in range(1, MODELS)] + [
        dict(name="Floor", size=[1, 1, 1], position=[1.6, 0, 0], motion="static", props={"material": "floor.daimat"})])


def first_load(runtime, project, out_dir, name, threads=None):
    """(longest gap in ms, seconds, pictures, made beside), the shot and the cache of a first load."""
    cache = os.path.join(out_dir, name + "-cache")
    shot = os.path.join(out_dir, name + ".ppm")
    env = dict(os.environ, DAI_TEXTURE_CACHE=cache)
    env.pop("DAI_THREADS", None)
    if threads:
        env["DAI_THREADS"] = str(threads)
    ran = subprocess.run([runtime, project, "--headless", "1", "--shot", shot, "--save-dir",
                          os.path.join(out_dir, name + "-save")], env=env, capture_output=True, text=True, timeout=600)
    found = REPORT.search(ran.stdout)
    if ran.returncode != 0 or not found or not os.path.exists(shot):
        return None, ran.stdout[-600:] + ran.stderr[-600:], {}
    files = {}
    for entry in sorted(os.listdir(cache)):
        if entry.startswith("particles-"):      # the engine's own smoke and flames, kept there too
            continue
        with open(os.path.join(cache, entry), "rb") as f:
            files[entry] = f.read()
    with open(shot, "rb") as f:
        return (float(found.group(3)), float(found.group(2)), int(found.group(1)), int(found.group(4))), f.read(), files


def loading_checks(dai, check, tmp, runtime):
    os.makedirs(tmp, exist_ok=True)
    project = os.path.join(tmp, "Gallery")
    build_gallery(dai, project)
    busy = os.getloadavg()[0] / os.cpu_count()
    measured, shot, files = first_load(runtime, project, tmp, "together")
    if not check(measured is not None, "the runtime loads the gallery: %s" % (shot,)):
        return
    gap, seconds, pictures, beside = measured
    allowed = IDLE_GAP_MS if busy < 0.5 else BUSY_GAP_MS
    print("  loading: longest gap %.0f ms, %.1f s, %d pictures, load %.2f per core" % (gap, seconds, pictures, busy))
    check(gap < allowed, "the loading picture keeps moving: longest gap %.0f ms, allowed %.0f" % (gap, allowed))
    wanted = MODELS * PICTURES_PER_MODEL + 1
    check(len(files) == wanted, "every picture is compressed once: %d of %d" % (len(files), wanted))
    check(beside == wanted, "and none of them on the thread that draws: %d of %d beside it" % (beside, wanted))
    again, serial_shot, serial_files = first_load(runtime, project, tmp, "one-by-one", threads=1)
    if not check(again is not None, "and one picture at a time: %s" % (serial_shot,)):
        return
    check(serial_files == files, "side by side the textures are the same bytes as one after another")
    check(serial_shot == shot, "and so is the picture")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    loading_checks(session, test_agent.check, os.path.abspath(sys.argv[1]),
                   os.path.join(os.path.dirname(test_agent.DAI), "daidalos_runtime"))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)
