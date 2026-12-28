R"daitex({
  "daitex": 1,
  "name": "Old oil and dust, thick in the middle",
  "resolution": 512,
  "tiling_m": 1.0,
  "relief_m": 0.0008,
  "seed": 17,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 3, "octaves": 4, "gain": 0.55, "seed": 0 } },
    { "id": "spots", "type": "noise", "kind": "perlin", "params": { "cells": 10, "octaves": 5, "gain": 0.55, "seed": 1 } },
    { "id": "drag", "type": "noise", "kind": "perlin", "params": { "cells": 26, "octaves": 3, "gain": 0.55, "seed": 2, "cells_y": 4 } },
    { "id": "area", "type": "patch", "kind": "ellipse", "params": { "x": 0.5, "y": 0.5, "width": 0.6, "height": 0.6, "round": 0.3, "soft": 0.5 } },
    { "id": "area_bent", "type": "warp", "in": "area", "in_b": "bend", "params": { "strength": 0.22 } },
    { "id": "broken", "type": "levels", "in": "spots", "params": { "in_min": 0.28, "in_max": 0.62 } },
    { "id": "dirt", "type": "mix", "kind": "mul", "in": "area_bent", "in_b": "broken", "params": { "factor": 1 } },
    { "id": "streaks", "type": "levels", "in": "drag", "params": { "in_min": 0.3, "in_max": 0.7, "out_min": 0.55 } },
    { "id": "cover_raw", "type": "mix", "kind": "mul", "in": "dirt", "in_b": "streaks", "params": { "factor": 1 } },
    { "id": "cover", "type": "levels", "in": "cover_raw", "params": { "in_min": 0.04, "in_max": 0.8, "out_max": 0.88 } },
    { "id": "colour", "type": "colorramp", "in": "spots", "stops": [{ "t": 0.3, "rgb": [0.15, 0.13, 0.095] }, { "t": 0.5, "rgb": [0.085, 0.075, 0.058] }, { "t": 0.75, "rgb": [0.045, 0.04, 0.034] }] },
    { "id": "oily", "type": "levels", "in": "spots", "params": { "in_min": 0.3, "in_max": 0.7, "out_min": 0.7, "out_max": 0.26 } }
  ],

  "out": { "base_color": "colour", "opacity": "cover", "roughness": "oily", "height": "cover_raw" }
}
)daitex"
