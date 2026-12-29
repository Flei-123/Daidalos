"""Runs `dai` on the graphics card of this machine and sends back what comes out.

    python -I box.py ADDRESS

ADDRESS answers GET and PUT; send.py has put there what to do. What goes back: log.txt (its last
line is DONE or FAILED), results.jsonl and every file the runs leave in out/. The folder this file
lies in is the working folder and is gone afterwards. Standard library only: nothing to install.
"""
import contextlib
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.parse
import urllib.request

# An idle desktop shows up to 40 % on a card that has clocked itself down, but not four times in a row.
BUSY_PERCENT, BUSY_MEGABYTES = 35, 6000
CALM_LOOKS, LOOK_SECONDS = 4, 5
STALE_LOCK_SECONDS = 3600
SEND_TRIES, SEND_PAUSE_SECONDS = 6, 10
CHUNK = 1 << 20
# Whoever sits at the machine comes first.
IN_THE_BACKGROUND = getattr(subprocess, "BELOW_NORMAL_PRIORITY_CLASS", 0)
web = urllib.request.build_opener(urllib.request.ProxyHandler({}))


class Far:
    """The other end: files by name."""

    def __init__(self, address):
        self.address = address.rstrip("/")

    def url(self, name):
        return self.address + "/" + urllib.parse.quote(name.replace(os.sep, "/"))

    def fetch(self, name):
        with web.open(self.url(name), timeout=60) as answer, open(name, "wb") as out:
            shutil.copyfileobj(answer, out, CHUNK)

    def send(self, name):
        for left in reversed(range(SEND_TRIES)):
            try:
                with open(name, "rb") as data:
                    size = {"Content-Length": str(os.path.getsize(name))}
                    web.open(urllib.request.Request(self.url(name), data, size, method="PUT"), timeout=600).close()
                return
            except OSError:
                if not left:
                    raise
                time.sleep(SEND_PAUSE_SECONDS)


class Log:
    def __init__(self, far):
        self.far, self.last = far, ""

    def say(self, text):
        if text == self.last:       # still waiting for the same thing
            return
        self.last = text
        with open("log.txt", "a", encoding="utf-8") as out:
            out.write(time.strftime("%H:%M:%S ") + text + "\n")
        self.far.send("log.txt")


def unpack(far, job):
    far.fetch(job["archive"])
    with open(job["archive"], "rb") as f:
        found = hashlib.sha256()
        for block in iter(lambda: f.read(CHUNK), b""):
            found.update(block)
    if found.hexdigest() != job["sha256"]:
        raise RuntimeError("the archive arrived damaged")
    subprocess.run(["tar", "-xf", job["archive"]], check=True)
    os.remove(job["archive"])


def card_is_busy():
    """Why this is no moment to start, or nothing."""
    out = subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,memory.used", "--format=csv,noheader,nounits"],
                         capture_output=True, text=True, timeout=30, check=True).stdout
    percent, megabytes = (int(v) for v in out.splitlines()[0].split(","))
    if megabytes >= BUSY_MEGABYTES:
        return "somebody else has filled the card"
    return "the card is at work" if percent >= BUSY_PERCENT else ""


class Lock:
    """One job at a time: a file every tool on this machine looks at before it uses the card."""

    def __init__(self, path):
        self.path = path

    def refresh(self):
        os.utime(self.path)

    @contextlib.contextmanager
    def held(self, owner, log):
        while not self.take(owner):
            log.say("another job holds the card")
            time.sleep(LOOK_SECONDS)
        try:
            yield
        finally:
            os.remove(self.path)

    def take(self, owner):
        try:
            with open(self.path, "x", encoding="utf-8") as out:
                out.write(owner)
            return True
        except FileExistsError:
            with contextlib.suppress(OSError):
                if time.time() - os.path.getmtime(self.path) > STALE_LOCK_SECONDS:
                    os.remove(self.path)
            return False


def wait_until_idle(lock, log):
    if not shutil.which("nvidia-smi"):
        return
    calm = 0
    while calm < CALM_LOOKS:
        busy = card_is_busy()
        if busy:
            log.say(busy)
        calm = 0 if busy else calm + 1
        lock.refresh()
        time.sleep(LOOK_SECONDS)


def answer_in(text):
    lines = [line for line in text.splitlines() if line.startswith("{")]
    return json.loads(lines[-1]) if lines else {"ok": False, "error": text[-800:]}


def run(job, one, lock, log):
    command = [os.path.abspath(os.path.join("bin", one["tool"] + ".exe"))] + one["args"]
    # everything a run caches lies in here and goes with it
    env = {**os.environ, "LOCALAPPDATA": os.path.abspath("cache"), **job["env"]}
    start = time.time()
    with open("said.txt", "w+", encoding="utf-8", errors="replace") as said:
        process = subprocess.Popen(command, stdout=said, stderr=subprocess.STDOUT, env=env, creationflags=IN_THE_BACKGROUND)
        while True:
            try:
                code = process.wait(60)
                break
            except subprocess.TimeoutExpired:
                minutes = (time.time() - start) / 60
                log.say("%s: %d min so far" % (one["name"], minutes))
                lock.refresh()
                if minutes > job["minutes"]:
                    process.kill()
        said.seek(0)
        answer = answer_in(said.read())
    return {"name": one["name"], "seconds": round(time.time() - start, 2), "exit": code, "answer": answer}


def went_well(result):
    return result["exit"] == 0 and result["answer"].get("ok", True)


def outcome(folder="out"):
    return {os.path.join(at, f) for at, _, files in os.walk(folder) for f in files}


def work(job, far, log):
    """True when every run went well."""
    good, known = True, set()
    lock = Lock(job["lock"])
    with lock.held(job["name"], log):
        for one in job["runs"]:
            wait_until_idle(lock, log)
            log.say("%s: started" % one["name"])
            result = run(job, one, lock, log)
            with open("results.jsonl", "a", encoding="utf-8") as out:
                out.write(json.dumps(result) + "\n")
            good = good and went_well(result)
            log.say("%s: %.1f s, %s" % (one["name"], result["seconds"], "ok" if went_well(result) else json.dumps(result["answer"])[:400]))
            for name in ["results.jsonl"] + sorted(outcome() - known):
                far.send(name)
            known = outcome()
    return good


def main(address):
    folder = os.path.dirname(os.path.abspath(__file__))
    os.chdir(folder)
    far = Far(address)
    log = Log(far)
    try:
        far.fetch("job.json")
        with open("job.json", encoding="utf-8") as f:
            job = json.load(f)
        unpack(far, job)
        os.makedirs("out", exist_ok=True)
        good = work(job, far, log)
    except Exception as error:      # whatever it is, the other end is waiting for a last line
        log.say("%s: %s" % (type(error).__name__, error))
        good = False
    log.say("DONE" if good else "FAILED")
    os.chdir(os.path.dirname(folder))
    shutil.rmtree(folder, ignore_errors=True)


if __name__ == "__main__":
    main(sys.argv[1])
