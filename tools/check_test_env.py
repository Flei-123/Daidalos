#!/usr/bin/env python3
"""Gate: tests set the environment through tests/env.hpp, so every suite builds on Windows too."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HELPER = "env.hpp"
DIRECT = re.compile(r"\b(setenv|unsetenv|_putenv_s|_putenv)\s*\(")


def findings():
    for path in sorted((ROOT / "tests").glob("*.[ch]pp")):
        if path.name == HELPER:
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="ignore").splitlines(), 1):
            if DIRECT.search(line):
                yield f"tests/{path.name}:{number}: use set_env/unset_env of tests/{HELPER}: {line.strip()}"


if __name__ == "__main__":
    found = list(findings())
    for line in found:
        print(line)
    sys.exit(1 if found else 0)
