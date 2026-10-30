# ODD JOBS - Job 1: Dismantle the Eiffel Tower

A first person game for the Daidalos runtime. The design is in `GDD.md`, the module contract in `PLAN.md`.

## Play

One command from the repository root builds everything and starts the game:

```bash
./build.sh && build/daidalos_runtime projects/OddJobs
```

`./build.sh` builds the engine, the editor, the tests and, as its last step, the standalone runtime `build/daidalos_runtime` (through `tools/build_runtime.sh linux`). After that, `build/daidalos_runtime projects/OddJobs` alone starts the game again. Without a display, `xvfb-run -a build/daidalos_runtime projects/OddJobs` works too.

| key | action |
|---|---|
| Enter | take the job (closes the job card) |
| W A S D, mouse | walk, look |
| hold left mouse | unscrew the bolt under the crosshair (progress ring) |
| E | pick up a fallen girder, drop it, sell it at the scrap truck, open the shop at the job van |
| 1-8 | buy a shop row (shop open) |
| Tab | open or close the shop near the van |
| Space | climb (ladder or harness), ride the scissor lift up, jetpack thrust |
| C or Ctrl | go down |

Rules: a bolt pays $3. A girder with no bolts left falls; carry it to the truck for scrap money by mass. A girder keeps its last bolt while anything still standing rests on it, and the hint names the girder in the way. How high you can reach depends on your gear: ladder 5 m, harness 14 m, lift + harness 28 m (platform 2), jetpack everywhere (with fuel). The job is done when the last girder is down; the bolt drone leaves the tower's very last bolt to you, so you can clear the lawn first. Money, gear and every removed girder are saved to `projects/OddJobs/saves/` (or `--save-dir DIR`).

## Check that it works

```bash
python3 tools/oddjobs_check.py
```

Runs the game headless twice with `autoplay=true seed=7 fresh=true autoSteps=4 stopAt=900 selfTest=true` and once more with `autoplay=false` on the first run's save. It checks the self tests (structure rule refuse/release, mobility gates, save round trip, full top-down order), that money rises, that at least two upgrades are bought, at least 20 girders come down, the tower % rises, both runs print identical lines, and the save loads back with the same digest. The digest covers money, earned, the time (to 0.1 s), the player's position and view, gear, tool, fuel, the counters, every girder and bolt state and the pose of every girder on the lawn; the loaded time, earned and cash are also compared with the save line and the save file. It ends in `ok: N checks, 0 failures`. A real run on this commit prints:

```
-- run A and A': autoplay seed=7, 900 s simulated, 4 steps per frame
  [pass] run A started the game (rc=0, 203 OJ lines)
  [pass] self tests reported: 10
  [pass] all self tests pass (0 failing)
  [pass] load-bearing girder 0 refused its last bolt, blocker 4, hint: Can't: NE leg ring, east face, tier 0 still rests on this girder
  [pass] same girder released after 255 girders above it came down
  [pass] mobility ladder       cap=5 p1=0 p2=0
  [pass] mobility harness      cap=14 p1=1 p2=0
  [pass] mobility lift+harness cap=28 p2=1
  [pass] mobility jetpack      cap=90 p2=1 p3=1
  [pass] stats lines: 30
  [pass] money earned rises: 15 -> 8064 (cash 15 -> 4814, peak 4814)
  [pass] upgrades bought: 4 (screwdriver $50 at 38.5s, harness $300 at 92.6s, ratchet $400 at 149.3s, drill $2500 at 427.9s)
  [pass] girders down: 28, sold at the truck: 28
  [pass] tower gone: 4.5 %
  [pass] climbed to 10 m, never above the mobility cap (0 violations)
  [pass] run A saved at t=900.0 digest=ff87348b91e28cee
  [pass] run A' identical to run A: 203 vs 203 OJ lines
-- run B: autoplay off, loading run A's save
  [pass] save -> load round trip: saved ff87348b91e28cee, loaded ff87348b91e28cee (money=4814 bolts=79 down=28)
  [pass] loaded state equals the save line: t 900.0 -> 900.0, earned 8064 -> 8064, money 4814 -> 4814
  [pass] save file holds t=900.0 earned=8064 money=4814 player=-1.99,0.00,-10.32, 0 girder poses
ok: 20 checks, 0 failures
```

```bash
python3 tools/oddjobs_shots.py
```

Writes `.gauntlet-shots/oj-00-tower.png` (the intact tower from about 120 m, no HUD), `oj-01-card.png` ... `oj-07-ending.png` at 1280x720 and `wide-oj-*.png` at 1920x1080 through the runtime's `--shot`, then runs `tools/shot_guard.py` on them.

The truck, half and ending shots are not staged. `tools/oddjobs_bake.py` first lets the autoplay (seed 7) play the job for real, in chunks that save and load like a player would (900 s each, 3600 s for the last stretch): to 900 s, on until 50 % of the tower is gone, then on until the last girder is down. The shots load those saves, so Time, money, tools and the tower match a real run:

```
  early: t=900.0 money=4814 earned=8064 tool=drill mobility=ladder+harness bolts=79 down=28 sold=28 pct=4.5
  half: t=15300.0 money=44419 earned=107669 tool=impact mobility=ladder+harness+lift+jetpack bolts=967 down=329 sold=329 pct=52.3
  end: OJ done t=22625.7 bolts=1636 money=71180, last stats: earned=214427 down=628 sold=628
```

From the half save, the truck shot lets the autoplay sell four more girders, then flies up beside the truck to look onto the bed. The whole job takes the autoplay about 6 h 17 min of game time (the ending screen: 629 of 629 girders down, 628 sold, $214,430 earned, $71,180 in hand) and about ten minutes of wall time. The saves are cached in `build/oddjobs_bakes/<key>`, keyed by the game's scripts, the scene and the runtime binary, so a second run only takes the pictures (`--no-cache` bakes again).

Both run inside `tools/run_tests.sh`.

## Behaviour fields

`GameLogic` carries `oj_game.js{...}`: `autoplay`, `seed`, `fresh` (ignore the save), `autoSteps` (simulation steps per frame), `stopAt` (save and stop at this many simulated seconds), `selfTest`, `shot` (`tower`, `card`, `base`, `aim`, `shop`, `truck`, `half`, `ending`), `mouseSens`.

## Files

| file | what |
|---|---|
| `assets/oj_tower_plan.js` | the tower: girders, bolts, structure graph, site layout |
| `examples/scripts/oddjobs_eiffel.js`, `tools/oddjobs_scene.py` | build `assets/Scenes/eiffel.daidalos` (the only scene, used by the runtime and the editor) from the plan over the bridge |
| `assets/oj_game.js` | the behaviour: fields, includes, init and frame |
| `assets/oj_state.js`, `oj_rules.js`, `oj_player.js`, `oj_input.js`, `oj_girders.js`, `oj_shop_logic.js`, `oj_save.js` | gameplay |
| `assets/oj_hud.js`, `oj_shop_ui.js`, `oj_cards.js` | HUD, progress ring, shop, job card, ending |
| `assets/oj_autoplay.js`, `oj_scenario.js`, `oj_selftest.js` | the self playing brain, screenshot scenarios, self tests |
| `tools/oddjobs_check.py`, `tools/oddjobs_shots.py`, `tools/oddjobs_bake.py`, `tools/oddjobs_run.py` | the check, the screenshots, the real autoplay runs the late-game shots load, the shared project copy and runtime launcher |
