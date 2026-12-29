"""Shots in film language through `build/dai`: frame, light, allow, film.plan."""
import os

# The same picture twice on purpose, so the check has something to say.
TWICE = """size 160x90
fps 10
scene scenes/main.daidalos
shot one 0 1
  frame Box size=medium angle=30
  light Box style=soft
shot two 1 2
  frame Box size=medium angle=30
  light Box style=soft
"""

ALLOWED = TWICE + "  allow repeat: the repetition is the joke\n"

WRONG = TWICE.replace("size=medium", "size=huge", 1)

BRIEF = """genre product
scene scenes/main.daidalos
size 160x90
step Box seconds=3
step Box seconds=3 mood=tense important=1
step Box seconds=3
"""


def write(project, name, text):
    with open(os.path.join(project, name), "w") as f:
        f.write(text)


def kinds(dai, project, film):
    found = dai.ok("film.check", project=project, film=film, every=0, size=160).get("findings", [])
    return [f["kind"] for f in found]


def direction_checks(dai, check, project, out):
    write(project, "twice.film", TWICE)
    write(project, "allowed.film", ALLOWED)
    write(project, "wrong.film", WRONG)
    found = kinds(dai, project, "twice.film")
    check("repeat" in found, "the same picture twice is told: %s" % found)
    check("subject" not in found and "blocked" not in found, "a framed subject is in sight: %s" % found)
    check("repeat" not in kinds(dai, project, "allowed.film"), "allow takes a meant finding out")
    sheet = os.path.join(out, "guides.png")
    dai.ok("film.sheet", project=project, film="twice.film", out=sheet, tile=96, guides=True)
    check(os.path.getsize(sheet) > 0, "film.sheet draws guides")
    message = (dai.raw("film.info", project=project, film="wrong.film").get("error") or {}).get("message", "")
    check("line 5" in message and "size=" in message, "a wrong word is told with its line: %s" % message)
    write(project, "brief.txt", BRIEF)
    planned = dai.ok("film.plan", project=project, brief="brief.txt", out="planned.film")
    check(planned.get("shots", 0) >= 3, "film.plan writes a film: %s" % planned)
    with open(os.path.join(project, "planned.film")) as f:
        text = f.read()
    check("frame Box" in text and "cam.eye" not in text, "in film language only:\n%s" % text)
    check(kinds(dai, project, "planned.film").count("blocked") == 0, "and the planned shots see their subject")
