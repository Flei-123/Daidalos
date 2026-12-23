R"daitex({
  "daitex": 1,
  "name": "Mossy rock",
  "resolution": 1024,
  "seed": 1311,
  "tiling_m": 1.6,
  "relief_m": 0.07,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 6, "octaves": 5 } },
    { "id": "mass", "type": "noise", "kind": "ridged", "params": { "cells": 3, "octaves": 7, "gain": 0.52, "seed": 2 } },
    { "id": "mass_bent", "type": "warp", "in": "mass", "in_b": "bend", "params": { "strength": 0.12 } },
    { "id": "blocks", "type": "cells", "params": { "cells": 5, "jitter": 1, "seed": 4 } },
    { "id": "blocks_bent", "type": "warp", "in": "blocks", "in_b": "bend", "params": { "strength": 0.16 } },
    { "id": "crack", "type": "levels", "in": "blocks_bent.edge", "params": { "in_max": 0.09, "gamma": 1.6 } },
    { "id": "grit", "type": "noise", "kind": "perlin", "params": { "cells": 40, "octaves": 4, "gain": 0.6, "seed": 6 } },
    { "id": "face", "type": "mix", "in": "mass_bent", "in_b": "blocks_bent.id", "params": { "factor": 0.25 } },
    { "id": "rough_face", "type": "mix", "in": "face", "in_b": "grit", "params": { "factor": 0.22 } },
    { "id": "rock", "type": "mix", "kind": "mul", "in": "rough_face", "in_b": "crack", "params": { "factor": 0.55 } },

    { "id": "clump", "type": "noise", "kind": "worley", "params": { "cells": 26, "octaves": 3, "gain": 0.6, "seed": 8 } },
    { "id": "tuft", "type": "levels", "in": "clump", "params": { "in_max": 0.8, "out_min": 1, "out_max": 0.35 } },
    { "id": "moss_mass", "type": "noise", "kind": "perlin", "params": { "cells": 5, "octaves": 4, "seed": 10 } },
    { "id": "moss_cover", "type": "levels", "in": "moss_mass", "params": { "in_min": 0.36, "in_max": 0.66, "out_max": 0.85 } },
    { "id": "moss_height", "type": "mix", "in": "tuft", "in_b": "rock", "params": { "factor": 0.45 } },
    { "id": "over", "type": "height_blend", "in": "rock", "in_b": "moss_height", "fac": "moss_cover", "params": { "soft": 0.12 } },

    { "id": "stone_colour", "type": "colorramp", "in": "rock", "stops": [
      { "t": 0.0, "rgb": [ 0.115, 0.108, 0.098 ] },
      { "t": 0.3, "rgb": [ 0.300, 0.290, 0.268 ] },
      { "t": 0.6, "rgb": [ 0.430, 0.415, 0.380 ] },
      { "t": 1.0, "rgb": [ 0.600, 0.585, 0.540 ] } ] },
    { "id": "lichen_mask", "type": "levels", "in": "bend", "params": { "in_min": 0.6, "in_max": 0.72, "out_max": 0.45 } },
    { "id": "lichen", "type": "const", "rgb": [ 0.52, 0.53, 0.41 ] },
    { "id": "stone", "type": "mix", "in": "stone_colour", "in_b": "lichen", "fac": "lichen_mask" },
    { "id": "moss_colour", "type": "colorramp", "in": "moss_height", "stops": [
      { "t": 0.0, "rgb": [ 0.070, 0.085, 0.035 ] },
      { "t": 0.45, "rgb": [ 0.165, 0.200, 0.075 ] },
      { "t": 1.0, "rgb": [ 0.375, 0.400, 0.165 ] } ] },
    { "id": "colour", "type": "mix", "in": "stone", "in_b": "moss_colour", "fac": "over.mask" },

    { "id": "dry", "type": "levels", "in": "rock", "params": { "out_min": 0.92, "out_max": 0.72 } },
    { "id": "soft", "type": "const", "params": { "value": 1.0 } },
    { "id": "rough", "type": "mix", "in": "dry", "in_b": "soft", "fac": "over.mask" },
    { "id": "ao", "type": "ao", "in": "over.height", "params": { "size": 0.02, "strength": 1.4 } }
  ],

  "out": { "base_color": "colour", "occlusion": "ao", "roughness": "rough", "metallic": 0, "height": "over.height" }
}
)daitex"
