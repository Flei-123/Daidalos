#!/usr/bin/env python3
"""Gate and reader of tools/sources.txt, the one list of source files.

  tools/check_sources.py                   every source is listed, no build file keeps its own list
  tools/check_sources.py --files G [G...]  the files of these groups, one per line
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIST = "tools/sources.txt"
SHELL_BUILDS = ["build.sh", "build_win.sh", "build_web.sh"]
# Not after a slash: that is a sibling repository, unless CMake spells out this one.
SOURCE = re.compile(r"(?:(?<![/\w])|SOURCE_DIR\}/)src/[\w/{},*$.]*\.cpp")
# A test or a small tool may name the few files it links.
OWN_PROGRAM = re.compile(r"\b(tests|tools)/[\w/*]+\.cpp|^\s*(dai_test|add_executable|set_source_files_properties)\b")


def read_groups():
    groups = {}
    with open(os.path.join(ROOT, LIST), encoding="utf-8") as lines:
        for line in lines:
            words = line.split("#")[0].split()
            if words:
                groups.setdefault(words[0], []).extend(words[1:])
    return groups


def files_of(patterns):
    files, dead = [], []
    for pattern in patterns:
        found = sorted(glob.glob(pattern.lstrip("!"), root_dir=ROOT))
        if not found:
            dead.append(pattern)
        if pattern.startswith("!"):
            files = [f for f in files if f not in found]
        else:
            files += [f for f in found if f not in files]
    return files, dead


def list_problems(groups):
    listed, problems = {}, []
    for group, patterns in groups.items():
        files, dead = files_of(patterns)
        problems += ["%s: %s matches nothing" % (group, pattern) for pattern in dead]
        for file in files:
            if file in listed:
                problems.append("%s is in %s and in %s" % (file, listed[file], group))
            listed[file] = group
    for file in sorted(glob.glob("src/**/*.cpp", root_dir=ROOT, recursive=True)):
        if file not in listed:
            problems.append("%s is in no group of %s" % (file, LIST))
    return problems


def statements(path):
    """Logical lines: a shell line with its continuations, a CMake command."""
    with open(os.path.join(ROOT, path), encoding="utf-8") as file:
        text = "\n".join(line for line in file.read().split("\n") if not line.lstrip().startswith("#"))
    if path.endswith(".txt"):
        return re.findall(r"^\s*\w+\s*\([^()]*(?:\([^()]*\)[^()]*)*\)", text, re.M)
    return text.replace("\\\n", " ").split("\n")


def own_lists(path):
    return ["%s names sources itself: %s" % (path, statement.strip()[:100])
            for statement in statements(path)
            if SOURCE.search(statement) and not OWN_PROGRAM.search(statement) and "grep" not in statement]


def main():
    groups = read_groups()
    if sys.argv[1:2] == ["--files"]:
        for group in sys.argv[2:]:
            if group not in groups:
                sys.exit("%s has no group '%s'" % (LIST, group))
            print("\n".join(files_of(groups[group])[0]))
        return
    problems = list_problems(groups)
    for path in SHELL_BUILDS + sorted(glob.glob("tools/build_*.sh", root_dir=ROOT)) + ["CMakeLists.txt"]:
        problems += own_lists(path)
    print("\n".join(problems) or "ok: %d groups, every source listed once" % len(groups))
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
