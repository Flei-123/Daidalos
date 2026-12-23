R"daitex({
  "daitex": 1,
  "name": "Rusted painted steel",
  "resolution": 1024,
  "seed": 4242,
  "tiling_m": 1.0,
  "relief_m": 0.012,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 9, "octaves": 5, "gain": 0.6 } },
    { "id": "spread", "type": "noise", "kind": "perlin", "params": { "cells": 4, "octaves": 6, "gain": 0.58, "seed": 1 } },
    { "id": "spread_bent", "type": "warp", "in": "spread", "in_b": "bend", "params": { "strength": 0.1 } },
    { "id": "grain", "type": "noise", "kind": "perlin", "params": { "cells": 48, "octaves": 4, "gain": 0.65, "seed": 2 } },

    { "id": "crust_big", "type": "noise", "kind": "ridged", "params": { "cells": 14, "octaves": 5, "gain": 0.6, "seed": 3 } },
    { "id": "crust", "type": "mix", "in": "crust_big", "in_b": "grain", "params": { "factor": 0.5 } },
    { "id": "eaten", "type": "levels", "in": "spread_bent", "params": { "in_min": 0.44, "in_max": 0.6 } },
    { "id": "over", "type": "height_blend", "in": "grain", "in_b": "crust", "fac": "eaten", "params": { "soft": 0.08 } },

    { "id": "paint_height", "type": "const", "params": { "value": 0.75 } },
    { "id": "dimple", "type": "mix", "in": "paint_height", "in_b": "grain", "params": { "factor": 0.05 } },
    { "id": "sunken", "type": "levels", "in": "crust", "params": { "out_min": 0.15, "out_max": 0.95 } },
    { "id": "height", "type": "mix", "in": "dimple", "in_b": "sunken", "fac": "over.mask" },

    { "id": "paint", "type": "colorramp", "in": "bend", "stops": [
      { "t": 0.3, "rgb": [ 0.165, 0.330, 0.370 ] },
      { "t": 0.7, "rgb": [ 0.225, 0.410, 0.440 ] } ] },
    { "id": "halo", "type": "levels", "in": "spread_bent", "params": { "in_min": 0.36, "in_max": 0.52, "out_max": 0.7 } },
    { "id": "bleed", "type": "const", "rgb": [ 0.37, 0.24, 0.14 ] },
    { "id": "stained", "type": "mix", "in": "paint", "in_b": "bleed", "fac": "halo" },
    { "id": "rust_colour", "type": "colorramp", "in": "crust", "stops": [
      { "t": 0.1, "rgb": [ 0.115, 0.065, 0.048 ] },
      { "t": 0.4, "rgb": [ 0.275, 0.145, 0.090 ] },
      { "t": 0.65, "rgb": [ 0.425, 0.235, 0.135 ] },
      { "t": 0.9, "rgb": [ 0.560, 0.365, 0.220 ] } ] },
    { "id": "colour", "type": "mix", "in": "stained", "in_b": "rust_colour", "fac": "over.mask" },
    { "id": "chip", "type": "levels", "in": "over.seam", "params": { "in_min": 0.35, "in_max": 0.8, "out_max": 0.75 } },
    { "id": "bare", "type": "const", "rgb": [ 0.56, 0.55, 0.53 ] },
    { "id": "chipped", "type": "mix", "in": "colour", "in_b": "bare", "fac": "chip" },
    { "id": "gloss", "type": "levels", "in": "bend", "params": { "out_min": 0.3, "out_max": 0.5 } },
    { "id": "dull", "type": "const", "params": { "value": 0.95 } },
    { "id": "rough", "type": "mix", "in": "gloss", "in_b": "dull", "fac": "over.mask" },
    { "id": "ao", "type": "ao", "in": "height", "params": { "size": 0.01, "strength": 1.2 } }
  ],

  "out": { "base_color": "chipped", "occlusion": "ao", "roughness": "rough", "metallic": "chip", "height": "height" }
}
)daitex"
