#!/usr/bin/env python3
"""Gate: every kit.<name> is defined once. A later .inl would silently replace the earlier one."""
import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFINITION = re.compile(r"^\s*kit\.(\w+)\s*=(?!=)")


def definitions():
    found = defaultdict(list)
    sources = sorted((ROOT / "include" / "kit").glob("*.inl")) + [ROOT / "include" / "dai_prelude.h"]
    for path in sources:
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            match = DEFINITION.match(line)
            if match:
                found[match.group(1)].append(f"{path.relative_to(ROOT)}:{number}")
    return found


def main():
    twice = {name: places for name, places in definitions().items() if len(places) > 1}
    for name, places in sorted(twice.items()):
        print(f"kit.{name} is defined {len(places)} times: {', '.join(places)}")
    return 1 if twice else 0


if __name__ == "__main__":
    sys.exit(main())
