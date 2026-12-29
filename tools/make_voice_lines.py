#!/usr/bin/env python3
"""Speaks the lines of a game or a film: a voice is designed from a description, then every line
is read with that one voice. A speech recogniser listens to each take and the one closest to the
text is kept.

    tools/make_voice_lines.py SPEC.json TEXTS_FOLDER OUT_FOLDER [--only KEY] [--takes N]
    tools/make_voice_lines.py CAST.json --film PROJECT FILM [--only LINE] [--takes N] [--list]

SPEC: {"voice": "...description...", "reference": "...sentence...", "keys": ["voice.0", ...]}, read
in every language of the string tables.
CAST: {"Anna": {"voice": "...", "reference": "..."}, "narrator": {...}}: the names of by=, narrator
for lines without one. An entry named like a recording without its ending ("anna_2") speaks that
one instead, for a whispered or shouted line. "lang": "de" says the reference sentence is German,
which rids a German speaker of an English accent. Records what the `say ... voice=` lines of the
film name and is not there yet (--list only tells which).
Needs: pip install qwen-tts faster-whisper soundfile (models are Apache 2.0 and MIT)."""
import argparse
import collections
import difflib
import json
import os
import re
import subprocess
import sys

DESIGN = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
CLONE = "Qwen/Qwen3-TTS-12Hz-1.7B-Base"
LANGUAGES = {"de": "German", "en": "English"}
GAME_RATE = 22050               # of the files of a game: speech needs no more
QUIET = 0.01                    # of full scale: what is cut off both ends
EDGE = 0.08                     # seconds left around the words
GOOD = 0.9                      # likeness of what was heard: no further take needed
# 12 audio tokens a second: without a limit a model that misses its end talks for minutes.
TOKENS = 240
# More threads than free cores make them spin against each other.
THREADS = 8
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# `voice`: description and reference sentence, `kept`: the recording of that sentence,
# `rate`: of the file, 0 = as the model makes it.
Line = collections.namedtuple("Line", "voice kept text lang path rate")


def spoken(table, key):
    """The words of a line without the "[who speaks]" a caption starts with."""
    with open(table, encoding="utf-8") as f:
        for line in f:
            name, _, text = line.strip().partition(" ")
            if name == key:
                return re.sub(r"\[[^\]]*\]", "", text).strip()
    sys.exit("%s: no line '%s'" % (table, key))


def game_lines(spec, texts, out, only):
    os.makedirs(out, exist_ok=True)
    kept = os.path.join(out, "reference.wav")
    return [Line(spec, kept, spoken(os.path.join(texts, code + ".daistr"), key), code,
                 os.path.join(out, "%s_%s.wav" % (key.replace(".", "_"), code)), GAME_RATE)
            for code in LANGUAGES for key in spec["keys"] if not only or key == only]


def film_lines(cast, project, film, only):
    dai = os.environ.get("DAI", os.path.join(ROOT, "build", "dai"))
    answer = json.loads(subprocess.run([dai, "film.info", "project=" + project, "film=" + film],
                                       capture_output=True, text=True).stdout or '{"ok": false}')
    if not answer["ok"]:
        sys.exit("film.info: %s" % answer.get("error"))
    lines = []
    for said in answer["data"]["speeches"]:
        path = os.path.join(project, said["voice"])
        wanted = str(said["line"]) == only if only else not os.path.exists(path)
        if not said["voice"] or not said["text"] or not wanted:
            continue
        own = os.path.splitext(os.path.basename(path))[0]
        who = own if own in cast else said["by"] or "narrator"
        if who not in cast:
            sys.exit("line %d: the cast has no '%s'" % (said["line"], who))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        kept = os.path.join(os.path.dirname(path), who.lower() + "_reference.wav")
        lines.append(Line(cast[who], kept, said["text"].replace("\\n", " "), said["lang"], path, 0))
    return lines


def plain(text):
    return re.sub(r"[^\w ]", "", text.lower(), flags=re.UNICODE).strip()


