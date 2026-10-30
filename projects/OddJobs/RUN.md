# Run ODD JOBS

From the repository root:

```bash
./build.sh                                  # engine, editor, tests; ends in "-- ok"
tools/build_runtime.sh linux                # build/daidalos_runtime; ends in "-- ok"
build/daidalos_runtime projects/OddJobs     # play
```

Without a display:

```bash
xvfb-run -a build/daidalos_runtime projects/OddJobs --headless 120 --save-dir /tmp/oj
```

The log shows `OJ ready girders=629 bolts=1636 ...` and ends in `headless run finished after 120 frames`.

Verify:

```bash
python3 tools/oddjobs_check.py              # autoplay twice + save/load, ends in "ok: 18 checks, 0 failures"
python3 tools/oddjobs_shots.py              # PNGs in .gauntlet-shots/ (first run bakes the full autoplay, ~10 min)
./tools/run_tests.sh                        # everything, including both of the above; ends in "all green"
```

Controls and rules: `README.md` in this folder.
