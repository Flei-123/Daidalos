"""Text to BVH with NVIDIA Kimodo.

  generate.py --request FILE                  one motion (motion.make)
  generate.py --list OUT_DIR [--seed N] NAME...   motions of kimodo.txt
"""
import argparse
import json
import os
import pathlib
import time

import torch

import encode
import prompts

MODEL = "Kimodo-SOMA-RP-v1.2"
# The model was trained for 100; a CPU run can trade some of it for time.
DIFFUSION_STEPS = int(os.environ.get("DAI_MOTION_STEPS", "100"))
# A GPU gains a lot from batches, a CPU nothing: 1 there, run several processes instead.
BATCH = int(os.environ.get("DAI_MOTION_BATCH", "16"))


def load():
    from kimodo import load_model

    os.environ.setdefault("CHECKPOINT_DIR", os.environ["DAI_MOTION_MODELS"])
    device = "cuda" if torch.cuda.is_available() else "cpu"
    return load_model(MODEL, device=device, text_encoder=encode.CachedEncoder()), device


def generate(model, device, todo):
    """One batch: (text, seconds, seed, out) with equal seconds and seed."""
    from kimodo.exports.bvh import save_motion_bvh
    from kimodo.skeleton import SOMASkeleton30, global_rots_to_local_rots
    from kimodo.tools import seed_everything

    seed_everything(todo[0][2])
    frames = [int(todo[0][1] * model.fps)] * len(todo)
    output = model([r[0] for r in todo], frames, constraint_lst=[], num_denoising_steps=DIFFUSION_STEPS,
                   multi_prompt=False, post_processing=False, return_numpy=True,
                   progress_bar=lambda steps, **_: steps)
    skeleton = model.skeleton
    if isinstance(skeleton, SOMASkeleton30):
        skeleton = skeleton.somaskel77.to(device)
    for i, request in enumerate(todo):
        positions = torch.from_numpy(output["posed_joints"][i]).to(device)
        rotations = torch.from_numpy(output["global_rot_mats"][i]).to(device)
        save_motion_bvh(str(request[3]), global_rots_to_local_rots(rotations, skeleton),
                        positions[:, skeleton.root_idx, :], skeleton=skeleton, fps=model.fps, standard_tpose=True)


def batches(todo):
    """Motions of one length and seed are denoised together: far cheaper each."""
    groups = {}
    for request in todo:
        groups.setdefault((request[1], request[2]), []).append(request)
    for group in groups.values():
        for start in range(0, len(group), BATCH):
            yield group[start:start + BATCH]


def requests_from(args):
    if args.request:
        ask = json.loads(pathlib.Path(args.request).read_text(encoding="utf-8"))
        return [(ask["text"], ask["seconds"], ask.get("seed", 1), pathlib.Path(ask["out"]))]
    out = pathlib.Path(args.list)
    out.mkdir(parents=True, exist_ok=True)
    wanted = set(args.names)
    return [(p.text, p.seconds, args.seed, out / f"{p.name}.bvh")
            for p in prompts.read() if not wanted or p.name in wanted]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--request")
    parser.add_argument("--list")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("names", nargs="*")
    args = parser.parse_args()
    torch.set_num_threads(int(os.environ.get("DAI_MOTION_THREADS", "8")))
    todo = [r for r in requests_from(args) if not r[3].exists()]
    encode.encode_missing([r[0] for r in todo])
    if not todo:
        return
    model, device = load()
    done = 0
    for batch in batches(todo):
        started = time.time()
        generate(model, device, batch)
        done += len(batch)
        print(f"generated {done}/{len(todo)} in {time.time() - started:.1f} s: {' '.join(r[3].stem for r in batch)}",
              flush=True)


if __name__ == "__main__":
    main()
