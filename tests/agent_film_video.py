"""Recordings on materials, through build/dai alone: the right picture at every
film time, its colours and shape, and what film.check says about them.

Part of tests/agent_film.py.
"""
import filecmp
import json
import os
import shutil
import struct
import subprocess
import zlib

SCREEN = "test.screen"
WHITE = 0.9                                 # film default: how bright a screen's white comes out
COLOURS = [(200, 40, 40), (40, 200, 40), (40, 40, 200), (200, 200, 40), (255, 255, 255)]
PICTURE_WIDTH = 192 // 4                    # of what png_samples keeps of a row

FILM = """
size 192x108
fps 10
scene scenes/main.daidalos
effects quality=low
video test.screen rec fps=5

shot on 0 1
  cam.eye 0,0,4
  cam.target 0,0,0
  cam.fov 45
  env.exposure 0.45 1.6
  env.ambient 0             # the surface reflects the room like glass; dark,
  env.sky_brightness 0      # so that only the screen's own light is measured
"""

# only the mirror on the floor is in the picture, the screen itself is above it
MIRRORED = """
size 192x108
fps 10
scene scenes/main.daidalos
effects quality=ultra
video test.screen rec fps=5

shot on 0 1
  cam.eye 0,0.2,6
  cam.target 0,-2.2,0
  cam.fov 20
  env.exposure 0.45 1.6
  env.ambient 0
  env.sky_brightness 0
"""

# the recording only plays in the first shot
TWO_SHOTS = """
size 192x108
fps 10
scene scenes/main.daidalos
effects quality=low
shot on 0 0.2
  cam.eye 0,0,4
  cam.target 0,0,0
  video test.screen rec fps=5
shot off 0.2 0.4
  cam.eye 0,0,4
  cam.target 0,0,0
"""


def write_png(path, width, height, colour):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    rows = (b"\x00" + bytes(colour) * width) * height
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def write_quad(path, width, height, material):
    """A .glb of one rectangle facing +z with full UVs and one material."""
    w, h = width / 2, height / 2
    positions = [(-w, -h, 0), (w, -h, 0), (w, h, 0), (-w, h, 0)]
    uvs = [(0, 1), (1, 1), (1, 0), (0, 0)]
    data = b"".join(struct.pack("<3f", *p) for p in positions)
    data += struct.pack("<3f", 0, 0, 1) * 4
    data += b"".join(struct.pack("<2f", *uv) for uv in uvs)
    data += struct.pack("<6H", 0, 1, 2, 0, 2, 3)
    views = [{"buffer": 0, "byteOffset": o, "byteLength": n} for o, n in ((0, 48), (48, 48), (96, 32), (128, 12))]
    accessors = [{"bufferView": i, "componentType": kind, "count": n, "type": shape}
                 for i, (kind, n, shape) in enumerate(((5126, 4, "VEC3"), (5126, 4, "VEC3"), (5126, 4, "VEC2"),
                                                       (5123, 6, "SCALAR")))]
    accessors[0].update(min=[-w, -h, 0], max=[w, h, 0])
    text = json.dumps({
        "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                                    "indices": 3, "material": 0}]}],
        "materials": [material],
        "buffers": [{"byteLength": len(data)}], "bufferViews": views, "accessors": accessors}).encode()
    text += b" " * (-len(text) % 4)
    data += b"\x00" * (-len(data) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(data)))
        f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
        f.write(struct.pack("<II", len(data), 0x004E4942) + data)