class Studio:
    """The models, loaded when they are first needed."""

    def __init__(self, device):
        import numpy
        import soundfile
        import torch
        torch.set_num_threads(THREADS)
        self.numpy, self.files, self.torch, self.device = numpy, soundfile, torch, device
        self.voices = {}

    def load(self, name):
        from qwen_tts import Qwen3TTSModel
        kind = self.torch.float32 if self.device == "cpu" else self.torch.bfloat16
        return Qwen3TTSModel.from_pretrained(name, device_map=self.device, dtype=kind)

    def write(self, path, wave, rate, wanted):
        if wanted and rate != wanted:
            count = int(len(wave) * wanted / rate)
            wave = self.numpy.interp(self.numpy.linspace(0, len(wave) - 1, count), self.numpy.arange(len(wave)), wave)
            rate = wanted
        self.files.write(path, wave, rate, subtype="PCM_16")
        return len(wave) / rate

    def trimmed(self, wave, rate):
        loud = self.numpy.flatnonzero(self.numpy.abs(wave) > QUIET)
        if not loud.size:
            return wave
        edge = int(EDGE * rate)
        return wave[max(0, loud[0] - edge):loud[-1] + edge]

    def design_voices(self, lines):
        """The reference is the voice: as long as it lies there, a redone line sounds like the others."""
        missing = {line.kept: line for line in lines if not os.path.exists(line.kept)}
        if not missing:
            return
        designer = self.load(DESIGN)
        for path, line in missing.items():
            self.torch.manual_seed(0)
            waves, rate = designer.generate_voice_design(text=line.voice["reference"],
                                                         language=LANGUAGES[line.voice.get("lang", "en")],
                                                         instruct=line.voice["voice"], max_new_tokens=TOKENS)
            self.write(path, waves[0], rate, line.rate)

    def record(self, lines, takes):
        from faster_whisper import WhisperModel
        self.clone = self.load(CLONE)
        self.ears = WhisperModel("small", device="cpu", compute_type="int8")
        for line in lines:
            score, (wave, rate), heard = self.best_take(line, takes)
            seconds = self.write(line.path, wave, rate, line.rate)
            print("%-28s %.2f %.1fs  %s" % (os.path.basename(line.path), score, seconds, heard), flush=True)

    def best_take(self, line, takes):
        best = None
        for number in range(takes):
            made = self.take(line, number)
            if best is None or made[0] > best[0]:
                best = made
            if best[0] >= GOOD:
                break
        return best

    def take(self, line, number):
        """How like the text it sounds, the samples with their rate, and what was heard."""
        if line.kept not in self.voices:
            self.voices[line.kept] = self.clone.create_voice_clone_prompt(
                ref_audio=self.files.read(line.kept, dtype="float32"), ref_text=line.voice["reference"])
        self.torch.manual_seed(number)
        waves, rate = self.clone.generate_voice_clone(text=line.text, language=LANGUAGES[line.lang],
                                                      voice_clone_prompt=self.voices[line.kept], max_new_tokens=TOKENS)
        wave = self.trimmed(waves[0], rate)
        self.write(line.path, wave, rate, line.rate)
        heard = " ".join(s.text for s in self.ears.transcribe(line.path, language=line.lang)[0]).strip()
        return difflib.SequenceMatcher(None, plain(line.text), plain(heard)).ratio(), (wave, rate), heard


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("spec")
    parser.add_argument("folders", nargs="*", metavar="TEXTS OUT")
    parser.add_argument("--film", nargs=2, metavar=("PROJECT", "FILM"))
    parser.add_argument("--only", help="one key, or one line number of the film")
    parser.add_argument("--takes", type=int, default=3)
    parser.add_argument("--device", default="cpu", help="cpu or cuda")
    parser.add_argument("--list", action="store_true", help="only tell what would be recorded")
    args = parser.parse_args()
    if bool(args.film) == bool(args.folders) or (args.folders and len(args.folders) != 2):
        parser.error("either TEXTS_FOLDER OUT_FOLDER or --film PROJECT FILM")
    with open(args.spec, encoding="utf-8") as f:
        spec = json.load(f)
    lines = film_lines(spec, *args.film, args.only) if args.film else game_lines(spec, *args.folders, args.only)
    if args.list:
        for line in lines:
            print("%s  %s  %s" % (line.path, line.lang, line.text))
    elif lines:
        studio = Studio(args.device)
        studio.design_voices(lines)
        studio.record(lines, max(1, args.takes))


if __name__ == "__main__":
    main()
