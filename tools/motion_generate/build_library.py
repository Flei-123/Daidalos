"""Builds assets/motion from the CC0 packs and the generated BVH files.

  build_library.py --dai build/dai --packs DIR --bvh DIR [--reject FILE] [--quality FILE]

Every generated clip is checked (checks.py); what fails is listed in the
quality file so it can be generated again with another seed.
"""
import argparse
import json
import os
import pathlib
import shutil
import subprocess

import prompts

HERE = pathlib.Path(__file__).parent
LIBRARY = HERE.parents[1] / "assets" / "motion"
CC0 = "CC0 1.0"
GENERATED = "NVIDIA Open Model License (generated output)"
PACKS = ("UAL1_Standard_RM.glb", "UAL2_Standard_RM.glb")
# What the import check may report before a generated motion is thrown away.
MAX_JITTER_DEG, MAX_KNEE_BACK_DEG, MAX_GLIDE = 40, 25, 0.2
# Feet of these legitimately move while low.
GLIDING = ("crawl", "swim", "slide", "drown", "lie_", "get_up", "trip", "slip", "die_", "faint", "dance", "push", "creep", "mop")


def run(dai, **params):
    """Imports one file; returns the check results of its motions, None on failure."""
    args = [str(dai), "motion.import"] + [f"{k}={v}" for k, v in params.items()]
    done = subprocess.run(args, capture_output=True, text=True, timeout=300)
    answer = next((l for l in done.stdout.splitlines() if l.startswith("{")), "{}")
    result = json.loads(answer)
    if not result.get("ok"):
        print("import failed:", params.get("name"), done.stdout[-300:])
        return None
    return result["data"]["motions"]


def problems(name, check):
    found = []
    if check["jitter_deg"] > MAX_JITTER_DEG:
        found.append(f"jitter {check['jitter_deg']:.0f}")
    if check["knee_back_deg"] > MAX_KNEE_BACK_DEG:
        found.append(f"knee backwards {check['knee_back_deg']:.0f}")
    if check["glide"] > MAX_GLIDE and not name.startswith(GLIDING):
        found.append(f"feet glide {check['glide']:.2f}")
    return found


def pack_rows():
    for line in (HERE / "quaternius.txt").read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            yield line.split("|")


def import_packs(dai, folder, out):
    files = {name: next(pathlib.Path(folder).rglob(name)) for name in PACKS}
    names = {name: glb_animations(path) for name, path in files.items()}
    for clip, name, words, words_de in pack_rows():
        pack = next(p for p in PACKS if clip in names[p])
        source = "Quaternius Universal Animation Library" + (" 2" if pack.startswith("UAL2") else "")
        run(dai, file=files[pack], clip=clip, name=name, words=words, words_de=words_de, source=source, license=CC0,
            loop=str(clip.endswith("_Loop")).lower(), library=out)


def glb_animations(path):
    data = path.read_bytes()
    size = int.from_bytes(data[12:16], "little")
    return [a["name"] for a in json.loads(data[20:20 + size])["animations"]]


def import_generated(dai, folder, out, rejected):
    """A motion that fails the check is imported into a scratch library only."""
    report = {}
    scratch = pathlib.Path(folder).parent / "rejected"
    for p in prompts.read():
        bvh = pathlib.Path(folder) / f"{p.name}.bvh"
        if p.name in rejected or not bvh.exists():
            continue
        extra = {"find_loop": "true"} if p.loop else {"loop": "false"}
        common = dict(file=bvh, name=p.name, words=p.words, words_de=p.words_de, source="NVIDIA Kimodo SOMA-RP v1.2",
                      license=GENERATED, prompt=p.text, **extra)
        tried = run(dai, library=scratch, **common)
        if tried is None:
            continue
        report[p.name] = dict(tried[0], problems=problems(p.name, tried[0]))
        if not report[p.name]["problems"]:
            run(dai, library=out, **common)
    shutil.rmtree(scratch, ignore_errors=True)
    return report


def rows(path):
    return [line.split("|") for line in path.read_text(encoding="utf-8").splitlines() if line and not line.startswith("#")]


def compose(dai, out):
    for name, legs, upper, words, words_de in rows(HERE / "composed.txt"):
        licences = {c["name"]: c["license"] for c in json.loads((out / "library.json").read_text())["clips"]}
        args = [str(dai), "motion.combine", f"name={name}", f"legs={legs}", f"upper={upper}", f"words={words}",
                f"words_de={words_de}", f"license={' + '.join(sorted({licences[legs], licences[upper]}))}", f"library={out}"]
        done = subprocess.run(args, capture_output=True, text=True, timeout=300, env=dict(os.environ, DAI_MOTION_DIR=str(out)))
        if '"ok":true' not in done.stdout:
            print("compose failed:", name, done.stdout[-300:])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dai", required=True)
    parser.add_argument("--packs", required=True)
    parser.add_argument("--bvh", required=True)
    parser.add_argument("--reject", default=HERE / "rejected.txt", help="names sorted out by eye, one per line")
    parser.add_argument("--quality", help="JSON file for the check results")
    args = parser.parse_args()
    rejected = {row[0] for row in rows(pathlib.Path(args.reject))}
    shutil.rmtree(LIBRARY / "clips", ignore_errors=True)
    (LIBRARY / "library.json").unlink(missing_ok=True)
    import_packs(args.dai, args.packs, LIBRARY)
    report = import_generated(args.dai, args.bvh, LIBRARY, rejected)
    compose(args.dai, LIBRARY)
    if args.quality:
        pathlib.Path(args.quality).write_text(json.dumps(report, indent=1))
    index = json.loads((LIBRARY / "library.json").read_text(encoding="utf-8"))
    failed = sorted(name for name, found in report.items() if found["problems"])
    print(f"library: {len(index['clips'])} motions, {len(failed)} generated ones failed the checks: {' '.join(failed)}")


if __name__ == "__main__":
    main()
