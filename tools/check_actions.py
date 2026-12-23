#!/usr/bin/env python3
"""CI check of the Daidalos action manifest (api/ACTIONS).

  1. api/ACTIONS equals what `build/dai manifest` generates from the command registry (no hand edits, no drift)
  2. the manifest lints clean (Firn's linter tools/manifest-lint/manifest_lint.py, found through $FIRN, default /root/firn)

    python3 tools/check_actions.py            check
    python3 tools/check_actions.py --write    regenerate api/ACTIONS and docs/AGENT_API.md
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DAI = os.path.join(ROOT, "build", "dai")
GENERATED = {"api/ACTIONS": "manifest", "docs/AGENT_API.md": "docs"}
sys.path.insert(0, os.path.join(os.environ.get("FIRN", "/root/firn"), "tools", "manifest-lint"))


def generate(command):
    return subprocess.run([DAI, command], check=True, capture_output=True, text=True).stdout


def main():
    if not os.path.exists(DAI):
        print("FAIL build/dai is missing -- run ./build.sh")
        return 1
    bad = 0
    for name, command in GENERATED.items():
        path = os.path.join(ROOT, name)
        fresh = generate(command)
        if "--write" in sys.argv:
            open(path, "w", encoding="utf8").write(fresh)
            print("wrote " + name)
        elif not os.path.exists(path) or open(path, encoding="utf8").read() != fresh:
            print("FAIL %s is stale -- run: python3 tools/check_actions.py --write" % name)
            bad = 1
        else:
            print("ok   %s is current" % name)
    try:
        import manifest_lint
    except ImportError:
        print("skip manifest lint: Firn's manifest_lint not found (set $FIRN)")
        return bad
    result = manifest_lint.lint(generate("manifest"), "api/ACTIONS")
    for warning in result.warnings:
        print("warning: " + warning)
    for error in result.errors:
        print("FAIL " + error)
        bad = 1
    if not result.errors:
        print("ok   manifest lints clean (%d actions)" % len(result.actions))
    return bad


if __name__ == "__main__":
    sys.exit(main())
