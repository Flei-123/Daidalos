# Proving ground

A test track for vehicles, laid out like a skate park: seven surfaces side by side for braking,
jumps, a loop, a half pipe, a tube, a steep curve, a skid pad, things that shake the suspension,
climbs, and stacks to drive into. A screen shows speed, gear, the forces on the driver and, for
each wheel, its load and how fast it slides; braking distances, sprints and jumps are measured.

    examples/proving_ground/build.py          # writes project/ (assets are fetched by licences.json)
    dai play project=examples/proving_ground/project

| key | does |
|---|---|
| W A S D or arrows, space | drive, handbrake; on a pad the triggers, the left stick and A |
| T, G | next, previous station |
| R | set the car upright |
| C, H | camera; hide the list |
| 1 to 5 | driven axle, ABS, traction control, tyres, springs |

| file | job |
|---|---|
| `build.py` | what stands where |
| `course.py` | the obstacles, as profiles made of planks |
| `paint.py` | materials, signs, lines, numbers |
| `cars.py` | the car: body, wheels, sounds |
| `scripts/` | driving and cameras (`car.js`), the screen (`gauges.js`), what is measured (`measure.js`) |

The physics behind it is checked by `tests/agent_vehicle.py`, `tests/test_vehicle.cpp` and
`tests/test_surfaces.cpp`.
