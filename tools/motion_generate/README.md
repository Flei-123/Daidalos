# tools/motion_generate

The motions of the library that do not come ready made. The engine needs none of this.

- `generate.py`: text to BVH with NVIDIA Kimodo (`motion.make` calls it). Needs a Python
  with torch and Kimodo; `DAI_MOTION_MODELS` holds the models and the cached text vectors.
  `DAI_MOTION_STEPS` (100) and `DAI_MOTION_BATCH` (16; 1 on a CPU) trade time.
- `build_library.py`: rebuilds `assets/motion` from the CC0 packs and the BVH files.
- `kimodo.txt` (prompts), `quaternius.txt` (names for the packs), `composed.txt`
  (upper body of one on the legs of another), `rejected.txt` (looked at and dropped).
- Look at every new motion (`motion.render`): the automatic check finds jitter and
  gliding feet, not a dance that stands still.
- `motion.make` expects `DAI_MOTION_PYTHON` and `DAI_MOTION_GENERATOR` (this `generate.py`).

Text encoder: LLM2Vec on Meta-Llama-3-8B-Instruct weights from the open mirror
`NousResearch/Meta-Llama-3-8B-Instruct` (Llama 3 Community License, which permits
passing them on). Built with Meta Llama 3. Only the generated motions are shipped.
