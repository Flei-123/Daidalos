"""Text vectors for Kimodo, cached on disk.

The text encoder is an 8B language model (about 16 GB of RAM); the motion model
needs under 3 GB. Encoding once and keeping the vectors lets generation run
without the language model.
"""
import hashlib
import os
import pathlib

import torch
import torch.nn.functional as F

BASE = "McGill-NLP/LLM2Vec-Meta-Llama-3-8B-Instruct-mntp"
ADAPTER = BASE + "-supervised"
DIMENSIONS = 4096
BATCH = 16


def cache_dir():
    path = pathlib.Path(os.environ["DAI_MOTION_MODELS"]) / "text_vectors"
    path.mkdir(parents=True, exist_ok=True)
    return path


def vector_path(text):
    return cache_dir() / (hashlib.sha1(text.encode("utf-8")).hexdigest() + ".pt")


def _linear_in_float32(layer, x):
    bias = None if layer.bias is None else layer.bias.float()
    return F.linear(x.float(), layer.weight.float(), bias)


def encode_missing(texts):
    missing = [t for t in texts if not vector_path(t).exists()]
    if not missing:
        return
    from kimodo.model.llm2vec.llm2vec_wrapper import LLM2VecEncoder

    os.environ["TEXT_ENCODERS_DIR"] = os.environ["DAI_MOTION_MODELS"]
    encoder = LLM2VecEncoder(BASE, ADAPTER, "bfloat16", DIMENSIONS, device="cpu")
    # A CPU without bfloat16 instructions is tens of times slower in it; the
    # weights stay small and every batch shares the cost of widening them.
    torch.nn.Linear.forward = _linear_in_float32
    for start in range(0, len(missing), BATCH):
        batch = missing[start:start + BATCH]
        with torch.no_grad():
            vectors = encoder.model.encode(batch, batch_size=BATCH, show_progress_bar=False, device="cpu")
        for text, vector in zip(batch, vectors):
            torch.save(vector.float().clone(), vector_path(text))
        print(f"encoded {start + len(batch)}/{len(missing)}", flush=True)


class CachedEncoder:
    """Stands in for Kimodo's text encoder and only reads the cache."""

    def __call__(self, texts):
        vectors = [torch.load(vector_path(t), weights_only=True) for t in texts]
        return torch.stack(vectors).reshape(len(texts), 1, DIMENSIONS), [1] * len(texts)

    def to(self, *_):
        return self

    def eval(self):
        return self
