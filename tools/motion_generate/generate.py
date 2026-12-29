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
DIFFUSION_STEPS = 100


def load():
    from kimodo import load_model

    os.environ.setdefault("CHECKPOINT_DIR", os.environ["DAI_MOTION_MODELS"])
    device = "cuda" if torch.cuda.is_available() else "cpu"
    return load_model(MODEL, device=device, text_encoder=encode.CachedEncoder()), device


def generate(model, device, text, seconds, seed, out):
    from kimodo.exports.bvh import save_motion_bvh
    from kimodo.skeleton import SOMASkeleton30, global_rots_to_local_rots
    from kimodo.tools import seed_everything

    seed_everything(seed)
    output = model([text], [int(seconds * model.fps)], constraint_lst=[], num_denoising_steps=DIFFUSION_STEPS,
                   num_samples=1, multi_prompt=True, num_transition_frames=5, post_processing=False,
                   return_numpy=True, progress_bar=lambda steps, **_: steps)
    skeleton = model.skeleton
    if isinstance(skeleton, SOMASkeleton30):
        skeleton = skeleton.somaskel77.to(device)
    positions = torch.from_numpy(output["posed_joints"][0]).to(device)
    rotations = torch.from_numpy(output["global_rot_mats"][0]).to(device)
    save_motion_bvh(str(out), global_rots_to_local_rots(rotations, skeleton), positions[:, skeleton.root_idx, :],
                    skeleton=skeleton, fps=model.fps, standard_tpose=True)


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
    for index, (text, seconds, seed, out) in enumerate(todo):
        started = time.time()
        generate(model, device, text, seconds, seed, out)
        print(f"generated {index + 1}/{len(todo)} {out.stem} {time.time() - started:.1f} s", flush=True)


if __name__ == "__main__":
    main()
