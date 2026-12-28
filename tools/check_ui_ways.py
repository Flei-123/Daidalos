#!/usr/bin/env python3
"""Gate: there is one UI (docs/UI.md). Fails when one of the four ways it replaced comes back."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# what it was -> how it would look if it returned
OLD_WAYS = {
    "immediate gui.*": r"\bgui\.[a-zA-Z]+\s*\(",
    "immediate gui binding": r"dai_script_bind_gui|\b(Rt)?GuiCmd\b",
    "retained ui.panel tree": r"\bui\.(panel|panelEnd|label|checkbox|separator|show_panel)\s*\(",
    "second HUD drawer": r"\bdai_hud_draw_screen\b",
    "word list beside the string tables": r"\b(var|let|const) WORDS\s*=",
}
SKIPPED = ("thirdparty/", "extern/", "tools/check_ui_ways.py")


def tracked_files():
    listed = subprocess.run(["git", "ls-files", "--cached", "--others", "--exclude-standard"],
                            cwd=ROOT, capture_output=True, text=True, check=True)
    return [name for name in listed.stdout.splitlines() if not name.startswith(SKIPPED)]


def findings():
    patterns = [(name, re.compile(pattern)) for name, pattern in OLD_WAYS.items()]
    for name in tracked_files():
        path = ROOT / name
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        if "\0" in text:
            continue
        for number, line in enumerate(text.splitlines(), 1):
            for way, pattern in patterns:
                if pattern.search(line):
                    yield f"{name}:{number}: {way}: {line.strip()[:100]}"


def main():
    found = list(findings())
    if found:
        print("\n".join(found))
        print(f"{len(found)} finding(s): use `ui` (docs/UI.md), there is no second way.")
        return 1
    print("ok: one UI way")
    return 0


if __name__ == "__main__":
    sys.exit(main())
