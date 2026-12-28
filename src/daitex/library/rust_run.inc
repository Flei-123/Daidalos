R"daitex({
  "daitex": 1,
  "name": "Rust washed down from a joint or a screw",
  "resolution": 512,
  "tiling_m": 0.6,
  "relief_m": 0.001,
  "seed": 23,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 6, "octaves": 4, "gain": 0.55, "seed": 0 } },
    { "id": "grain", "type": "noise", "kind": "perlin", "params": { "cells": 40, "octaves": 3, "gain": 0.55, "seed": 1 } },
    { "id": "streaky", "type": "noise", "kind": "perlin", "params": { "cells": 30, "octaves": 3, "gain": 0.55, "seed": 2, "cells_y": 2 } },
    { "id": "long", "type": "runs", "params": { "count": 17, "length": 0.82, "width": 0.11, "top": 0.1, "spread": 0.62, "uneven": 1, "wander": 0.02, "taper": 0.75, "bulb": 0 } },
    { "id": "thin", "type": "runs", "params": { "count": 31, "length": 0.7, "width": 0.03, "top": 0.1, "spread": 0.72, "uneven": 1, "wander": 0.015, "taper": 0.5, "bulb": 0, "seed": 5 } },
    { "id": "fade_long", "type": "levels", "in": "long.along", "params": { "in_min": 0, "in_max": 1, "out_min": 1, "out_max": 0 } },
    { "id": "fade_thin", "type": "levels", "in": "thin.along", "params": { "in_min": 0.1, "in_max": 1, "out_min": 1, "out_max": 0 } },
    { "id": "washed", "type": "mix", "kind": "mul", "in": "long.depth", "in_b": "fade_long", "params": { "factor": 1 } },
    { "id": "lines", "type": "mix", "kind": "mul", "in": "thin.depth", "in_b": "fade_thin", "params": { "factor": 1 } },
    { "id": "both", "type": "mix", "kind": "screen", "in": "washed", "in_b": "lines", "params": { "factor": 1 } },
    { "id": "soft", "type": "blur", "in": "both", "params": { "size": 0.006, "passes": 2 } },
    { "id": "wisps", "type": "levels", "in": "streaky", "params": { "in_min": 0.25, "in_max": 0.7, "out_min": 0.3 } },
    { "id": "broken", "type": "mix", "kind": "mul", "in": "soft", "in_b": "wisps", "params": { "factor": 1 } },
    { "id": "root", "type": "patch", "kind": "box", "params": { "x": 0.5, "y": 0.1, "width": 0.66, "height": 0.04, "round": 0.02, "soft": 0.07 } },
    { "id": "root_bent", "type": "warp", "in": "root", "in_b": "bend", "params": { "strength": 0.09 } },
    { "id": "crumbs", "type": "levels", "in": "grain", "params": { "in_min": 0.3, "in_max": 0.6 } },
    { "id": "crust", "type": "mix", "kind": "mul", "in": "root_bent", "in_b": "crumbs", "params": { "factor": 1 } },
    { "id": "all", "type": "mix", "kind": "max", "in": "broken", "in_b": "crust", "params": { "factor": 1 } },
    { "id": "tone", "type": "mix", "kind": "mix", "in": "all", "in_b": "grain", "params": { "factor": 0.3 } },
    { "id": "colour", "type": "colorramp", "in": "tone", "stops": [{ "t": 0.05, "rgb": [0.5, 0.29, 0.14] }, { "t": 0.3, "rgb": [0.43, 0.215, 0.09] }, { "t": 0.6, "rgb": [0.31, 0.14, 0.065] }, { "t": 0.9, "rgb": [0.17, 0.08, 0.05] }] },
    { "id": "cover", "type": "levels", "in": "all", "params": { "in_min": 0.02, "in_max": 0.6, "out_max": 0.94 } },
    { "id": "dull", "type": "levels", "in": "all", "params": { "in_min": 0, "in_max": 1, "out_min": 0.75, "out_max": 0.97 } }
  ],

  "out": { "base_color": "colour", "opacity": "cover", "roughness": "dull", "height": "crust" }
}
)daitex"
