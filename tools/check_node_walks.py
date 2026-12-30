#!/usr/bin/env python3
"""Gate: the game reads nodes in place while it walks the scene.

A node's record is several kilobytes. dai_doc_get copies it, and a copy of every node in every
system of every tick took 20 ms with a thousand nodes; dai_doc_peek hands out the record itself.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WALK = re.compile(r"for \(dai_node \w+ : (all_nodes\(|ids\)|nodes\)|children\))")
REACH = 5                               # lines of the body looked at
# These keep the copy, to change it or to compare it with another one.
ALLOWED = {"src/game/game_scene_load.cpp"}


def sources():
    yield from sorted((ROOT / "src" / "game").rglob("*.cpp"))
    yield from sorted((ROOT / "src" / "hud").rglob("*.cpp"))
    yield from sorted((ROOT / "src").glob("dai_doc_sync*.cpp"))


def main():
    faults = []
    for path in sources():
        name = str(path.relative_to(ROOT))
        lines = path.read_text(encoding="utf-8").splitlines()
        for number, line in enumerate(lines):
            if name not in ALLOWED and WALK.search(line) and "dai_doc_get(" in "\n".join(lines[number + 1:number + 1 + REACH]):
                faults.append(f"{name}:{number + 1}: use dai_doc_peek, dai_doc_get copies the whole record")
    print("\n".join(faults) if faults else "node walks: ok")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
