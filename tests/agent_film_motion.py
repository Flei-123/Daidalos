"""Motion in a film between the ticks of the game: slow motion glides, and what
moves fast is blurred evenly instead of standing in the picture twice.
Part of tests/agent_film.py.
"""
import os

# Moves 9 m/s to the right, placed anew by each tick.
GLIDE = """
let speed = 9;
var x = -4;
function frame() {
  x += speed * state.dt;
  self.position = [x, 0, 0];
  if (game.tick() === 60) game.shake(0.5, 60);      // later than the other films get
}
"""

SLOW = """
size 384x96
fps 10
scene scenes/main.daidalos
effects look=plain quality=low
shot slow 0 1 speed=0.1
  cam.eye 0,0,20
  cam.target 0,0,0
  cam.fov 20
"""

FAST = """
size 384x96
fps 30
blur samples=8 shutter=0.5
scene scenes/main.daidalos
effects look=plain quality=low
shot fast 0 0.1 warmup=0.4
  cam.eye 0,0,1.6
  cam.target 0,0,0
  cam.fov 20
"""


GRAINY = """
size 192x96
fps 10
scene scenes/main.daidalos
effects look=plain quality=low grain=1
shot calm 0 0.3 speed=0.01
  cam.eye 0,40,20
  cam.target 0,40,0
  env.fog_color 0.2,0.2,0.2
"""

RAINY = GRAINY.replace("grain=1", "grain=0") + "  env.sky 1,1,1\n  env.ambient 2\n  env.rain 1\n"

# Into the sky, where only a string of lights hangs.
STRUNG = """
size 192x96
fps 30
scene scenes/main.daidalos
effects look=plain quality=low
shot sky 0 0.1 warmup=0.4
  cam.eye 0,60,6
  cam.target 0,60,0
  cam.fov 40
"""

# Ten pictures of little more than one tick.
SHAKEN = SLOW.replace("speed=0.1", "speed=0.02 warmup=1.1")


def write(project, name, text):
    with open(os.path.join(project, name), "w") as f:
        f.write(text)


def columns(png_samples, path):
    """Brightness of every column but the last, summed over its pixels."""
    width, _, pixels = png_samples(path, 1)
    sums = [0] * (width - 1)
    for i, pixel in enumerate(pixels):
        sums[i % len(sums)] += pixel[0]
    return sums


def longest_shelf(sums):
    """Most columns in a row that hardly differ, between dark and full light."""
    top = max(sums)
    longest = run = 1
    for a, b in zip(sums, sums[1:]):
        run = run + 1 if 0.02 * top < a < 0.98 * top and abs(b - a) < 0.005 * top else 1
        longest = max(longest, run)
    return longest


def middle(sums):
    return sum(i * v for i, v in enumerate(sums)) / max(1, sum(sums))


def motion_checks(dai, check, tmp, png_samples):
    project, out = os.path.join(tmp, "Motion"), os.path.join(tmp, "motion-out")
    os.makedirs(out)
    dai.ok("project.create", path=project)
    write(os.path.join(project, "assets"), "glow.daimat", "daidalos-material 1\ncolor 1 1 1\nemissive 1\n")
    dai.ok("script.write", project=project, path="glide.js", source=GLIDE)
    dai.ok("scene.add", project=project, name="Glider", size=[0.5, 0.5, 0.5], position=[-4, 0, 0], motion="kinematic",
           script="glide.js", props={"material": "glow.daimat"})
    dai.ok("scene.add", project=project, name="Night", kind="empty", position=[0, 8, 0],
           props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 fog_color=0,0,0", "renderer.enabled": 0})
    write(project, "slow.film", SLOW)
    dai.ok("film.render", project=project, film="slow.film", out=os.path.join(out, "slow"), samples=8)
    places = [middle(columns(png_samples, os.path.join(out, "slow", "f%05d.png" % i))) for i in range(10)]
    steps = [b - a for a, b in zip(places[1:], places[2:])]
    mean = sum(steps) / len(steps)
    check(mean > 1 and max(abs(s - mean) for s in steps) < 0.2 * mean,
          "slow motion moves on evenly from picture to picture: %s" % ["%.2f" % s for s in steps])

    write(project, "fast.film", FAST)
    dai.ok("film.render", project=project, film="fast.film", out=os.path.join(out, "fast"))
    sums = columns(png_samples, os.path.join(out, "fast", "f00001.png"))
    top = max(sums)
    levels = {round(20 * v / top) for v in sums if 0.04 * top < v < 0.96 * top}
    check(len(levels) >= 6, "eight frames blur its edges in many steps: %s" % sorted(levels))
    # its edges cover some 25 columns while the shutter is open, half of them from one moment to the next
    dai.ok("film.render", project=project, film="fast.film", out=os.path.join(out, "two"), samples=2)
    widest = longest_shelf(columns(png_samples, os.path.join(out, "two", "f00001.png")))
    check(widest <= 4, "two moments are smeared into one ramp, its widest step is %d columns" % widest)

    write(project, "grainy.film", GRAINY)
    dai.ok("film.render", project=project, film="grainy.film", out=os.path.join(out, "grainy"), samples=2)
    second, third = (png_samples(os.path.join(out, "grainy", "f%05d.png" % i))[2] for i in (1, 2))
    check(second != third, "two pictures out of the same tick have grain of their own")
    write(project, "rainy.film", RAINY)
    dai.ok("film.render", project=project, film="rainy.film", out=os.path.join(out, "rainy"), samples=1)
    second, third = (png_samples(os.path.join(out, "rainy", "f%05d.png" % i))[2] for i in (1, 2))
    check(second != third, "rain falls on from one picture to the next out of the same tick")

    dai.ok("scene.add", project=project, name="Lights", kind="lights", position=[0, 60, 0],
           props={"lights.points": "-1.5,0,0 1.5,0,0", "lights.lamps": 0})
    write(project, "strung.film", STRUNG)
    dai.ok("film.render", project=project, film="strung.film", out=os.path.join(out, "strung"), samples=1)
    first, second = (sum(columns(png_samples, os.path.join(out, "strung", "f%05d.png" % i))) for i in (0, 1))
    check(first > 0 and abs(first - second) < 0.1 * second,
          "a string of lights shines in the first picture of a shot: %.0f, then %.0f" % (first, second))

    write(project, "shaken.film", SHAKEN)
    dai.ok("film.render", project=project, film="shaken.film", out=os.path.join(out, "shaken"), samples=8)
    places = [middle(columns(png_samples, os.path.join(out, "shaken", "f%05d.png" % i))) for i in range(10)]
    steps = [abs(b - a) for a, b in zip(places, places[1:])]
    check(max(steps) < 0.4 * (max(places) - min(places)),
          "a shaken camera swings instead of jumping: %s" % ["%.2f" % s for s in steps])
