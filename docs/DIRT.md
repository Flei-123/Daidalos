# Dirty ground

```
dai scene.add name=Way kind=dirt props='{"dirt.points":"0,-20 0,0 6,12","dirt.width":5,"dirt.snow":0.6}'
dai scene.add name=Square kind=dirt size='[12,0,9]' position='[4,0,2]' props='{"dirt.puddles":0.8}'
```

Along a way (`dirt.points`, `"x,z x,z"` in the node's space) or over an area
(`size`). Everything is laid on whatever is solid below the node.

| `dirt.` | 0..1 unless said |
|---|---|
| `mud` | dark patches |
| `puddles` | standing water that mirrors |
| `ruts` | wheel ruts (ways only) and footprints |
| `litter` | scraps, twigs, clods; pieces per square metre |
| `snow` | banks ploughed up along both sides (ways only) |
| `width`, `seed` | metres; same seed, same dirt |

At most six draw calls per node.

**Wet.** `env.wet` makes everything shine, the dirt too. On open snow high values
look like ice: leave `env.wet` low there and use `dirt.puddles`, which are wet on
their own.

Code: `src/game/dirt/`. Test: `tests/agent_scene_kit.py`.
