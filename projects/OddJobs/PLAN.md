# ODD JOBS, job 1: build plan

The design is `GDD.md`, the "Was beim Bauen gegen die Engine ging" list in `projects/Untitled/FEEDING_HALL.md` covers the engine's known traps, and this file is the contract between the four modules. Nobody edits a file another module owns. If a module thinks this contract is wrong, it says so in its report instead of changing the other side.

Rules for every module: English only (the repo runs a no-German CI guard). No code comments. Small files, each under about 400 lines. Deterministic: no `Math.random`, no wall clock, only the seeded `ojRand` from `oj_state.js`. Money is an integer number of dollars. Every existing test stays green.

## Ownership

| module | owns these files and only these |
|---|---|
| **engine** | `include/dai_script.h` (append only), `src/dai_script.cpp`, `include/dai_store_host.inl` (new), `examples/runtime_main.cpp`, `examples/editor_demo.cpp`, `tests/test_script.cpp`, `docs/SCRIPTING.md` (new sections "Including files" and "Saving") |
| **tower** | `projects/OddJobs/assets/oj_tower_plan.js`, `examples/scripts/oddjobs_eiffel.js`, `projects/OddJobs/assets/materials/oj_*.daimat`, `tools/oddjobs_scene.py`, the generated `projects/OddJobs/assets/Scenes/eiffel.daidalos` (the one scene; boot.cfg and the editor both load it) |
| **gameplay** | `projects/OddJobs/assets/oj_game.js`, `oj_state.js`, `oj_rules.js`, `oj_player.js`, `oj_input.js`, `oj_girders.js`, `oj_shop_logic.js`, `oj_save.js`, `oj_selftest.js` (all in `projects/OddJobs/assets/`) |
| **ui** | `projects/OddJobs/assets/oj_hud.js`, `oj_shop_ui.js`, `oj_cards.js`, `oj_autoplay.js`, `oj_scenario.js`, `tools/oddjobs_check.py`, `tools/oddjobs_shots.py`, `projects/OddJobs/README.md`, and the two OddJobs blocks added to `tools/run_tests.sh` |

The architect has already created `project.daidalos`, `boot.cfg`, `settings/project.txt` and `.gitignore` (which ignores `saves/`) in `projects/OddJobs/`.

`build.sh` and `build_win.sh` are not touched. `tests/test_script.cpp` is already compiled by `build.sh` and run by `run_tests.sh`. The runtime is built by `tools/build_runtime.sh linux`.

## 1. engine → everyone: `include()` and `store`

Every behaviour runs in its own JS context, so a game made of several files needs one of two things: a way to load a file into the same context, or state shared between behaviours. The engine provides the first, plus a place to keep a save game. Both are optional bindings. A host that does not bind them leaves the globals undefined.

```c
typedef struct dai_script_include_host {
    char *(*read)(const char *path, size_t *len, void *user);
    void  (*release)(char *data, void *user);
    void  *user;
} dai_script_include_host;
DAI_API void dai_script_bind_include(dai_script *s, const dai_script_include_host *host);

typedef struct dai_script_store_host {
    int  (*read)(const char *key, char *out, size_t cap, void *user);
    int  (*write)(const char *key, const char *value, size_t len, void *user);
    int  (*remove)(const char *key, void *user);
    void *user;
} dai_script_store_host;
DAI_API void dai_script_bind_store(dai_script *s, const dai_script_store_host *host);
```

The JS side:

- `include("oj_rules.js")` evaluates `assets/oj_rules.js` in the caller's global scope and returns `true`. A path that was already included returns `true` without running it again. An absolute path, a `..` segment or a backslash throws `"include: bad path"`. A missing file or a syntax error throws an Error whose message names the file, so the runtime log shows it.
- `store.get(key)` returns the string or `null`. `store.set(key, string)` returns `true`/`false`. `store.remove(key)` returns `true`/`false`. A key matches `[A-Za-z0-9_-]{1,48}`, anything else throws. A value may be up to 256 KiB.
- `include/dai_store_host.inl` is one shared directory-backed implementation. A key becomes `<dir>/<key>.sav`. A write goes to a `.tmp` file first and is then renamed, so a crash cannot leave half a save behind. The directory is created on first write.
- In `examples/runtime_main.cpp`, both bindings go onto every behaviour. Include reads go through `dai_vfs_read("assets/" + path)`, so they also work from an exported archive. The save directory is chosen in this order: `--save-dir DIR`, then the `DAI_SAVE_DIR` environment variable, then `<project dir>/saves`, then `<exe dir>/saves`. The runtime logs it once at startup as `save dir: <path>`. `--help` lists `--save-dir`.
- In `examples/editor_demo.cpp`, include reads come from the project's `assets/` and saves go to `<project>/saves`.
- `tests/test_script.cpp` gets new cases for: include runs once, include shares globals, bad paths throw, a missing file throws, set/get/remove round trip, a bad key throws, an absent key returns null, and the atomic write leaves no `.tmp` behind. The total number of passing tests may only go up.