def build(dai, project):
    dai.ok("project.create", path=project)
    models = os.path.join(project, "assets", "models")
    os.makedirs(models, exist_ok=True)
    write_quad(os.path.join(models, "screen.glb"), 3.0, 2.0,
               {"name": SCREEN, "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 1, 1]}})
    dai.ok("scene.add", project=project, name="Screen", kind="empty", props={"node.asset": "models/screen.glb", "renderer.enabled": 1})
    dai.ok("scene.add", project=project, name="Sky", kind="empty", position=[0, 8, 0],
           props={"environment": "sky=0.5,0.6,0.8 ground=0.2,0.2,0.2 ambient=0.8 exposure=0.45",
                  "renderer.enabled": 0})
    os.makedirs(os.path.join(project, "rec"), exist_ok=True)
    for i, colour in enumerate(COLOURS):
        # square on a 3:2 screen: black borders left and right
        write_png(os.path.join(project, "rec", "f%d.png" % (i + 8)), 64, 64, colour)


def write(project, name, text):
    with open(os.path.join(project, name), "w") as f:
        f.write(text)


def pictures(folder):
    return sorted(n for n in os.listdir(folder) if n.endswith(".png"))


def pixel(png_samples, path, x, y):
    return tuple(png_samples(path)[2][(y // 4) * PICTURE_WIDTH + x // 4][:3])


def close(colour, expected, slack):
    return all(abs(a - b) <= slack for a, b in zip(colour, expected))


def shown(colour):
    return tuple(round(c * WHITE) for c in colour)


def plays(check, png_samples, folder, order, slack, label):
    got = [pixel(png_samples, os.path.join(folder, n), 96, 52) for n in pictures(folder)]
    wanted = [shown(COLOURS[i]) for i in order]
    check(len(got) == len(wanted) and all(close(g, w, slack) for g, w in zip(got, wanted)),
          "%s: recording pictures %s on the screen: %s" % (label, order, got))


def playback_checks(dai, check, project, out, png_samples):
    order = [0, 0, 1, 1, 2, 2, 3, 3, 4, 4]
    write(project, "video.film", FILM)
    whole, jump = os.path.join(out, "video-whole"), os.path.join(out, "video-jump")
    dai.ok("film.render", project=project, film="video.film", out=whole, samples=1)
    plays(check, png_samples, whole, order, 4, "a folder at 5 fps in a 10 fps film, whatever the exposure")
    first = os.path.join(whole, pictures(whole)[0])
    check(close(pixel(png_samples, first, 56, 52), (0, 0, 0), 16) and close(pixel(png_samples, first, 136, 52),
          (0, 0, 0), 16), "a square picture on a 3:2 screen has black borders, not a stretch")
    dai.ok("film.render", project=project, film="video.film", out=jump, samples=1, **{"from": 0.5})
    check(same_from(whole, jump, 5), "jumping to a moment shows what playing up to it shows")
    blurred, again = os.path.join(out, "video-blur"), os.path.join(out, "video-blur2")
    dai.ok("film.render", project=project, film="video.film", out=blurred, samples=8)
    dai.ok("film.render", project=project, film="video.film", out=again, samples=8)
    check(same_from(blurred, again, 0), "samples=8 twice gives the same pictures")
    plays(check, png_samples, blurred, order, 4, "samples=8 never mixes two recording pictures")
    loop = os.path.join(out, "video-loop")
    write(project, "loop.film", FILM.replace("fps=5", "fps=10 end=loop"))
    dai.ok("film.render", project=project, film="loop.film", out=loop, samples=1)
    plays(check, png_samples, loop, [0, 1, 2, 3, 4] * 2, 4, "end=loop starts over")


def shot_checks(dai, check, project, out, png_samples):
    write(project, "two.film", TWO_SHOTS)
    folder = os.path.join(out, "video-two")
    dai.ok("film.render", project=project, film="two.film", out=folder, samples=1)
    off = pixel(png_samples, os.path.join(folder, pictures(folder)[2]), 96, 52)
    check(off[0] > 40 and off[2] > 40 and off[1] < off[0] / 2,
          "a shot without the recording shows the material's own magenta again: %s" % (off,))
    sheet = os.path.join(out, "video-sheet.png")
    dai.ok("film.sheet", project=project, film="two.film", out=sheet, tile=192)
    check(os.path.getsize(sheet) > 500, "film.sheet with a recording")


def findings(dai, project, text):
    write(project, "check.film", text)
    found = dai.ok("film.check", project=project, film="check.film").get("findings", [])
    return [f["message"] for f in found if f["kind"] == "video"]


def check_checks(dai, check, project):
    short = findings(dai, project, FILM.replace("fps=5", "fps=10"))
    check(len(short) == 1 and "ends at 0.50 s" in short[0], "a recording shorter than its shot: %s" % short)
    check(not findings(dai, project, FILM.replace("fps=5", "fps=10 end=hold")), "end=hold says it is meant")
    check(not findings(dai, project, FILM), "a long enough recording is fine")
    missing = findings(dai, project, FILM.replace(" rec ", " nowhere.mp4 "))
    check(len(missing) == 1 and "nowhere.mp4" in missing[0], "a missing file: %s" % missing)
    typo = findings(dai, project, FILM.replace(SCREEN, "tset.screen"))
    check(len(typo) == 1 and "tset.screen" in typo[0], "a material nothing has: %s" % typo)
    write(project, "missing.film", FILM.replace(" rec ", " nowhere.mp4 "))
    answer = dai.raw("film.render", project=project, film="missing.film", out=project + "/never")
    message = (answer.get("error") or {}).get("message", "")
    check("nowhere.mp4" in message and not os.path.exists(project + "/never"),
          "film.render stops before the first picture: %s" % answer)


def file_checks(dai, check, project, out, png_samples):
    if not shutil.which("ffmpeg"):
        return
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-framerate", "5", "-start_number", "8",
                    "-i", os.path.join(project, "rec", "f%d.png"), "-vf", "scale=out_color_matrix=bt709",
                    "-pix_fmt", "yuv420p", "-colorspace", "bt709", os.path.join(project, "rec.mp4")], check=True)
    write(project, "file.film", FILM.replace(" rec fps=5", " rec.mp4"))
    whole, jump = os.path.join(out, "video-file"), os.path.join(out, "video-file-jump")
    dai.ok("film.render", project=project, film="file.film", out=whole, samples=1)
    plays(check, png_samples, whole, [0, 0, 1, 1, 2, 2, 3, 3, 4, 4], 8, "a video file")
    dai.ok("film.render", project=project, film="file.film", out=jump, samples=1, **{"from": 0.6})
    check(same_from(whole, jump, 6), "a jump into a video file is picture exact")


def same_from(whole, jump, first):
    """The pictures of `jump` are those of `whole` from number `first` on."""
    a, b = pictures(whole)[first:], pictures(jump)
    return len(a) == len(b) and all(filecmp.cmp(os.path.join(whole, x), os.path.join(jump, y), shallow=False)
                                    for x, y in zip(a, b))


def mirrored_checks(dai, check, project, out, png_samples, label, slack):
    write(project, "mirrored.film", MIRRORED)
    name = os.path.join(out, "video-" + label.replace(" ", "-"))
    whole, jump, blurred, again = name, name + "-jump", name + "-blur", name + "-blur2"
    dai.ok("film.render", project=project, film="mirrored.film", out=whole, samples=1)
    plays(check, png_samples, whole, [0, 0, 1, 1, 2, 2, 3, 3, 4, 4], slack, label + ", the screen out of the picture")
    dai.ok("film.render", project=project, film="mirrored.film", out=jump, samples=1, **{"from": 0.5})
    check(same_from(whole, jump, 5), label + ": a jump shows the reflection that playing shows")
    for folder in (blurred, again):
        dai.ok("film.render", project=project, film="mirrored.film", out=folder, samples=8, to=0.4)
    plays(check, png_samples, blurred, [0, 0, 1, 1], slack, label + ", samples=8")
    check(same_from(blurred, again, 0), label + ": twice the same reflections")


def mirror_checks(dai, check, project, out, png_samples):
    """Changes the scene (a mirroring floor, then a probe), so it runs last."""
    write_quad(os.path.join(project, "assets", "models", "mirror.glb"), 6.0, 4.0,
               {"name": "test.mirror", "pbrMetallicRoughness": {"roughnessFactor": 0.05}})
    dai.ok("scene.add", project=project, name="Mirror", kind="empty", position=[0, -1.1, 1.5],
           rotation=[-90, 0, 0], props={"node.asset": "models/mirror.glb", "renderer.enabled": 1})
    mirrored_checks(dai, check, project, out, png_samples, "a mirror", 8)
    dai.ok("scene.add", project=project, name="Probe", kind="empty", position=[0, 0, 1],
           props={"reflection.box": [8, 6, 8]})
    whole, jump = os.path.join(out, "video-probe"), os.path.join(out, "video-probe-jump")
    dai.ok("film.render", project=project, film="video.film", out=whole, samples=1)
    dai.ok("film.render", project=project, film="video.film", out=jump, samples=1, **{"from": 0.5})
    check(same_from(whole, jump, 5), "a reflection probe keeps no recording picture, so a jump still matches")
    # the box holds the bright background, and the screen's glass reflects 4 % of it,
    # looked at directly as well: its darks are up to 13 steps lighter
    mirrored_checks(dai, check, project, out, png_samples, "a mirror in a reflection box", 16)


def video_checks(dai, check, tmp, png_samples):
    project, out = os.path.join(tmp, "FilmScreens"), os.path.join(tmp, "screens-out")
    os.makedirs(out, exist_ok=True)
    build(dai, project)
    playback_checks(dai, check, project, out, png_samples)
    shot_checks(dai, check, project, out, png_samples)
    check_checks(dai, check, project)
    file_checks(dai, check, project, out, png_samples)
    mirror_checks(dai, check, project, out, png_samples)
