# Museum night

A 20 second film, "Nachtwache": a night guard says all is quiet, and the statue turns to look at him.
It is the smallest complete film of the repository: two people, a room of boxes, speech, sounds and a score,
all made by script. Copy it as the start of a new one.

```sh
python3 examples/museum_night/build.py
python3 tools/make_voice_lines.py examples/museum_night/cast.json --film examples/museum_night/project museum_night.film
build/dai film.check  project=examples/museum_night/project film=museum_night.film every=0 size=160
build/dai film.render project=examples/museum_night/project film=museum_night.film out=museum_night.mp4
```

The second line needs `qwen-tts` (see the tool); `voice=` files that are missing stop `film.render`.

| File | Job |
|---|---|
| `build.py` | the hall, the figures, the lamps, the sounds and the music |
| `museum_night.film` | shots, cameras, speech, when each sound falls |
| `museum_night.score` | music |
| `guard.json`, `statue.json` | the two people; the statue is a person with stone over skin, hair and clothes |
| `cast.json` | the voice of the guard |

Area lamps are seen by the camera and an open side of a set shows the bright sky: keep lamps behind the
camera or high, and close every side the camera can look at.
