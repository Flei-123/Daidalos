"""What the build scripts of the example projects share (examples/valley, examples/lake)."""
import json
import os
import shutil
import sys

from dai_mcp import ROOT, Engine

RECIPES = os.path.join(ROOT, "examples", "models")


def named_files(value):
    """Every text in a recipe that names a file: the recipe it is `like`, textures, fonts."""
    if isinstance(value, dict):
        value = list(value.values())
    if isinstance(value, list):
        return [name for part in value for name in named_files(part)]
    return [value] if isinstance(value, str) and value.endswith((".json", ".daitex", ".ttf", ".otf")) else []


def sources_of(recipe, known=None):
    """The recipe and all files it is made from, also those of the recipes it is `like`."""
    known = set() if known is None else known
    if recipe in known:
        return known
    known.add(recipe)
    with open(recipe) as f:
        named = named_files(json.load(f))
    for name in named:
        path = os.path.normpath(os.path.join(os.path.dirname(recipe), name))
        if path.endswith(".json"):
            sources_of(path, known)
        elif os.path.exists(path):
            known.add(path)
    return known


class ProjectBuilder:
    """Sends commands about one scene of one project; the first refused one ends the script."""

    def __init__(self, project, scene):
        self.project, self.scene = project, scene
        self.engine = Engine()
        self.waiting = []               # nodes that go into the scene together, with the next other command
        if not os.path.isdir(project):
            self.order("project.create", path=project)
        before = os.path.join(project, scene)
        if os.path.exists(before):
            os.remove(before)
        self.order("scene.create", project=project, scene=scene)

    def starts_here(self, title):
        """The exported game carries this title and begins with this scene."""
        self.order("project.set", project=self.project, scene=self.scene, title=title)

    def order(self, command, **args):
        self.place()
        return self.send(command, args)

    def send(self, command, args):
        answer = self.engine.call(command, args)
        if not answer["ok"]:
            sys.exit("%s: %s: %s" % (os.path.basename(self.project), command, answer["error"]))
        return answer["data"]

    def add(self, name, **args):
        self.waiting.append(dict(args, name=name))

    def place(self):
        """Saving a scene takes longer than adding to it: a thousand nodes one by one were minutes."""
        nodes, self.waiting = self.waiting, []
        if nodes:
            self.send("scene.add_many", dict(project=self.project, scene=self.scene, nodes=nodes))

    def dust_cloud(self, name, position=(0, 0, 0), **overrides):
        """A switched-off emitter of thick lit dust: what `kit.breakable` copies its clouds
        from (`{dust: node}`), or a single great cloud once a script switches it on."""
        shutil.copy(os.path.join(ROOT, "tools", "effects", "dust_cloud.glsl"),
                    os.path.join(self.folder("shaders"), "dust_cloud.glsl"))
        props = {"emitter.look": "dust_cloud", "emitter.enabled": 0, "emitter.rate": 0, "emitter.burst": 4,
                 "emitter.life": 8.0, "emitter.lifeJitter": 0.3, "emitter.speed": 3.0,
                 "emitter.speedJitter": 0.7, "emitter.spread": 100, "emitter.gravity": 0.0,
                 "emitter.drag": 1.1, "emitter.turbulence": 0.7, "emitter.eddySize": 4.0,
                 "emitter.sizeStart": 5.0, "emitter.sizeEnd": 13.0, "emitter.alphaStart": 0.9,
                 "emitter.alphaEnd": 0.0, "emitter.fadeIn": 0.05, "emitter.softness": 1.5,
                 "emitter.colorStart": [0.62, 0.55, 0.45], "emitter.colorEnd": [0.66, 0.60, 0.52],
                 "emitter.glow": 1.0, "emitter.warmup": 0.0, "emitter.collide": 0, "light.enabled": 0}
        props.update(overrides)
        self.add(name, kind="dust", position=list(position), size=[3, 1, 3], props=props)

    def folder(self, name):
        path = os.path.join(self.project, "assets", name)
        os.makedirs(path, exist_ok=True)
        return path

    def models(self, recipes):
        """Models stay from one build to the next while none of the files they are made from changes."""
        for recipe in recipes:
            source = os.path.join(RECIPES, recipe + ".json")
            out = os.path.join(self.folder("models"), os.path.basename(recipe) + ".glb")
            changed = max(os.path.getmtime(path) for path in sources_of(source))
            if not os.path.exists(out) or os.path.getmtime(out) < changed:
                self.order("model.build", recipe=source, out=out)

    def library(self, licences):
        """Fetches the photographed materials a licence list names, as far as they are missing."""
        shutil.copy(licences, os.path.join(self.folder("library"), "licences.json"))
        self.order("asset.restore", project=self.project)

    def grounds(self, materials):
        """Ground in metres, for terrain layers and for boxes: (name, colour, metres per repeat, roughness), and the
        folder of its pictures in the library if it has any: colour and roughness multiply those. Returns the text of
        `terrain.layers`. Without `triplanar` a box would stretch one repeat over its whole face."""
        for name, color, tile, roughness, *pictures in materials:
            text = "daidalos-material 1\ncolor %g %g %g\nroughness %g\ntriplanar 1\ntriplanar_scale %g\n" % (*color, roughness, tile)
            for folder in pictures:
                text += "".join("%s_map library/%s/%s.jpg\n" % (slot, folder, file)
                                for slot, file in (("base_color", "color"), ("normal", "normal"), ("orm", "orm")))
            with open(os.path.join(self.folder("ground"), name + ".daimat"), "w") as f:
                f.write(text)
        return ";".join("ground/%s.daimat" % name for name, *_ in materials)

    def stop(self):
        self.place()
        self.engine.stop()
