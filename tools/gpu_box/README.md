# tools/gpu_box

Runs `dai` on a machine with a graphics card and brings the results back: films, measurements, pictures.

1. Something serves a folder for GET and PUT where the machine can reach it. On the JARVIS server:
   `setsid nohup /root/jarvis/bin/tailbox FOLDER --minutes 170 > address.txt &`, the address is its first line.
2. `send.py FOLDER ADDRESS --project DIR --run "film.render project=project film=x.film out=out/x.mp4 samples=8"`
   packs the project folder and the Windows build of `dai` (`build-win/dai.exe`) and prints a command.
3. Run that command on the machine (PowerShell). It returns at once.
4. Wait for `DONE` or `FAILED` in `FOLDER/log.txt`. `FOLDER/out/` has what the runs wrote into `out/`,
   `FOLDER/results.jsonl` what they answered.

| file | runs | |
|---|---|---|
| `send.py` | here | packs, writes `job.json`, prints the command |
| `box.py` | over there | fetches, waits for the card, runs, sends back, removes its folder; Python 3 without packages |
| `machines.json` | | where Python, ffmpeg, the working folder and the lock file are on each machine |

- Several `--run` go one after the other. `--dai old=a.exe --dai new=b.exe` with `--run "old: ..."` compares two builds.
- A job waits until the lock file is free, the card has less than 6 GB in use and stays below 35 % load.
  Nobody is thrown off the card: a game or a model of somebody else simply comes first.
- Caches go into the working folder, so nothing is left on the machine.
- When the line drops, results are tried again for an hour, with the card free for others meanwhile. If
  that does not help either, the folder stays on the machine.

Test: `python3 tests/test_gpu_box.py`, with a stand-in for `dai` and a server of its own.
