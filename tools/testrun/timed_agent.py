#!/usr/bin/env python3
"""Runs tests/test_agent.py and reports the seconds of each of its steps, the slow part of the agent lanes.

    timed_agent.py          everything
    timed_agent.py 1/3      the steps of the first game and every third group of checks
    timed_agent.py 2/3      every third group from the second on, and so on
"""
import functools
import itertools
import os
import sys
import time

# test_agent reads argv[1] as the path of dai, so take ours out first.
PART, PARTS = (int(n) for n in (sys.argv.pop(1) if len(sys.argv) > 1 else "1/1").split("/"))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tests"))
import test_agent  # noqa: E402

FIRST = "build_scene"       # makes the project other steps use, so every part needs it
STEPS = (FIRST, "play", "render_effects", "failures", "ship", "foreign_shaders", "saves_of_two_games", "textures",
         "asset_library", "command_line_and_mcp")
SHORTEST = 5.0      # seconds; shorter steps would only bury the long ones


def timed(name, step):
    @functools.wraps(step)
    def run(*args, **kwargs):
        start = time.monotonic()
        try:
            return step(*args, **kwargs)
        finally:
            seconds = time.monotonic() - start
            if seconds >= SHORTEST and os.environ.get("LANE_RESULT"):
                with open(os.environ["LANE_RESULT"], "a") as result:
                    result.write("time agent:%s %ds load %.0f\n" % (name, seconds, os.getloadavg()[0]))
    return run


def only_part(name, step, part, parts, turn):
    """A group of checks runs in the part whose turn it is; `turn` counts the groups as they are called."""
    @functools.wraps(step)
    def run(*args, **kwargs):
        mine = part == 0 if name in STEPS else next(turn) % parts == part
        return step(*args, **kwargs) if mine or name == FIRST else None
    return run


def main():
    turn = itertools.count()
    for name, step in list(vars(test_agent).items()):
        if callable(step) and (name in STEPS or name.endswith("_checks")):
            setattr(test_agent, name, only_part(name, timed(name, step), PART - 1, PARTS, turn))
    return test_agent.main()


if __name__ == "__main__":
    sys.exit(main())
