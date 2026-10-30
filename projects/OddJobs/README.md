# ODD JOBS - Job 1: Dismantle the Eiffel Tower

A first person game for the Daidalos runtime. The design is in `GDD.md`, the module contract in `PLAN.md`.

## Play

```bash
./build.sh
tools/build_runtime.sh linux
build/daidalos_runtime projects/OddJobs
```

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

Rules: a bolt pays $3. A girder with no bolts left falls; carry it to the truck for scrap money by mass. A girder keeps its last bolt while anything still standing rests on it, and the hint names the girder in the way. How high you can reach depends on your gear: ladder 5 m, harness 14 m, lift + harness 28 m (platform 2), jetpack everywhere (with fuel). Money, gear and every removed girder are saved to `projects/OddJobs/saves/` (or `--save-dir DIR`).

## Check that it works

```bash
python3 tools/oddjobs_check.py
```

Runs the game headless twice with `autoplay=true seed=7 fresh=true autoSteps=4 stopAt=900 selfTest=true` and once more with `autoplay=false` on the first run's save. It checks the self tests (structure rule refuse/release, mobility gates, save round trip, full top-down order), that money rises, that at least two upgrades are bought, at least 20 girders come down, the tower % rises, both runs print identical lines, and the save loads back with the same digest. It ends in `ok: N checks, 0 failures`.

```bash
python3 tools/oddjobs_shots.py
```

Writes `.gauntlet-shots/oj-00-tower.png` (the intact tower from about 120 m, no HUD), `oj-01-card.png` ... `oj-07-ending.png` at 1280x720 and `wide-oj-*.png` at 1920x1080 through the runtime's `--shot`, then runs `tools/shot_guard.py` on them.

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
