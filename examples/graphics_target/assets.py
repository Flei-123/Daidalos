"""What the scenes are made of: plain materials, photographed ones and models."""
import os
import shutil
import struct
import zlib

from stage import HERE, PROJECT, order

EXAMPLES = os.path.dirname(HERE)
LIBRARY = os.path.join(PROJECT, "assets", "library")


def open_project(engine):
    """Photographs and models stay from one build to the next."""
    if not os.path.isdir(PROJECT):
        order(engine, "project.create", path=PROJECT)
    os.makedirs(LIBRARY, exist_ok=True)
    shutil.copy(os.path.join(EXAMPLES, "photo_set", "licences.json"), LIBRARY)
    order(engine, "asset.restore", project=PROJECT)


def model(engine, name):
    """A recipe from examples/models, built once. Returns what a node names it by."""
    asset = "models/%s.glb" % name
    out = os.path.join(PROJECT, "assets", asset)
    recipe = os.path.join(EXAMPLES, "models", name + ".json")
    if not os.path.exists(out) or os.path.getmtime(out) < os.path.getmtime(recipe):
        os.makedirs(os.path.dirname(out), exist_ok=True)
        order(engine, "model.build", recipe=recipe, out=out)
    return asset


def material(name, color, roughness, **fields):
    """One .daimat (docs/MATERIALS.md). Returns the path a node names it by."""
    lines = ["daidalos-material 1", "color %g %g %g" % tuple(color), "roughness %g" % roughness]
    lines += ["%s %s" % (key, value) for key, value in sorted(fields.items())]
    folder = os.path.join(PROJECT, "assets", "materials")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, name + ".daimat"), "w") as f:
        f.write("\n".join(lines) + "\n")
    return "materials/%s.daimat" % name


def glowing(name, color, strength, roughness=0.9):
    """A surface that shines in its own colour: `emissive` alone shines white."""
    material(name, color, roughness)        # makes the folder the picture goes to
    asset = "materials/%s_glow.png" % name
    pixel = bytes(round(255 * channel ** (1 / 2.2)) for channel in color)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    with open(os.path.join(PROJECT, "assets", asset), "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(b"\0" + pixel)) + chunk(b"IEND", b""))
    return material(name, color, roughness, emissive=strength, emissive_map=asset)


def photo(name, picture, color=(1, 1, 1), roughness=1.0, metres=None, gloss_map=True, **fields):
    """A photographed surface out of the library, tinted. `metres` is the width
    of one repeat, by default what its source says; `gloss_map=False` keeps the
    given roughness everywhere."""
    maps = maps_of(os.path.join(LIBRARY, *picture.split("/"), os.path.basename(picture) + ".daimat"))
    maps["metallic"] = 1 if gloss_map else 0
    if not gloss_map:
        maps.pop("orm_map", None)
    maps.update(fields)
    if metres:
        maps["triplanar_scale"] = metres
    return material(name, color, roughness, **maps)


def aged(engine, name, metres, color=(1, 1, 1)):
    """A photograph with the marks of years on it: textures/<name>.daitex, baked
    in the project beside the pictures it reads."""
    graph = os.path.join(PROJECT, "assets", "textures", name + ".daitex")
    os.makedirs(os.path.dirname(graph), exist_ok=True)
    shutil.copy(os.path.join(HERE, "textures", name + ".daitex"), graph)
    own = os.path.join(PROJECT, "assets", "materials", name + ".daimat")
    os.makedirs(os.path.dirname(own), exist_ok=True)
    order(engine, "texture.bake", texture=graph, material=own)
    maps = maps_of(own)
    maps.update(metallic=1, triplanar=1, triplanar_scale=metres)
    return material(name, color, 1.0, **maps)


def maps_of(path):
    """The pictures a .daimat wears, and how they are projected."""
    with open(path) as f:
        said = dict(line.split(None, 1) for line in f.read().splitlines()[1:] if " " in line)
    return {key: value for key, value in said.items() if key.endswith("_map") or key.startswith("triplanar")}
