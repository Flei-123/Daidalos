"""tools/gpu_box end to end on this machine: packed, fetched, run and sent back, with a stand-in for `dai`."""
import http.server
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools", "gpu_box"))
import send  # noqa: E402

DAI = """#!/bin/sh
[ "$1" = fail ] && { echo '{"ok":false,"error":"no such film"}'; exit 1; }
[ "$1" = vanish ] && rm "$0"   # the run after this one breaks off
mkdir -p out && cat project/scenes/a.txt > "out/$1.txt" && echo "%s $LOCALAPPDATA" >> "out/$1.txt"
echo "a word before the answer"; echo '{"ok":true,"data":{"ms":7}}'
"""
passed = failed = 0


def check(good, what):
    global passed, failed
    passed, failed = passed + bool(good), failed + (not good)
    if not good:
        print("  FAIL", what)


class Shelf(http.server.SimpleHTTPRequestHandler):
    refusals = {}       # start of a path: how many more times the line is down for it

    def refused(self):
        for start in self.refusals:
            if self.path.startswith(start) and self.refusals[start] > 0:
                self.refusals[start] -= 1
                self.close_connection = True
                return True
        return False

    def do_GET(self):
        if not self.refused():
            super().do_GET()

    def do_PUT(self):
        if self.refused():
            return
        target = self.translate_path(self.path)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, "wb") as out:
            out.write(self.rfile.read(int(self.headers["Content-Length"])))
        self.send_response(201)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def log_message(self, *_):
        pass


def read(*path):
    with open(os.path.join(*path), encoding="utf-8") as f:
        return f.read()


def write(text, *path):
    path = os.path.join(*path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


class Desk:
    """A project, two builds of `dai`, the served folder and a machine."""

    def __init__(self, tmp):
        self.shelf, self.project, self.tmp = os.path.join(tmp, "shelf"), os.path.join(tmp, "project"), tmp
        write("the scene\n", self.project, "scenes", "a.txt")
        write("not needed", self.project, "cache", "big.bin")
        self.tools = {}
        for name in ("old", "new"):
            write(DAI % name, tmp, name)
            self.tools[name] = os.path.join(tmp, name)
            os.chmod(self.tools[name], 0o755)
        self.machine = {"lock": os.path.join(tmp, "gpu.lock"), "env": {"DAI_FFMPEG": "/bin/true"}}
        os.makedirs(self.shelf)
        handler = lambda *args: Shelf(*args, directory=self.shelf)      # noqa: E731
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def work(self, runs, while_waiting=None):
        send.pack(self.shelf, self.project, self.tools, runs, self.machine, "test")
        self.away = os.path.join(self.tmp, "away", "test")
        shutil.rmtree(self.away, ignore_errors=True)
        os.makedirs(self.away)
        shutil.copy(os.path.join(self.shelf, "box.py"), self.away)
        # no card here: nothing to wait for but the lock
        box = subprocess.Popen([sys.executable, "-I", os.path.join(self.away, "box.py"), "http://127.0.0.1:%d" % self.server.server_port],
                               env={**os.environ, "PATH": "/usr/bin:/bin"})
        if while_waiting:
            while_waiting()
        check(box.wait(90) == 0, "box.py ends by itself")
        return read(self.shelf, "log.txt").split("\n")[-2]

    def answers(self):
        return [json.loads(line) for line in read(self.shelf, "results.jsonl").splitlines()]


def good_job(desk):
    last = desk.work(["old: one x=1", "new: two", "three"])
    check(last.endswith("DONE"), "a good job ends with DONE: " + last)
    answers = desk.answers()
    check([a["name"] for a in answers] == ["1_one", "2_two", "3_three"], "every run answers, in order")
    check(answers[0]["answer"]["data"]["ms"] == 7, "the answer of `dai` comes back")
    check(read(desk.shelf, "out", "one.txt").startswith("the scene\nold "), "files come back, made by the build that was named")
    check(read(desk.shelf, "out", "two.txt").startswith("the scene\nnew "), "the second run uses the other build")
    check(read(desk.shelf, "out", "three.txt").startswith("the scene\nold "), "without a name it is the first build")
    check(os.path.join(desk.away, "cache") in read(desk.shelf, "out", "one.txt"), "caches go into the working folder")
    check(not os.path.exists(desk.away) and not os.path.exists(desk.machine["lock"]), "nothing is left on the machine")
    listing = subprocess.run(["tar", "-tf", os.path.join(desk.shelf, send.ARCHIVE)], capture_output=True, text=True).stdout
    check("project/scenes/a.txt" in listing and "big.bin" not in listing, "the project's cache stays here")


def bad_jobs(desk):
    last = desk.work(["fail", "one"])
    check(last.endswith("FAILED"), "a run that fails makes the job fail: " + last)
    check("no such film" in read(desk.shelf, "log.txt"), "the log says why")
    check(os.path.exists(os.path.join(desk.shelf, "out", "one.txt")), "the runs after it still go")
    pack, send.make_archive = send.make_archive, lambda *args: pack(*args)[::-1]
    try:
        check(desk.work(["one"]).endswith("FAILED") and "damaged" in read(desk.shelf, "log.txt"), "a damaged archive is not run")
    finally:
        send.make_archive = pack


def waits_for_the_lock(desk):
    write("somebody", desk.machine["lock"])

    def let_go():
        end = time.time() + 30
        while time.time() < end and not os.path.exists(os.path.join(desk.shelf, "log.txt")):
            time.sleep(0.2)
        check("another job holds the card" in read(desk.shelf, "log.txt"), "a held lock is waited for")
        os.remove(desk.machine["lock"])

    check(desk.work(["one"], let_go).endswith("DONE"), "it starts once the lock is free")


def line_drops(desk):
    """Down for a picture until the card is free again, and for one line of the log."""
    Shelf.refusals = {"/out/one.txt": 5, "/log.txt": 1}
    last = desk.work(["one"])
    check(last.endswith("DONE") and not any(Shelf.refusals.values()), "it gets through in the end: " + last)
    check(read(desk.shelf, "out", "one.txt").startswith("the scene"), "the file is there")
    check("1_one: started" in read(desk.shelf, "log.txt"), "no line of the log is missing")
    check(not os.path.exists(desk.away), "and nothing is left on the machine")


def fetch_drops(desk):
    """The archive is large: a line that drops while it comes over costs a retry, not the job."""
    Shelf.refusals = {"/" + send.ARCHIVE: 2}
    check(desk.work(["one"]).endswith("DONE") and not any(Shelf.refusals.values()), "the archive is fetched again")


def breaks_off(desk):
    """A run that breaks off the whole job must not take the files of the runs before it along."""
    Shelf.refusals = {"/out/vanish.txt": 5}
    last = desk.work(["vanish", "one"])
    check(last.endswith("FAILED") and "FileNotFoundError" in read(desk.shelf, "log.txt"), "the job fails: " + last)
    check(read(desk.shelf, "out", "vanish.txt").startswith("the scene"), "what was finished still comes back")


def start_line():
    line = send.start_command({"folder": "C:\\box", "python": "C:\\py\\python.exe"}, "http://far/secret/", "night")
    check("C:\\box\\night\\box.py" in line and "http://far/secret'" in line, "the start command names folder and address: " + line)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        table = Desk(folder)
        good_job(table)
        bad_jobs(table)
        waits_for_the_lock(table)
        line_drops(table)
        fetch_drops(table)
        breaks_off(table)
        start_line()
        table.server.shutdown()
    print("%d passed, %d failed" % (passed, failed))
    sys.exit(1 if failed else 0)
