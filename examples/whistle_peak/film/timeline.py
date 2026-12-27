"""The film file: sixteen bars at 96 beats a minute, 40 seconds. A shot is (name, scene, bars, lines)."""
import films
from film import blaze, camera, ride_shots, scenes, wall, wreck

HEAD = """size 1920x1080
fps 30
tempo 96 4
effects quality=ultra vignette=0.25
"""
SOUNDTRACK = """music music/whistle_peak_film.wav fade_out=1.5
bank assets/audio/bank.json
"""
BAR = 2.5                               # seconds at this tempo
# seconds into the street shot at which the light reaches a group
STREET_WAKE = {"StreetLights4": 0.3, "StreetLights3": 0.8, "StreetLights0": 1.4, "StreetLights1": 2.0,
               "StreetLights2": 2.6, "FilmLights4": 1.0, "FilmLights5": 1.2, "FilmLights0": 3.2,
               "FilmLights1": 3.6, "FilmLights2": 3.8, "FilmLights3": 4.2}


def wall_shot(seconds):
    return ("  cam.eye 0.5,1.25,45.8 0,1.4,44.2\n  cam.target 0,1.45,40\n  cam.lens 38\n  cam.focus @Wall1_1\n"
            "  Tilly.anim wave\n  env.exposure 0:0.7 1.2:1.2\n" + wall.wake_tracks(0.5, 0.11))


def street_shot(seconds):
    return ("  cam.eye 0.9,1.0,27.5 -0.3,1.9,13\n  cam.target -0.2,3.4,0 0,4.2,-30\n  cam.lens 22\n  Tilly.anim idle\n")


def eyes_shot(seconds):
    return ride_shots.eyes(seconds) + "  Tilly.anim still\n  Rider.screen.brightness 1.5\n"


def on_the_rails(shot):
    return lambda seconds: shot(seconds) + "  Tilly.anim idle\n  Rider.screen.brightness 1.5\n"


def sparks_off():
    return "".join("  Sparks%d.emitter.rate 0\n  SparkLight%d.light.intensity 0\n" % (n, n) for n in range(3))


def break_shot(seconds):
    """Close beside the end of the rails: the train comes onto them and they give way."""
    eye = [camera.beside(wreck.BREAK + along, right=-5.2, up=up) for along, up in ((4.6, 0.9), (4.0, 0.5))]
    look = [camera.beside(wreck.BREAK + along, up=up) for along, up in ((-0.6, -0.3), (2.0, -1.2))]
    return ("  cam.eye %.2f,%.2f,%.2f %.2f,%.2f,%.2f\n" % (*eye[0], *eye[1])
            + "  cam.target %.2f,%.2f,%.2f %.2f,%.2f,%.2f\n" % (*look[0], *look[1])
            + "  cam.lens 30\n  cam.shake 0.04\n  cam.shake_rate 12\n  env.exposure 1.8\n"
            + "  Rider.screen.brightness 1.5\n  Tilly.anim startled\n")


def impact_shot(seconds):
    return ("  cam.eye -7,1.1,61 -6,1.4,59\n  cam.target -4,14,42 1,3,51\n  cam.lens 22\n"
            "  cam.shake 0.04\n  cam.shake_rate 10\n  Rider.screen.brightness 1.5\n  Tilly.anim startled\n")


def hit_shot(seconds):
    """Close where the first car comes down: snow flies, then it burns."""
    return ("  cam.eye -4.8,0.8,57.6 -4.2,1.0,58.4\n  cam.target -0.8,1.4,51.6 1.2,0.9,54\n  cam.lens 30\n"
            "  cam.shake 0.01 %.2f:0.01 %.2f:0.13 %.2f:0.03\n" % (blaze.STRIKE, blaze.STRIKE + 0.04, seconds)
            + "  cam.shake_rate 14\n  env.exposure 1.3\n  Rider.screen.brightness 1.5\n  Tilly.anim startled\n"
            + blaze.strike_tracks(seconds))