## 2. tower → gameplay, ui: `oj_tower_plan.js`

This file is pure JS with no engine calls. It is concatenated in front of the scene builder over the bridge (by `tools/oddjobs_scene.py`), and the game loads it with `include`. That makes it the single source of truth for both the geometry and the graph.

```js
function ojTowerPlan()          // -> PLAN, deterministic, same object every call
function ojPlanValidate(plan)   // -> [] or ["error text", ...]
function ojTopDownOrder(plan)   // -> [gid, ...]: a full removal order that respects the structure rule
```

The `PLAN` object:

```
{ version: 1, height: 80,
  platforms: [ {name:"Platform 1", y:14, half:H1, hole:h1}, {name:"Platform 2", y:28, ...}, {name:"Platform 3", y:67, ...} ],
  girders: [ { id, name:"G<id>", label:"NE leg chord, tier 3", kind, leg, tier,
               a:[x,y,z], b:[x,y,z], center:[x,y,z], size:[w,len,d], q:[x,y,z,w],
               mass, bolts:[[x,y,z], ...], restsOn:[gid...], carries:[gid...] } ],
  site: { groundHalf: 120,
          spawn: { pos:[x,0,z], yaw: deg },
          truck: { pos:[x,0,z], yaw: deg, bed:[x,y,z], dropRadius: 6 },
          van:   { pos:[x,0,z], yaw: deg, door:[x,0,z], radius: 5 },
          lift:  { pos:[x,0,z] } },
  totals: { girders, bolts, mass } }
```

- Units are metres. Y is up. The tower stands centred on the origin, the four legs sit on the diagonals, and the spawn point is in front at +Z looking toward −Z (yaw 0 faces −Z).
- Scale is 1:4: the top of the spire at 80 m, platforms at 14, 28 and 67 m, legs about ±15 m at the base. The half width follows the real concave curve, roughly `w(y)` exponential, with the four leg columns merging into one shaft at platform 2. The silhouette has to read as the Eiffel Tower from 60 m away.
- `kind` is one of `"chord"` (load-bearing column member), `"ring"` (horizontal member at a tier), `"brace"` (diagonal), `"arch"` (between two legs under platform 1), `"beam"` (platform frame), `"plate"` (walkable deck plate), `"spire"`.
- `leg` is 0..3, or −1 for the shared shaft and the platforms. `tier` is an integer that grows with height.
- `size = [w, len, d]` is the box size along the girder's local X, Y and Z. Local +Y is the girder axis from `a` to `b`. `q` rotates local +Y onto `normalize(b-a)`, with a roll that keeps local X horizontal. `center` is the midpoint of `a` and `b`.
- `bolts` holds 2 to 4 world positions on the girder's surface near its ends. Bolt node `k` of girder `gid` sits at `bolts[k]`.
- `restsOn` lists the girders this one stands on, and `carries` is the exact inverse. Only chord, ring, beam and spire girders carry anything. Brace, arch and plate girders carry nothing, which is what makes the early game possible: they can be removed at any height you can reach. The graph has no cycles, and every member of `carries` lies higher than or level with its carrier.
- The structure rule, which gameplay implements on top of this graph: the last bolt of girder `g` may only come out once every girder in `g.carries` is down.
- Budget: 450 to 650 girders, total bolts ≤ 2200, and girders plus bolts plus the environment ≤ 3400 render nodes, because the runtime draws at most 4096 instances.
- `ojPlanValidate` checks that ids equal indices, names are unique, `restsOn` and `carries` are symmetric, the graph has no cycles, every girder has 2 to 4 bolts, and the node budget holds. `ojTopDownOrder` returns every gid exactly once.

## 3. tower → gameplay, ui: node names in the scene

`examples/scripts/oddjobs_eiffel.js` builds the scene through the bridge using the FEEDING HALL helper style, and `tools/oddjobs_scene.py` runs it with `build/modeling_shot --serve` and saves the scene to that path. The game finds nodes by these exact names:

