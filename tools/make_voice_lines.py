#!/usr/bin/env python3
"""Speaks the lines of a game: a voice is designed from a description, then every line in every
language of the string tables is read with that one voice. A speech recogniser listens to each
take and the one closest to the text is kept.

    tools/make_voice_lines.py SPEC.json TEXTS_FOLDER OUT_FOLDER [--only KEY] [--takes N]

SPEC: {"voice": "...description...", "reference": "...sentence...", "keys": ["voice.0", ...]}
Needs: pip install qwen-tts faster-whisper soundfile (models are Apache 2.0 and MIT)."""
import argparse
import difflib
import json
import os
import re
import sys

import numpy
import soundfile
import torch
from faster_whisper import WhisperModel
from qwen_tts import Qwen3TTSModel

DESIGN = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
CLONE = "Qwen/Qwen3-TTS-12Hz-1.7B-Base"
LANGUAGES = {"de": "German", "en": "English"}
RATE = 22050                    # of the files: speech needs no more
QUIET = 0.01                    # of full scale: what is cut off both ends
EDGE = 0.08                     # seconds left around the words
GOOD = 0.9                      # likeness of what was heard: no further take needed
# 12 audio tokens a second: without a limit a model that misses its end talks for minutes.
TOKENS = 240
# More threads than free cores make them spin against each other.
THREADS = 8


def spoken(table, key):
    """The words of a line without the "[who speaks]" a caption starts with."""
    with open(table, encoding="utf-8") as f:
        for line in f:
            name, _, text = line.strip().partition(" ")
            if name == key:
                return re.sub(r"\[[^\]]*\]", "", text).strip()
    sys.exit("%s: no line '%s'" % (table, key))


def plain(text):
    return re.sub(r"[^\w ]", "", text.lower(), flags=re.UNICODE).strip()


def trimmed(wave, rate):
    loud = numpy.flatnonzero(numpy.abs(wave) > QUIET)
    if not loud.size:
        return wave
    edge = int(EDGE * rate)
    return wave[max(0, loud[0] - edge):loud[-1] + edge]


def resampled(wave, rate):
    if rate == RATE:
        return wave
    count = int(len(wave) * RATE / rate)
    return numpy.interp(numpy.linspace(0, len(wave) - 1, count), numpy.arange(len(wave)), wave)


def load(name):
    return Qwen3TTSModel.from_pretrained(name, device_map="cpu", dtype=torch.float32)


def speak(spec, texts, out, only, takes):
    torch.set_num_threads(THREADS)
    os.makedirs(out, exist_ok=True)
    kept = os.path.join(out, "reference.wav")
    # The reference is the voice: as long as it lies there, a redone line sounds like the others.
    if not os.path.exists(kept):
        waves, rate = load(DESIGN).generate_voice_design(text=spec["reference"], language="English",
                                                          instruct=spec["voice"],
                                                          max_new_tokens=TOKENS)
        soundfile.write(kept, resampled(waves[0], rate), RATE, subtype="PCM_16")
    clone = load(CLONE)
    voice = clone.create_voice_clone_prompt(ref_audio=soundfile.read(kept, dtype="float32"),
                                            ref_text=spec["reference"])
    ears = WhisperModel("small", device="cpu", compute_type="int8")
    for code, language in LANGUAGES.items():
        for key in spec["keys"]:
            if only and key != only:
                continue
            text = spoken(os.path.join(texts, code + ".daistr"), key)
            best = (-1.0, None, "")
            for take in range(takes):
                torch.manual_seed(take)
                waves, rate = clone.generate_voice_clone(text=text, language=language, voice_clone_prompt=voice,
                                                       max_new_tokens=TOKENS)
                wave = resampled(trimmed(waves[0], rate), rate)
                path = os.path.join(out, "take.wav")
                soundfile.write(path, wave, RATE, subtype="PCM_16")
                heard = " ".join(s.text for s in ears.transcribe(path, language=code)[0]).strip()
                score = difflib.SequenceMatcher(None, plain(text), plain(heard)).ratio()
                if score > best[0]:
                    best = (score, wave, heard)
                if score >= GOOD:
                    break
            name = "%s_%s.wav" % (key.replace(".", "_"), code)
            soundfile.write(os.path.join(out, name), best[1], RATE, subtype="PCM_16")
            print("%-22s %.2f %.1fs  %s" % (name, best[0], len(best[1]) / RATE, best[2]), flush=True)
    os.remove(os.path.join(out, "take.wav"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("spec")
    parser.add_argument("texts")
    parser.add_argument("out")
    parser.add_argument("--only", help="one key")
    parser.add_argument("--takes", type=int, default=3)
    args = parser.parse_args()
    with open(args.spec, encoding="utf-8") as f:
        speak(json.load(f), args.texts, args.out, args.only, args.takes)
