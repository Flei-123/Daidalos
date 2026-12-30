"""Depth (src/rhi_vulkan_depth.hpp): with a camera nobody set up, what is 2 cm from the eye is
seen, and two surfaces 5 cm apart do not flicker into each other kilometres away.

    DAI=build/dai python3 tests/agent_depth.py <out folder>
"""
import math
import os

DAY = "sky=1,1,1 ground=1,1,1 ambient=1.5 fog=0"
RED, GREEN, BLUE = [0.9, 0.02, 0.02], [0.02, 0.8, 0.02], [0.02, 0.02, 0.9]
EYE = [0.0, 1.0, 0.0]
PICTURE = dict(width=320, height=180, fov=60, effects="antialias=off", occlusion=False)
CLIPPED_NEAR = 0.1          # the near plane cameras had before: the control that the check can fail
DISTANCES = (3000.0, 4500.0)
APART = 0.05                # metres between the two surfaces
TILT = 25.0                 # degrees: depth changes from pixel to pixel across a tilted wall


def is_red(c): return c[0] > 60 and c[0] > 2 * c[1] and c[0] > 2 * c[2]
def is_green(c): return c[1] > 60 and c[1] > 2 * c[0] and c[1] > 2 * c[2]


def new_project(dai, project):
    scene = dict(project=project, scene="scenes/depth.daidalos")
    dai.ok("project.create", path=project)
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="World", kind="empty", props={"environment": DAY}, **scene)
    dai.ok("scene.add", name="Camera", kind="camera", position=EYE, look_at=[0, 1, -1], **scene)
    return scene


def near_checks(dai, check, tmp, png_samples):
    scene = new_project(dai, os.path.join(tmp, "DepthNear"))
    # its face 2.1 cm before the eye, half as high as the view there
    dai.ok("scene.add", name="Plate", kind="box", size=[0.012, 0.012, 0.001], position=[0, 1, -0.0215],
           motion="static", color=RED, **scene)
    dai.ok("scene.add", name="Far", kind="box", size=[20, 20, 0.1], position=[0, 1, -10], motion="static",
           color=BLUE, **scene)

    def plate_places(name):
        path = os.path.join(tmp, name + ".png")
        dai.ok("render.shot", out=path, **PICTURE, **scene)
        width, height, pixels = png_samples(path, 1)
        columns = len(pixels) // height     # png_samples leaves the last column out
        half = int(height * 0.2)        # well inside the plate, which reaches 0.25 of the height
        return [pixels[(height // 2 + dy) * columns + width // 2 + dx] for dx in (-half, 0, half) for dy in (-half, 0, half)]

    seen = plate_places("near")
    check(all(is_red(c) for c in seen), "2 cm from the eye the whole plate is seen: %s" % (seen,))
    dai.ok("scene.set", node="Camera", props={"camera.near": CLIPPED_NEAR}, **scene)
    clipped = plate_places("near-clipped")
    check(not any(is_red(c) for c in clipped), "a near plane of 10 cm cuts it away: %s" % (clipped,))


def add_pair(dai, scene, name, middle, size, front_first):
    """A red wall with a green one APART behind it. Which is drawn first decides a tie."""
    turn = math.radians(TILT)
    behind = [middle[0] - math.sin(turn) * APART, middle[1], middle[2] - math.cos(turn) * APART]
    walls = [(name + "Front", middle, RED), (name + "Back", behind, GREEN)]
    for wall, position, color in walls if front_first else walls[::-1]:
        dai.ok("scene.add", name=wall, kind="box", size=[size, size, 0.002], position=position,
               rotation=[0, TILT, 0], motion="static", color=color, **scene)


def far_checks(dai, check, tmp, png_samples):
    for distance in DISTANCES:
        scene = new_project(dai, os.path.join(tmp, "DepthFar%d" % distance))
        size, aside = 0.35 * distance, 0.25 * distance
        add_pair(dai, scene, "Left", [-aside, 1, -distance], size, True)
        add_pair(dai, scene, "Right", [aside, 1, -distance], size, False)
        for step in range(3):               # flicker shows as the camera creeps
            path = os.path.join(tmp, "far%d-%d.png" % (distance, step))
            eye = [EYE[0] + 0.37 * step, EYE[1] + 0.21 * step, EYE[2] + 0.13 * step]
            dai.ok("render.shot", out=path, eye=eye, target=[eye[0], eye[1], eye[2] - 1], **PICTURE, **scene)
            pixels = png_samples(path, 1)[2]
            red, green = sum(map(is_red, pixels)), sum(map(is_green, pixels))
            check(red > len(pixels) // 20 and green == 0,
                  "%d m, view %d: only the front walls (%d red, %d green pixels)" % (distance, step, red, green))


def depth_checks(dai, check, tmp, png_samples):
    os.makedirs(tmp, exist_ok=True)
    near_checks(dai, check, tmp, png_samples)
    far_checks(dai, check, tmp, png_samples)


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    depth_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.png_samples)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)
