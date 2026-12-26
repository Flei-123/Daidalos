# examples/models/park

Characters of the amusement park Whistle Peak. Built with `build/dai model.build`,
mesh-checked by `tests/test_modelling_forms.cpp`, language in `docs/MODELLING.md`.

| recipe | size | triangles (levels) | clips |
|---|---|---|---|
| `tilly.json` | 1.1 m with cap | 34 332 / 17 168 / 6 870 | `idle` 5 s, `wave` 2.4 s, `whistle` 2.4 s, `curious` 4 s, `proud` 3.6 s, `sulk` 4.4 s, `startled` 2.4 s, `still` 4 s |
| `parade.json` | 2.3 m with cap | 40 726 / 20 016 / 7 916 | `stand` 8 s, `walk` 2 s, `stride` 0.96 s, `chase` 0.64 s, `listen` 7 s, `dance` 3.6 s, `collapse` 3.2 s |

`parade.json` is `like` `tilly.json`: it says only what differs. A change to a
shared part of Tilly changes both, so build both.

Clips
- All of them repeat, except `collapse`: it plays once and its last pose stays.
- `startled` jumps in its first 0.4 s, then trembles. `still` has no motion at
  all, not even a blink; that is its meaning.
- Feet stand on the ground when the figure moves forward at 0.40 m/s in
  `walk`, 1.5 m/s in `stride` and 3.2 m/s in `chase`. The clips themselves stay in place.
- No clip fades into another by itself: they start and end in their own pose.

Face joints (twins `_r`): `lid_up_l` (+x closes, 74 degrees is shut), `lid_low_l`
(-x closes, 16), `brow_l`, `eye_l` (gaze), `pupil_l` (move -z by 0.002 for a
small pupil), `lip_l` (up: smile, out: full cheeks), `jaw` (+x opens), `ear_l`.
The whistle hangs on its own joint `whistle`, the cap on `cap`.

`textures/fur.daitex` is short undyed fur; the recipes tint it.
