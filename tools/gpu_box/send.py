#!/usr/bin/env python3
"""Packs a project and `dai` for a machine with a graphics card, where box.py runs them.

    tools/gpu_box/send.py FOLDER ADDRESS --project examples/night_shift/project \\
        --run "film.render project=project film=night_shift.film out=out/night_shift.mp4 samples=8"

FOLDER is what ADDRESS serves, for GET and PUT, to the machine. Prints the command that starts the
work over there. Its last line in FOLDER/log.txt is DONE or FAILED; what the runs wrote into out/ is
then in FOLDER/out/, what they answered in FOLDER/results.jsonl.

Old against new: --dai old=PATH --dai new=PATH --run "old: perf ..." --run "new: perf ...", one after the other.
"""
import argparse
import hashlib
import json
import os
import shlex
import shutil
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
WINDOWS_DAI = os.path.join(ROOT, "build-win", "dai.exe")
ARCHIVE = "box.tar.zst"
LEAVE_OUT = ["cache", ".git"]


def put_tool(source, target):
    with open(source, "rb") as f:
        windows = f.read(2) == b"MZ"
    if windows:
        subprocess.run(["x86_64-w64-mingw32-strip", "-o", target, source], check=True)
    else:
        shutil.copy2(source, target)


def make_archive(path, project, tools):
    with tempfile.TemporaryDirectory(prefix="gpu-box-") as stage:
        os.mkdir(os.path.join(stage, "bin"))
        for name, source in tools.items():
            put_tool(source, os.path.join(stage, "bin", name + ".exe"))
        os.symlink(os.path.abspath(project), os.path.join(stage, "project"))
        without = ["--exclude=project/" + name for name in LEAVE_OUT]
        subprocess.run(["tar", "-C", stage, "-h", "--zstd", "-cf", path] + without + ["bin", "project"],
                       check=True, env={**os.environ, "ZSTD_NBTHREADS": "8"})
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def read_run(text, number, tools):
    """'old: perf project=project' names the tool, without a name it is the first."""
    words = shlex.split(text)
    tool = next(iter(tools))
    if words[0].endswith(":"):
        tool, words = words[0][:-1], words[1:]
    if tool not in tools or not words:
        raise SystemExit("cannot run '%s'; there are: %s" % (text, ", ".join(tools)))
    return {"name": "%d_%s" % (number, words[0]), "tool": tool, "args": words}


def pack(folder, project, tools, runs, machine, name, minutes=170):
    """Leaves in `folder` all that box.py asks for."""
    os.makedirs(folder, exist_ok=True)
    for old in ("log.txt", "results.jsonl"):
        if os.path.exists(os.path.join(folder, old)):
            os.remove(os.path.join(folder, old))
    shutil.rmtree(os.path.join(folder, "out"), ignore_errors=True)
    job = {"name": name, "archive": ARCHIVE, "sha256": make_archive(os.path.join(os.path.abspath(folder), ARCHIVE), project, tools),
           "lock": machine["lock"], "env": machine["env"], "minutes": minutes,
           "runs": [read_run(text, i + 1, tools) for i, text in enumerate(runs)]}
    with open(os.path.join(folder, "job.json"), "w", encoding="utf-8") as f:
        json.dump(job, f, indent=1)
    shutil.copy(os.path.join(HERE, "box.py"), folder)


def start_command(machine, address, name):
    """For PowerShell: starts box.py so that it outlives the shell."""
    at = machine["folder"] + "\\" + name
    return ("$d='{at}'; New-Item -ItemType Directory -Force $d | Out-Null; curl.exe -s -S -f -o \"$d\\box.py\" '{address}/box.py'; "
            "Invoke-CimMethod Win32_Process -MethodName Create -Arguments @{{CommandLine='\"{python}\" -I \"{at}\\box.py\" {address}'; "
            "CurrentDirectory=$d}} | Select-Object ReturnValue,ProcessId").format(at=at, address=address.rstrip("/"), python=machine["python"])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder")
    parser.add_argument("address")
    parser.add_argument("--project", required=True, help="becomes the folder 'project' over there")
    parser.add_argument("--run", action="append", required=True, help="the words after `dai`; paths start at the working folder")
    parser.add_argument("--dai", action="append", default=[], metavar="NAME=PATH", help="default: new=build-win/dai.exe")
    parser.add_argument("--machine", default="FLEI-ONE", help="one of machines.json")
    parser.add_argument("--minutes", type=int, default=170, help="longest time of one run")
    options = parser.parse_args()
    with open(os.path.join(HERE, "machines.json"), encoding="utf-8") as f:
        machine = json.load(f)[options.machine]
    tools = dict(pair.split("=", 1) for pair in options.dai) or {"new": WINDOWS_DAI}
    name = os.path.basename(ROOT)
    pack(options.folder, options.project, tools, options.run, machine, name, options.minutes)
    print("%.0f MB in %s" % (os.path.getsize(os.path.join(options.folder, ARCHIVE)) / 1e6, options.folder))
    print("start it on %s (PowerShell):\n%s" % (options.machine, start_command(machine, options.address, name)))
    print("then wait for DONE or FAILED in %s" % os.path.join(os.path.abspath(options.folder), "log.txt"))


if __name__ == "__main__":
    main()