def fire_shot(seconds):
    return ("  cam.eye 15,1.3,66.5 12.8,1.6,65\n  cam.target 4,1.9,54.5\n  cam.lens 32\n  env.exposure 0.95\n"
            "  Edge.renderer.enabled ease=hold 0:0 1.50:1 1.533:0\n" + blaze.fire_tracks(grows=1.6) + blaze.put_out()
            + sparks_off())


def after_shot(seconds):
    x, y, z = scenes.LOST_TV
    eye = lambda back: "%.2f,%.2f,%.2f" % (x - back * 0.12, y + 0.14 + back * 0.04, z + back)
    return ("  cam.eye %s %s\n  cam.target %.2f,%.2f,%.2f\n  cam.lens 40\n  cam.near 0.05\n  cam.focus @LostTV\n"
            % (eye(2.6), eye(1.95), x + 0.3, y + 0.24, z)
            + "  env.exposure 0.95\n  Tilly.anim idle\n  LostTV.screen.brightness 1.5\n" + blaze.fire_tracks(60, 10) + blaze.put_out() + sparks_off())


SHOTS = [("wall", scenes.PARK, 2, wall_shot, ""),
         ("street", scenes.PARK, 2, street_shot, "warmup=4"),
         ("climb", scenes.PARK, 2, on_the_rails(ride_shots.climb), "warmup=3"),
         ("chain", scenes.PARK, 1, on_the_rails(ride_shots.chain), "warmup=3"),
         ("top", scenes.PARK, 2, on_the_rails(ride_shots.top), "warmup=3 dissolve=0.4"),
         ("eyes", scenes.PARK, 1, eyes_shot, "warmup=3"),
         ("drop", scenes.PARK, 1, on_the_rails(ride_shots.drop), "warmup=3"),
         ("break", scenes.CRASH, 1, break_shot, "speed=0.5"),
         ("impact", scenes.CRASH, 1, impact_shot, "warmup=1.0 speed=0.5"),
         ("hit", scenes.CRASH, 0.5, hit_shot, "warmup=2.25 speed=0.5"),
         ("fire", scenes.CRASH, 1, fire_shot, "warmup=6"),
         ("after", scenes.CRASH, 1.5, after_shot, "warmup=6 fade_out=1.2")]
# event, seconds of the film, volume: the effects lie on top of the score and must not clip it
SOUNDS = [("whistle_short", 1.6, 0.7), ("whistle_long", 2.1, 0.7), ("chain", 10.0, 0.5), ("chain", 12.5, 0.5),
          ("chain", 15.0, 0.5), ("chain", 17.5, 0.35), ("rush", 25.0, 0.5), ("snap", 28.4, 0.5), ("sparks", 28.45, 0.35),
          ("crash", 32.8, 0.6), ("thud", 33.5, 0.45), ("fire", 33.75, 0.6), ("fire", 36.2, 0.45),
          ("whistle_short", 38.6, 0.7)]


def burning_lamps(nodes, shot):
    """Keys for the lamp groups: the street wakes them one by one, everywhere else they burn."""
    groups = {node["id"]: node["name"] for node in nodes if "lamps.js" in node.get("script", "")}
    text = ""
    for node in films.lamps(nodes):
        wakes = STREET_WAKE.get(groups[node["parent"]]) if shot == "street" else None
        text += films.wake(node, wakes) if wakes is not None else films.burn(node)
    return text


def film_text(project, sounds_too=True):
    nodes = {scene: films.scene_nodes(project, scene) for scene in (scenes.PARK, scenes.CRASH)}
    # Sounds stand before the first shot: inside a shot their times would count from its start.
    sounds = "".join("sound %s %g volume=%g\n" % sound for sound in SOUNDS) if sounds_too else ""
    text, start = HEAD + (SOUNDTRACK if sounds_too else "") + sounds + "scene scenes/%s.daidalos\n" % scenes.PARK, 0.0
    for name, scene, bars, lines, options in SHOTS:
        seconds = bars * BAR
        text += "shot %s %g %g scene=scenes/%s.daidalos %s%s\n" % (
            name, start, start + seconds, scene, options, " fade_in=0.8" if name == "wall" else "")
        text += lines(seconds) + "  cam.far 6000\n" + burning_lamps(nodes[scene], name)
        start += seconds
    return text
