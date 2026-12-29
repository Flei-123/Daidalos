"""The list of generated motions of the shipped library (kimodo.txt)."""
import dataclasses
import pathlib

LIST = pathlib.Path(__file__).with_name("kimodo.txt")


@dataclasses.dataclass
class Prompt:
    name: str
    seconds: float
    loop: bool
    words: str
    words_de: str
    text: str


def read(path=LIST):
    out = []
    for line in pathlib.Path(path).read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        name, seconds, loop, words, words_de, text = line.split("|")
        out.append(Prompt(name, float(seconds), loop == "1", words, words_de, text))
    return out
