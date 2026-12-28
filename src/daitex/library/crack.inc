R"daitex({
  "daitex": 1,
  "name": "A crack that branches through paint, plaster and concrete",
  "resolution": 512,
  "tiling_m": 0.8,
  "relief_m": 0.02,
  "seed": 2,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 5, "octaves": 5, "gain": 0.55, "seed": 0 } },
    { "id": "fine", "type": "noise", "kind": "perlin", "params": { "cells": 24, "octaves": 3, "gain": 0.55, "seed": 1 } },
    { "id": "net", "type": "cells", "params": { "cells": 4, "jitter": 1, "seed": 6 } },
    { "id": "net_bent", "type": "warp", "in": "net", "in_b": "bend", "params": { "strength": 0.13 } },
    { "id": "lines", "type": "warp", "in": "net_bent", "in_b": "fine", "params": { "strength": 0.012 } },
    { "id": "reach", "type": "patch", "kind": "ellipse", "params": { "x": 0.5, "y": 0.5, "width": 0.74, "height": 0.74, "round": 0.02, "soft": 0.6 } },
    { "id": "open", "type": "levels", "in": "reach", "params": { "in_min": 0.05, "in_max": 0.75 } },
    { "id": "near", "type": "levels", "in": "lines.edge", "params": { "in_min": 0, "in_max": 0.05, "out_min": 1, "out_max": 0 } },
    { "id": "far", "type": "levels", "in": "open", "params": { "in_min": 0, "in_max": 1, "out_min": 1, "out_max": 0 } },
    { "id": "cut", "type": "mix", "kind": "sub", "in": "near", "in_b": "far", "params": { "factor": 1 } },
    { "id": "gap", "type": "levels", "in": "cut", "params": { "in_min": 0, "in_max": 0.5 } },
    { "id": "wide", "type": "levels", "in": "lines.edge", "params": { "in_min": 0, "in_max": 0.22, "out_min": 1, "out_max": 0 } },
    { "id": "wide_cut", "type": "mix", "kind": "sub", "in": "wide", "in_b": "far", "params": { "factor": 1 } },
    { "id": "loose", "type": "levels", "in": "wide_cut", "params": { "in_min": 0.35, "in_max": 0.6 } },
    { "id": "chips", "type": "mix", "kind": "mul", "in": "loose", "in_b": "fine", "params": { "factor": 1 } },
    { "id": "spall", "type": "levels", "in": "chips", "params": { "in_min": 0.38, "in_max": 0.46 } },
    { "id": "cover", "type": "mix", "kind": "max", "in": "gap", "in_b": "spall", "params": { "factor": 1 } },
    { "id": "colour", "type": "colorramp", "in": "gap", "stops": [{ "t": 0, "rgb": [0.17, 0.16, 0.15] }, { "t": 0.5, "rgb": [0.07, 0.065, 0.06] }, { "t": 1, "rgb": [0.025, 0.022, 0.02] }] },
    { "id": "deep", "type": "levels", "in": "gap", "params": { "in_min": 0, "in_max": 1, "out_min": 0.6, "out_max": 0 } }
  ],

  "out": { "base_color": "colour", "opacity": "cover", "roughness": 0.95, "height": "deep" }
}
)daitex"
