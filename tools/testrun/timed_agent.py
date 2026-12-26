#!/usr/bin/env python3
"""Runs tests/test_agent.py and reports the seconds of each of its steps, the slow part of the agent lane."""
import functools
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tests"))
import test_agent  # noqa: E402

STEPS = ("build_scene", "play", "render_effects", "failures", "ship", "textures", "asset_library", "command_line_and_mcp")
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


def main():
    for name, step in list(vars(test_agent).items()):
        if callable(step) and (name in STEPS or name.endswith("_checks")):
            setattr(test_agent, name, timed(name, step))
    return test_agent.main()


if __name__ == "__main__":
    sys.exit(main())
