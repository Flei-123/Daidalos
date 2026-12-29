"""Builds every recipe of the film into the project, several at a time; a model stays while its recipe does."""
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import furniture
import platform_set
import shell
from project_builder import sources_of

HERE = os.path.dirname(os.path.abspath(__file__))
PEOPLE = ("karl", "mara")
AT_ONCE = 6


def written(project):
    """Puts the recipes made here into files; one that says the same keeps its date."""
    folder = os.path.join(project, "recipes")
    os.makedirs(folder, exist_ok=True)
    for name, recipe in {**shell.recipes(), **furniture.recipes(), **platform_set.recipes()}.items():
        path, text = os.path.join(folder, name + ".json"), json.dumps(recipe, indent=1)
        if not os.path.exists(path) or open(path).read() != text:
            with open(path, "w") as f:
                f.write(text)
        yield path


def build(project, dai):
    recipes = [*written(project), *(os.path.join(HERE, "people", name + ".json") for name in PEOPLE)]
    out = os.path.join(project, "assets", "models")
    os.makedirs(out, exist_ok=True)

    def one(path):
        model = os.path.join(out, os.path.basename(path)[:-5] + ".glb")
        if os.path.exists(model) and os.path.getmtime(model) >= max(os.path.getmtime(p) for p in sources_of(path)):
            return ""
        answer = json.loads(subprocess.run([dai, "model.build", "recipe=" + path, "out=" + model], capture_output=True, text=True).stdout)
        if not answer["ok"]:
            return "%s: %s" % (path, answer["error"]["message"])
        torn = [p["name"] for p in answer["data"]["parts"] if not p.get("worn") and not p.get("check", {}).get("clean", True)]
        return "%s: not closed: %s" % (path, ", ".join(torn)) if torn else ""

    with ThreadPoolExecutor(AT_ONCE) as workers:
        wrong = [w for w in workers.map(one, recipes) if w]
    if wrong:
        sys.exit("\n".join(wrong))
