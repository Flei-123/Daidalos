# src/game/ride

Riding on moving floors. A floor is any solid body physics does not simulate
(static or kinematic): a lift, a deck, a boat, a plank. Riders are the dynamic
bodies that stand on one, directly or on top of another rider.

- `ride.hpp` state and the steps of a tick; `../game_ride.cpp` calls them.
- `carry.cpp` moves riders by what their floor moved (figures keep upright,
  loose things turn with the floor).
- `hold.cpp` integrates velocity-driven floors itself, so friction does not move
  riders a second time.
- `settle.cpp` finds what each rider stands on; jumping off keeps the floor's
  speed, landing takes it off again. A figure in the air has no friction, or being
  steered against a wall would hold it up.

Scripts see velocities relative to the floor. Tests: `tests/agent_moving.py`.
