R"daitex({
  "daitex": 1,
  "name": "Dragon scales",
  "resolution": 1024,
  "seed": 71,
  "tiling_m": 0.8,
  "relief_m": 0.014,

  "nodes": [
    { "id": "drift", "type": "noise", "kind": "perlin", "params": { "cells": 4, "octaves": 3 } },
    { "id": "plates", "type": "scales",
      "params": { "rows": 14, "cols": 9, "overlap": 1.0, "width": 1.3, "point": 0.45, "bevel": 0.22,
                  "tilt": 0.75, "keel": 0.55, "jitter": 0.45 } },
    { "id": "bent", "type": "warp", "in": "plates", "in_b": "drift", "params": { "strength": 0.06 } },

    { "id": "fibre", "type": "noise", "kind": "ridged", "params": { "cells": 56, "cells_y": 9, "octaves": 3, "seed": 3 } },
    { "id": "pores", "type": "noise", "kind": "perlin", "params": { "cells": 60, "octaves": 3, "seed": 5 } },
    { "id": "skin", "type": "mix", "in": "fibre", "in_b": "pores", "params": { "factor": 0.45 } },
    { "id": "height", "type": "mix", "kind": "mul", "in": "bent.height", "in_b": "skin", "params": { "factor": 0.22 } },

    { "id": "body", "type": "colorramp", "in": "bent.height", "stops": [
      { "t": 0.0, "rgb": [ 0.030, 0.050, 0.045 ] },
      { "t": 0.35, "rgb": [ 0.075, 0.150, 0.110 ] },
      { "t": 0.7, "rgb": [ 0.150, 0.290, 0.175 ] },
      { "t": 1.0, "rgb": [ 0.330, 0.440, 0.230 ] } ] },
    { "id": "tone", "type": "colorramp", "in": "bent.id", "stops": [
      { "t": 0.0, "rgb": [ 0.33, 0.40, 0.42 ] },
      { "t": 0.5, "rgb": [ 0.50, 0.50, 0.46 ] },
      { "t": 1.0, "rgb": [ 0.66, 0.60, 0.42 ] } ] },
    { "id": "varied", "type": "mix", "kind": "overlay", "in": "body", "in_b": "tone", "params": { "factor": 0.8 } },
    { "id": "worn", "type": "edges", "kind": "outer", "in": "height", "params": { "size": 0.006, "strength": 3.5 } },
    { "id": "gold", "type": "const", "rgb": [ 0.56, 0.52, 0.27 ] },
    { "id": "wear", "type": "levels", "in": "worn", "params": { "out_max": 0.5 } },
    { "id": "tipped", "type": "mix", "in": "varied", "in_b": "gold", "fac": "wear" },
    { "id": "gap", "type": "levels", "in": "bent.edge", "params": { "in_max": 0.16, "out_min": 0.25 } },
    { "id": "stain", "type": "levels", "in": "skin", "params": { "in_min": 0.1, "in_max": 0.7, "out_min": 0.7 } },
    { "id": "grimy", "type": "mix", "kind": "mul", "in": "tipped", "in_b": "stain", "params": { "factor": 1 } },
    { "id": "colour", "type": "mix", "kind": "mul", "in": "grimy", "in_b": "gap", "params": { "factor": 1 } },

    { "id": "shine", "type": "levels", "in": "height", "params": { "in_min": 0.1, "in_max": 0.9, "out_min": 0.78, "out_max": 0.36 } },
    { "id": "ao", "type": "ao", "in": "height", "params": { "size": 0.012, "strength": 1.6 } }
  ],

  "out": { "base_color": "colour", "occlusion": "ao", "roughness": "shine", "metallic": 0, "height": "height" }
}
)daitex"
