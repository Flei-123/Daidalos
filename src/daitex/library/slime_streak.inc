R"daitex({
  "daitex": 1,
  "name": "Black slime that slid down and left a film",
  "resolution": 512,
  "tiling_m": 0.6,
  "relief_m": 0.012,
  "seed": 31,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 4, "octaves": 3, "gain": 0.55, "seed": 0 } },
    { "id": "film", "type": "noise", "kind": "perlin", "params": { "cells": 9, "octaves": 4, "gain": 0.55, "seed": 2, "cells_y": 3 } },
    { "id": "run", "type": "runs", "params": { "count": 13, "length": 0.82, "width": 0.12, "top": 0.12, "spread": 0.6, "uneven": 1, "wander": 0.035, "taper": 0.72, "bulb": 0.9 } },
    { "id": "head", "type": "patch", "kind": "box", "params": { "x": 0.5, "y": 0.14, "width": 0.6, "height": 0.1, "round": 0.03, "soft": 0.12 } },
    { "id": "head_bent", "type": "warp", "in": "head", "in_b": "bend", "params": { "strength": 0.2 } },
    { "id": "body", "type": "mix", "kind": "max", "in": "run.depth", "in_b": "head_bent", "params": { "factor": 1 } },
    { "id": "round", "type": "blur", "in": "body", "params": { "size": 0.012, "passes": 2 } },
    { "id": "mass", "type": "levels", "in": "round", "params": { "in_min": 0.22, "in_max": 0.34 } },
    { "id": "smear", "type": "patch", "kind": "box", "params": { "x": 0.5, "y": 0.48, "width": 0.62, "height": 0.6, "round": 0.1, "soft": 0.3 } },
    { "id": "smear_bent", "type": "warp", "in": "smear", "in_b": "bend", "params": { "strength": 0.16 } },
    { "id": "holes", "type": "levels", "in": "film", "params": { "in_min": 0.42, "in_max": 0.62 } },
    { "id": "thin", "type": "mix", "kind": "mul", "in": "smear_bent", "in_b": "holes", "params": { "factor": 1 } },
    { "id": "stain", "type": "levels", "in": "thin", "params": { "in_min": 0, "in_max": 1, "out_max": 0.4 } },
    { "id": "cover", "type": "mix", "kind": "max", "in": "mass", "in_b": "stain", "params": { "factor": 1 } },
    { "id": "colour", "type": "colorramp", "in": "round", "stops": [{ "t": 0, "rgb": [0.085, 0.078, 0.05] }, { "t": 0.3, "rgb": [0.03, 0.028, 0.024] }, { "t": 1, "rgb": [0.014, 0.013, 0.014] }] },
    { "id": "gloss", "type": "levels", "in": "film", "params": { "in_min": 0.2, "in_max": 0.8, "out_min": 0.05, "out_max": 0.2 } }
  ],

  "out": { "base_color": "colour", "opacity": "cover", "roughness": "gloss", "height": "round" }
}
)daitex"
