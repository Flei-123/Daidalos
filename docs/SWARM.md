# Swarms: many toward one

```
dai scene.add name=Crowd kind=swarm asset=models/visitor.glb position='[0,0,-20]' size='[10,0,6]' \
    props='{"swarm.count":30,"swarm.target":"camera"}'
```

Copies of the node's model start spread over `size` around the node and walk on
the walkable ground (docs/GAME_API.md, navigation) to the goal. They keep
apart, turn as they go, and each is at its own moment of the clip.

| `swarm.` | |
|---|---|
| `count` | at most 300 |
| `target` | a node's name, or `camera` (the film camera in a film) |
| `speed`, `spacing`, `stop` | m/s, metres between two, metres before the goal |
| `clip`, `idle` | animation on the way (`walk`) and once there (`idle`) |
| `area`, `seed` | where they start; same seed, same walk |

They have no physics bodies. `state.query nodes=["Crowd"]` lists their places.

Code: `src/game/swarm/`. Test: `tests/agent_scene_kit.py`.
