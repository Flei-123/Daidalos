"""The film file: sixteen bars at 96 beats a minute, 40 seconds. A shot is (name, scene, bars, lines)."""
import films
from film import blaze, camera, finale, ride_shots, rides, scenes, street, wall, wreck

FPS = 30
HEAD = """size 1920x1080
fps %d
tempo 96 4
effects quality=ultra look=lamplight
"""
SOUNDTRACK = """music music/whistle_peak_film.wav fade_out=1.5
bank assets/audio/bank.json
"""
BAR = 2.5                               # seconds at this tempo
# The engine's wet ground, by shot. Much of it mirrors the lamps in the road, but turns open snow
# into an ice rink: the shots that look over snow only get a little.
WET = {"wall": 0.8, "street": 0.75, "break": 0.3, "impact": 0.8, "hit": 0.85, "fire": 0.25, "after": 0.25}

# What is sharp: metres, or a node the camera stays with.
FOCUS = {"wall": "@Wall1_1", "street": "9", "top": "30", "fire": "@LostTV", "after": "@LostTV"}


def wall_shot(seconds):
    return ("  cam.eye 0.5,1.25,45.8 0,1.4,44.2\n  cam.target 0,1.45,40\n  cam.lens 38\n"
            "  Tilly.anim wave\n  env.exposure 0:0.7 1.2:1.2\n" + wall.wake_tracks(0.5, 0.11))


def street_shot(seconds):
    return ("  cam.eye 0.9,1.0,27.5 -0.3,1.9,13\n  cam.target -0.2,3.4,0 0,4.2,-30\n  cam.lens 22\n  Tilly.anim idle\n"
            + street.weather_tracks() + street.swing_tracks(seconds))


def eyes_shot(seconds):
    return ride_shots.eyes(seconds) + "  Tilly.anim still\n  Rider.screen.brightness 1.5\n"


def on_the_rails(shot):
    return lambda seconds: shot(seconds) + "  Tilly.anim idle\n  Rider.screen.brightness 1.5\n"


def after_street(shot):
    return lambda seconds: shot(seconds) + street.weather_tracks(on=False)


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
            "  cam.shake 0.015 %.2f:0.015 %.2f:0.15 %.2f:0.03\n" % (blaze.STRIKE, blaze.STRIKE + 0.15, seconds)
            + "  cam.shake_rate 12\n  env.exposure 1.3\n  Rider.screen.brightness 1.5\n  Tilly.anim startled\n"
            + "  SnowfallStreet.emitter.rate 0\n  SnowfallSquare.emitter.rate 0\n  SnowfallVerge.emitter.rate 120\n" + blaze.strike_tracks(seconds))


def fire_shot(seconds):
    return ("  cam.eye 15,1.3,66.5 12.8,1.6,65\n  cam.target 4,1.9,54.5\n  cam.lens 32\n  env.exposure 0.95\n"
            "  Edge.renderer.enabled ease=hold 0:0 1.50:1 1.533:0\n" + blaze.fire_tracks(grows=1.6) + blaze.put_out()
            + sparks_off())


def after_shot(seconds):
    return (finale.shot(scenes.LOST_TV) + "  env.exposure 1.15\n  Tilly.anim idle\n" + blaze.fire_tracks(45, 9) + blaze.put_out()
            + sparks_off())


SHOTS = [("wall", scenes.PARK, 2, wall_shot, ""),
         ("street", scenes.PARK, 2, street_shot, "warmup=4"),
         ("climb", scenes.PARK, 2, after_street(on_the_rails(ride_shots.climb)), "warmup=3"),
         ("chain", scenes.PARK, 1, on_the_rails(ride_shots.chain), "warmup=3"),
         ("top", scenes.PARK, 2, on_the_rails(ride_shots.top), "warmup=3 dissolve=0.4"),
         ("eyes", scenes.PARK, 1, eyes_shot, "warmup=3"),
         ("drop", scenes.PARK, 1, on_the_rails(ride_shots.drop), "warmup=3"),
         ("break", scenes.CRASH, 1, break_shot, "speed=0.5"),
         ("impact", scenes.CRASH, 1, impact_shot, "warmup=1.0 speed=0.5"),
         ("hit", scenes.CRASH, 0.5, hit_shot, "warmup=2.25 speed=0.5"),
         ("fire", scenes.CRASH, 1, fire_shot, "warmup=6"),
         ("after", scenes.CRASH, 1.5, after_shot, "warmup=6 fade_out=0.8")]
# event, seconds of the film, volume: the effects lie on top of the score and must not clip it
SOUNDS = [("wake", 0.0, 0.35), ("whistle_short", 1.6, 0.35), ("whistle_long", 2.1, 0.35), ("street", 5.0, 0.4),
          ("climb", 10.0, 0.42), ("top", 17.5, 0.32), ("eyes", 22.5, 0.35), ("drop", 25.0, 0.55), ("snap", 28.4, 0.55),
          ("sparks", 28.45, 0.25), ("fall", 29.2, 0.4), ("crash", 32.8, 0.55), ("thud", 33.5, 0.32), ("fire", 33.75, 0.55),
          ("whistle_short", 38.6, 0.35)]
LAST_SHOT = BAR * sum(bars for _, _, bars, _, _ in SHOTS[:-1])
SOUNDS += [("switch_on", LAST_SHOT + at, 0.3) for at in finale.switch_times()]


def burning_lamps(nodes, shot):
    """Keys for the lamp groups: the street wakes them one by one, everywhere else they burn."""
    groups = {node["id"]: node["name"] for node in nodes if "lamps.js" in node.get("script", "")}
    text = ""
    for node in films.lamps(nodes):
        text += street.lamp_track(node, groups[node["parent"]]) if shot == "street" else films.burn(node)
    return text


def film_text(project, sounds_too=True, fps=FPS):
    nodes = {scene: films.scene_nodes(project, scene) for scene in (scenes.PARK, scenes.CRASH)}
    # Sounds stand before the first shot: inside a shot their times would count from its start.
    sounds = "".join("sound %s %g volume=%g\n" % sound for sound in SOUNDS) if sounds_too else ""
    text, start = HEAD % fps + (SOUNDTRACK if sounds_too else "") + sounds + "scene scenes/%s.daidalos\n" % scenes.PARK, 0.0
    for name, scene, bars, lines, options in SHOTS:
        seconds = bars * BAR
        text += "shot %s %g %g scene=scenes/%s.daidalos %s%s\n" % (
            name, start, start + seconds, scene, options, " fade_in=0.8" if name == "wall" else "")
        text += (lines(seconds) + "  cam.far 6000\n  cam.focus %s\n" % FOCUS.get(name, "@Rider") + burning_lamps(nodes[scene], name) + rides.tracks(start, seconds)
                 + "  env.wet %g\n" % WET.get(name, 0))
        start += seconds
    return text