| name | what it is |
|---|---|
| `Tower` | group (`renderer.enabled 0`), parent of every girder |
| `G<id>` | girder box, `blockout.size = size`, at `center`, rotation `q`, material `oj_iron` (deck plates `oj_deck`) |
| `Bolts` | group, parent of every bolt |
| `B<id>_<k>` | bolt (small cylinder about 0.22 m, material `oj_bolt`) at `bolts[k]` |
| `Ground` | ground box, top surface at y = 0, about 240 × 240 m, plus paths and grass patches |
| `ScrapTruck` | group at `site.truck.pos`. `ScrapTruck.Bed` is the open bed whose top surface is at `site.truck.bed` |
| `JobVan` | group at `site.van.pos`. Its side carries a sign written in 5×7 bar glyphs reading `ODD JOBS` |
| `Prop.Ladder`, `Prop.Lift`, `Prop.Drone`, `Prop.AimMarker` | parked at y = −60 and positioned by gameplay. `Prop.Lift` is a group: deck plus scissor arms. `Prop.AimMarker` is an empty anchor; the visible bolt highlight is a thin outline ring drawn by `oj_hud.js` |
| `Prop.Hand.<toolId>` | one small first-person tool model per tool id (see §4), parked at y = −60 |
| `Sun` | `light.mode 3` |
| `Main Camera` | `camera.enabled 1`, tag `MainCamera`, fov 70 |
| `GameLogic` | `renderer.enabled 0`, `script oj_game.js{autoplay=false,seed=1}` |

Removed or sold things are parked at y = −60 under the ground, never destroyed, so the node count stays constant and save/load is just positions.

## 4. gameplay: the state `G` and its API (read by ui)

`oj_game.js` declares the fields and runs `include()` in this order: `oj_tower_plan.js`, `oj_state.js`, `oj_rules.js`, `oj_player.js`, `oj_input.js`, `oj_girders.js`, `oj_shop_logic.js`, `oj_save.js`, `oj_selftest.js`, `oj_hud.js`, `oj_shop_ui.js`, `oj_cards.js`, `oj_autoplay.js`, `oj_scenario.js`.

Fields:

```
let autoplay = false; let seed = 1; let fresh = false; let autoSteps = 1;
let stopAt = 0; let selfTest = false; let shot = ""; let mouseSens = 0.15;
```

`autoSteps` is how many simulation steps of `state.dt` run per frame. `stopAt`, when greater than 0, makes the game save at that many simulated seconds, print `OJ saved`, and stop simulating from then on. `fresh` ignores any existing save. `shot` is a scenario name from §5.

Tables (in `oj_state.js`, values straight from the GDD):

```
OJ_TOOLS = [ {id:"eyeglass", name:"Eyeglass screwdriver", price:0, speed:1},
             {id:"screwdriver", name:"Screwdriver", price:50, speed:3},
             {id:"ratchet", name:"Ratchet", price:400, speed:8},
             {id:"drill", name:"Cordless drill", price:2500, speed:20},
             {id:"impact", name:"Impact wrench", price:15000, speed:60},
             {id:"drone", name:"Bolt drone", price:80000, speed:0, auto:true} ]
OJ_MOBILITY = [ {id:"ladder", name:"Ladder", price:0}, {id:"harness", name:"Climbing harness", price:300},
                {id:"lift", name:"Scissor lift", price:5000}, {id:"jetpack", name:"Jetpack", price:40000} ]
```

Mobility genuinely gates height. `ojMobilityCap(G)` is the highest the player's feet may go: `base + climb`, where `base` is 14 (the lift's deck at platform 1) if the lift is owned and 0 otherwise, and `climb` is 14 with the harness and 5 with only the ladder. The jetpack raises the cap to 90 but burns fuel (20 s of thrust, refilled on the ground). That gives ladder 5, harness 14, lift + ladder 19, lift + harness 28, and jetpack everywhere. A bolt is reachable when it is within 3.0 m of the eye and its y ≤ cap + 1.75 + 1.2. So the ladder cannot reach platform 2 and the jetpack can.

```
G = { plan, t, frame, seed, money, earned,
      tool, owned:{eyeglass:true, ladder:true, ...},
      fuel, fuelMax,
      boltsRemoved, girdersDown, girdersSold, totalGirders,
      girders:[{state:"standing"|"falling"|"ground"|"carried"|"sold", boltsLeft, node, pos, rot}],
      bolts:[{gid, k, p, out, node}],
      player:{pos:[x,y,z], yaw, pitch, mode:"walk"|"climb"|"lift"|"fly", carrying},
      aim:{bolt, progress, refused}, hint:{text, until},
      ui:{card, shop, shopSel, ending}, done, endT, stopped }
```

