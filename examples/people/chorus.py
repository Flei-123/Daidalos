"""Six people, each made from one sentence (chorus.json), say a German line each in the
studio of studio.py.

    DAI=$PWD/build/dai python3 examples/people/chorus.py <new folder>
    tools/make_voice_lines.py <folder>/cast.json --film <folder> film/chorus.film --device cuda
    build/dai film.render project=<folder> film=film/chorus.film out=<folder>/chorus.mp4
"""
import json
import os
import shutil
import sys
import tempfile

import studio

TAKE = 3.6          # seconds per person
SPOKEN = (0.4, 3.4)


def film(people):
    lines = ["size 1920x1080", "fps 30", "scene scenes/main.daidalos", "effects quality=ultra",
             "style default lang=de", "Person.anim stand", "Person.face.look Lens"]
    for i, who in enumerate(people):
        lines += ["", "shot %s %g %g subject=Person" % (who["name"], i * TAKE, (i + 1) * TAKE),
                  "  Person.node.asset %s.glb" % who["name"],
                  "  Person.face.seed %d" % (i + 1),
                  "  frame Person.head size=close angle=12 lens=85 move=push speed=2%",
                  "  say %g %g by=Person voice=voices/%s.wav %s"
                  % (SPOKEN[0], SPOKEN[1], who["name"], who["line"])]
    return "\n".join(lines) + "\n"


def cast(people):
    return {who["name"]: {"voice": who["voice"], "reference": who["line"], "lang": "de"} for who in people}


def recipes(folder, people):
    """A recipe per person; "like" (the pose) only names a file beside it."""
    shutil.copy(os.path.join(studio.HERE, "standing.json"), folder)
    out = {}
    for who in people:
        out[who["name"]] = os.path.join(folder, who["name"] + ".json")
        with open(out[who["name"]], "w", encoding="utf-8") as f:
            json.dump({"name": who["name"], "like": "standing.json", "human": {"describe": who["sentence"]}}, f, ensure_ascii=False)
    return out


def main(project):
    with open(os.path.join(studio.HERE, "chorus.json"), encoding="utf-8") as f:
        people = json.load(f)
    session = studio.connect()
    with tempfile.TemporaryDirectory() as folder:
        studio.build(session, project, recipes(folder, people))
    session.close()
    with open(os.path.join(project, "film", "chorus.film"), "w", encoding="utf-8") as f:
        f.write(film(people))
    with open(os.path.join(project, "cast.json"), "w", encoding="utf-8") as f:
        json.dump(cast(people), f, ensure_ascii=False, indent=2)


if __name__ == "__main__":
    main(os.path.abspath(sys.argv[1]))
