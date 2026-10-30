import os
import re
import shutil
import subprocess
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROJECT = os.path.join(ROOT, "projects", "OddJobs")
RUNTIME = os.path.join(ROOT, "build", "daidalos_runtime")
SCENES = ("scenes/eiffel.daiscene", "assets/Scenes/eiffel.daidalos")
SCRIPT_RE = re.compile(r"^(\s*script\s+)oj_game\.js\{[^}\n]*\}", re.M)


def field_text(fields):
    parts = []
    for k, v in fields.items():
        if isinstance(v, bool):
            v = "true" if v else "false"
        parts.append("%s=%s" % (k, v))
    return "oj_game.js{" + ",".join(parts) + "}"


def make_copy(fields, width=None, height=None, tag="oj"):
    work = tempfile.mkdtemp(prefix="%s-" % tag)
    proj = os.path.join(work, "OddJobs")
    shutil.copytree(PROJECT, proj, ignore=shutil.ignore_patterns("saves"))
    for rel in SCENES:
        path = os.path.join(proj, rel)
        if not os.path.exists(path):
            continue
        with open(path) as f:
            text = f.read()
        text, n = SCRIPT_RE.subn(lambda m: m.group(1) + field_text(fields), text)
        if n != 1:
            raise RuntimeError("GameLogic script field not found in %s" % rel)
        with open(path, "w") as f:
            f.write(text)
    if width and height:
        boot = os.path.join(proj, "boot.cfg")
        with open(boot) as f:
            text = f.read()
        text = re.sub(r"^width .*$", "width %d" % width, text, flags=re.M)
        text = re.sub(r"^height .*$", "height %d" % height, text, flags=re.M)
        with open(boot, "w") as f:
            f.write(text)
    return work, proj


def run(proj, frames, save_dir, shot=None, timeout=1200):
    cmd = [RUNTIME, proj, "--headless", str(frames), "--save-dir", save_dir]
    if shot:
        cmd += ["--shot", shot]
    env = dict(os.environ)
    env.setdefault("DAI_SHADER_DIR", os.path.join(ROOT, "shaders"))
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, cwd=ROOT, env=env)
    return p.returncode, p.stdout + p.stderr


def oj_lines(out):
    return [ln.strip() for ln in out.splitlines() if ln.strip().startswith("OJ ")]


def kv(line):
    out = {}
    for m in re.finditer(r'(\w+)=("([^"]*)"|\S+)', line):
        out[m.group(1)] = m.group(3) if m.group(3) is not None else m.group(2)
    return out


def cleanup(work):
    shutil.rmtree(work, ignore_errors=True)