`player.pos` is the feet position. `carrying` is a gid or −1. `aim.bolt` is a bolt index or −1, and `aim.progress` runs 0..1. `ui.card` is true while the job card shows. `shopSel` is the selected row.

Functions:

- `ojNewGame(seed)` returns a fresh `G`.
- `ojStep(G, dt, intent)` advances the simulation. `intent = {fwd, strafe, dyaw, dpitch, use, interact, up, down, shop, confirm, buy}`. `fwd` and `strafe` are −1..1. `use` and `up` are held. `interact`, `shop` and `confirm` are edge-triggered. `buy` is an item id or `""`.
- `ojHumanIntent(G)` reads the keyboard and mouse: WASD to move, the mouse to look, left mouse held to unscrew, E to interact (pick up or drop a girder, open the shop at the van), Space to climb, rise or thrust, Ctrl or C to go down, Enter to dismiss the card, Tab to close the shop, 1–9 to buy the shop row.
- `ojApplyScene(G)` writes the camera, girders, bolts, props and hand tool into the scene.
- `ojAimBolt(G)` finds the bolt to work on: the nearest bolt in a 12° cone that is not out, within reach and on a standing girder.
- `ojLastBoltBlocker(G, gid)` returns −1, or the gid of a standing girder in `carries`.
- `ojBoltBlockHint(G, bi)` returns `""` or a hint such as `"Can't: NE leg chord, tier 4 still rests on this girder"`. The hint always contains the blocker's `label`.
- `ojBoltReachable(G, bi)` returns `""` or a reason (`"Too high - need Climbing harness"`).
- `ojMobilityCap(G)`, `ojToolSpeed(G)`, `ojPct(G)` (a 0..100 float: girders down / total).
- `ojBuy(G, id)` returns `{ok, msg}`. `ojBuyBlock(G, id)` returns `""` or a reason (`"Need $350 more"`, `"Owned"`). Buying needs `ojNearVan(G)`.
- `ojNearVan(G)` and `ojNearTruck(G)`.
- `ojForceRemoveGirder(G, gid)` removes every bolt and drops the girder through the normal rule path. It returns `false` if the girder is blocked. Scenarios and tests use it.
- `ojSave(G)` writes key `oddjobs_job1`. `ojLoad(G)` returns a bool. `ojDigest(G)` returns a hex string over money, owned items, tool, fuel, boltsRemoved, girdersDown, girdersSold, and every girder state and bolt state.

The economy is tuned by gameplay against these constraints: the screwdriver after a few minutes, 2 or more purchases and 20 or more girders down within 900 s of simulated autoplay at `autoSteps=4`, and the whole tower finishable. Unscrewing one bolt takes `2.5 / speed` seconds. A bolt pays a few dollars. A sold girder pays `round(mass * rate)`.

Falling is scripted and deterministic. A girder with 0 bolts falls under gravity with a tumble, lands flat on the ground, and is pushed radially out to a radius of at least 17 m. With E the player carries it, walking slower. E at the truck sells it, and it is placed on the truck bed; the last 4 sold girders stay visible on the bed. The bolt drone unscrews, on its own, the nearest eligible bolt within 15 m of the player at 30× speed.

Saving happens after every buy and sell and every 15 simulated seconds. Loading happens in `init()` unless `fresh` is set.

Log lines go to stdout via `print`, one event per line, in this format:

```
OJ ready girders=<n> bolts=<n> mass=<kg> seed=<s> loaded=<0|1>
OJ test <name> pass=<0|1> [k=v ...]
OJ refuse t=<s> gid=<id> blocker=<id> hint="<text>"
OJ fall t=<s> gid=<id> down=<n>
OJ sell t=<s> gid=<id> mass=<kg> pay=<$> money=<$>
OJ buy t=<s> item=<id> price=<$> money=<$>
OJ climb t=<s> y=<record feet height, printed per +1 m> cap=<m>
OJ stats t=<s> money=<$> earned=<$> tool=<id> mobility=<id+id> bolts=<n> down=<n> sold=<n> pct=<x.x>
OJ saved t=<s> digest=<hex>
OJ loaded digest=<hex> money=<$> bolts=<n> down=<n>
OJ done t=<s> bolts=<n> money=<$>
```

`t` is printed with 1 decimal and `pct` with 1 decimal. `OJ stats` prints every 30 simulated seconds.

`oj_selftest.js` (when `selfTest`) runs on a scratch `G` at init and prints at least these tests:

