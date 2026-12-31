#!/usr/bin/env python3
"""Exports a game archive as a web page: tools/web/export_game.py <game.dpk> <folder>

A browser offers no system fonts, so the page brings one: DAI_FONT, else DejaVu Sans.
Serve the folder with tools/web/serve.py, or any host that sends the same headers.
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_programs

RUNTIME = "runtime_main"
DEFAULT_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"


def export(archive, folder):
    run_programs.build([os.path.join("examples", RUNTIME + ".cpp")])
    os.makedirs(folder, exist_ok=True)
    for suffix in (".js", ".wasm"):
        shutil.copy(os.path.join(run_programs.SITE, RUNTIME + suffix), folder)
    shutil.copy(os.path.join(HERE, "player", "index.html"), folder)
    shutil.copy(archive, os.path.join(folder, "game.dpk"))
    shutil.copy(os.environ.get("DAI_FONT", DEFAULT_FONT), os.path.join(folder, "font.ttf"))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    export(os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]))
    print(sys.argv[2])


if __name__ == "__main__":
    main()
