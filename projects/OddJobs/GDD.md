# ODD JOBS — game design (working title)

An agency for absurd contracts. You take a job from the board, you get a
ridiculous starter tool, you earn money, you buy better tools, you finish a job
nobody sane would take. Same hook as Moon Sweepers / Needle in a Haystack:
a huge, simple goal, a laughable start, a clip you want to share.

Jobs (one at a time, first one first):
1. **Dismantle the Eiffel Tower** — bolt by bolt, starting with an eyeglass screwdriver. (THIS milestone)
2. Set up 10 million dominoes (one push at the end).
3. Inflate a zeppelin with a bicycle pump (it can burst).
4. Untangle a 40 km headphone cable.
5. Fill the Grand Canyon with a teaspoon.

Solo first, co-op later (the engine is deterministic with rollback, so co-op is planned, not retrofitted). Target: Steam.

## Job 1: Dismantle the Eiffel Tower

### The loop
1. Aim at a bolt, hold left mouse: a progress ring fills, the bolt turns out and drops. +money per bolt.
2. A girder whose bolts are all out comes loose and falls (physics). Girders land on the ground.
3. Carry/drag girders (or, later, auto collect) to the scrap truck at the base: +money per girder (by mass).
4. Spend money in the job van (shop): faster tools, better ways to get up.
5. Done when the last girder is down: ending screen with time, bolts, money.

### Structure rule
The tower is built from girder segments in tiers. A girder can only lose its
last bolt if nothing still standing rests on it (top-down dismantling).
Trying it anyway: the bolt refuses and a short hint says what is still above.
(Chain collapse is a later idea, not in this milestone.)

### Tools (unscrew speed multiplier)
| Tool | Price | Speed |
|---|---|---|
| Eyeglass screwdriver | start | 1x |
| Screwdriver | 50 | 3x |
| Ratchet | 400 | 8x |
| Cordless drill | 2,500 | 20x |
| Impact wrench | 15,000 | 60x |
| Bolt drone (unscrews nearby bolts by itself) | 80,000 | auto |

### Getting up
| Item | Price | Effect |
|---|---|---|
| Ladder | start | climb the lower legs |
| Climbing harness | 300 | climb any girder |
| Scissor lift | 5,000 | ride up to platform 1 |
| Jetpack | 40,000 | fly anywhere, fuel bar |

### HUD
Money, current tool, progress "x % of the tower gone", bolts removed, girders down, time played.
The real tower has 18,038 iron parts and 2.5 million rivets — shown once on the job
card as flavour text; the game tower is a scaled, playable version.

### Look
Recognisable Eiffel silhouette: four splayed legs, arches, three platforms,
tapering spire. Low-poly, dark bronze-brown iron, Paris sky, ground plane.

### Save
Money, tools, which girders are gone — survives a restart.