- `plan` checks that validate returns 0 errors.
- `refuse` checks that a load-bearing chord loses all its bolts but the last, the last is refused, and the hint names the blocker (`gid=`, `blocker=`, `hint="..."`).
- `release` checks that the same girder's last bolt comes out once its blockers are down.
- `mobility` prints `set=ladder p1=0 p2=0`, `set=harness p1=1 p2=0`, `set=lift+harness p2=1`, `set=jetpack p2=1 p3=1`, one line each.
- `save` checks that digest → save → load → digest matches.
- `order` checks that `ojTopDownOrder` dismantles the whole tower through `ojForceRemoveGirder` with 0 refusals.

## 5. ui: drawing, autoplay, scenarios

Each frame, `oj_game.js` calls the following:

```
for steps:  intent = autoplay ? ojAutoIntent(G, dt) : ojHumanIntent(G);  ojStep(G, dt, intent)
ojApplyScene(G)
if (shot) ojScenarioFrame(G, shot)
ojDrawUi(G)
```

If `shot` is set, `ojScenarioInit(G, shot)` is called once after init.

The ui module provides these functions:

- `ojDrawUi(G)` draws the HUD, aim ring, hint, shop, job card and ending, in that order on top of each other.
- `ojHudDraw(G)` shows all six values: Money, Tool, "x.x % of the tower gone", Bolts removed, Girders down, and Time (mm:ss). It also shows a fuel bar when the jetpack is owned, a crosshair, and context prompts ("E: open shop", "E: pick up girder", "E: sell girder").
- `ojRingDraw(G)` draws the progress ring around the crosshair out of rectangle segments, while `aim.progress > 0`.
- `ojShopDraw(G)` shows every tool and mobility item with its price, speed or effect, and its state (owned, affordable, or still needed). Keys 1–9 buy through `intent.buy`. It also shows the money.
- `ojJobCardDraw(G)` shows the title "JOB #1: DISMANTLE THE EIFFEL TOWER", the 18,038 iron parts and 2.5 million rivets flavour, the starting kit, and "Enter: take the job".
- `ojEndingDraw(G)` shows the time, bolts, money earned, and girders.

Layout is computed from `ui.viewport()`, and has to work at 1280×720 and at 1920×1080. There is no text measure call, so assume a glyph width of 0.6 × size. Text is never clipped, panels never overlap, and dark panels sit at least at alpha 0xC0.

`ojAutoIntent(G, dt)` is the brain. It takes the job card, works the nearest workable bolt, carries fallen girders to the truck, walks to the van and buys the next affordable upgrade (ordered by priority), and climbs or flies once mobility allows. It prints `OJ auto <what>` on each goal change.

`ojScenarioInit(G, name)` and `ojScenarioFrame(G, name)` set up the screenshot states, using only the gameplay API: `ojForceRemoveGirder` along `ojTopDownOrder`, real `ojBuy`, and `ojStep`. The names are `card`, `base`, `aim`, `shop`, `truck`, `half` and `ending`.

`tools/oddjobs_shots.py` copies the project to /tmp, patches the `GameLogic` script field and `boot.cfg` size, and runs `build/daidalos_runtime <copy> --headless <n> --shot <png> --save-dir <tmp>`. It writes `.gauntlet-shots/oj-01-card.png`, `oj-02-base.png`, `oj-03-aim.png`, `oj-04-shop.png`, `oj-05-truck.png`, `oj-06-half.png` and `oj-07-ending.png` at 1280×720, plus `wide-oj-*.png` at 1920×1080. It finishes by running `tools/shot_guard.py` on them.

`tools/oddjobs_check.py`, using the same patching:

- Run A: `autoplay=true seed=7 fresh=true autoSteps=4 stopAt=900 selfTest=true`, with its own save dir.
- Run A′: the same again, with another empty save dir.
- Run B: `autoplay=false`, using the save dir from run A.

It asserts: all `OJ test` lines pass; money rises over the stats lines; 2 or more `OJ buy`; `down` ≥ 20; `pct` > 0; a refuse whose hint contains the blocker's label; the mobility lines as in §4; the digest from run A's `OJ saved` equals run B's `OJ loaded`; and runs A and A′ produce identical OJ lines. It prints the real numbers and ends with `ok: N checks, 0 failures`, the shape `run_tests.sh` counts.

In `run_tests.sh`, both scripts are added beside the INNEN blocks, guarded on `build/daidalos_runtime`.

## Integration order

engine and tower can land in parallel. gameplay and ui code against this contract, and run once engine and tower are in: `tools/build_runtime.sh linux`, then `python3 tools/oddjobs_scene.py`, then `build/daidalos_runtime projects/OddJobs --headless 600`.
