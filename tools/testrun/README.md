# tools/testrun

The body of `tools/run_tests.sh`: the suites in lanes that run side by side.

- `config.sh`: number of lanes (6, at most 8; `DAI_TEST_LANES`), render threads per lane,
  lane order, the suites that need a GPU.
- `lanes/*.sh`: one lane each, run one after the other inside. `run_lane.sh` starts one.
- `lib.sh`: how a suite is run and counted, and what a lane writes to its result file.
  `lanes.sh`: runs the lanes with `J`/`Jwait` of `../parallel.sh` and adds the results up.
- `checks.sh` (pictures), `receipts.sh` (stale binaries and logs), `summary.sh` (`RUN.md`):
  run once all lanes are done.
- `timed_agent.py`: seconds per step of `tests/test_agent.py`.

A new suite goes into the lane whose ports, files and screen it shares; a lane of its own
needs none of those in common with another lane, and its name in `LANES`.

Gate: `tests/test_testrun.py` (counts add up, a red or dead lane turns the run red).
