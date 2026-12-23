R"daitex({
  "daitex": 1,
  "name": "Forest soil",
  "resolution": 1024,
  "seed": 2207,
  "tiling_m": 1.5,
  "relief_m": 0.05,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 8, "octaves": 5, "gain": 0.6 } },
    { "id": "ground", "type": "noise", "kind": "perlin", "params": { "cells": 5, "octaves": 6, "gain": 0.55, "seed": 1 } },
    { "id": "crumb", "type": "noise", "kind": "worley", "params": { "cells": 34, "octaves": 3, "gain": 0.6, "seed": 2 } },
    { "id": "crumbs", "type": "levels", "in": "crumb", "params": { "in_max": 0.75, "out_min": 1, "out_max": 0 } },
    { "id": "earth", "type": "mix", "in": "ground", "in_b": "crumbs", "params": { "factor": 0.4 } },

    { "id": "stones", "type": "cells", "params": { "cells": 13, "jitter": 0.95, "seed": 3 } },
    { "id": "stones_bent", "type": "warp", "in": "stones", "in_b": "bend", "params": { "strength": 0.05 } },
    { "id": "dome", "type": "levels", "in": "stones_bent.edge", "params": { "in_min": 0.04, "in_max": 0.6, "gamma": 2.6 } },
    { "id": "few", "type": "levels", "in": "stones_bent.id", "params": { "in_min": 0.7, "in_max": 0.74 } },
    { "id": "chipped", "type": "mix", "in": "dome", "in_b": "bend", "params": { "factor": 0.25 } },
    { "id": "pebble", "type": "mix", "kind": "mul", "in": "chipped", "in_b": "few", "params": { "factor": 1 } },
    { "id": "stony", "type": "height_blend", "in": "earth", "in_b": "pebble", "params": { "cover": 0.5, "soft": 0.06 } },

    { "id": "litter", "type": "scatter", "kind": "needle",
      "params": { "cells": 14, "density": 4, "length": 1.6, "width": 0.045, "spread": 1, "seed": 7 } },
    { "id": "litter_on", "type": "levels", "in": "litter.edge", "params": { "in_max": 0.3 } },
    { "id": "height", "type": "mix", "kind": "add", "in": "stony.height", "in_b": "litter_on", "params": { "factor": 0.06 } },

    { "id": "earth_colour", "type": "colorramp", "in": "earth", "stops": [
      { "t": 0.0, "rgb": [ 0.110, 0.078, 0.054 ] },
      { "t": 0.45, "rgb": [ 0.235, 0.172, 0.120 ] },
      { "t": 1.0, "rgb": [ 0.420, 0.330, 0.240 ] } ] },
    { "id": "stone_colour", "type": "colorramp", "in": "stones_bent.id", "stops": [
      { "t": 0.7, "rgb": [ 0.25, 0.235, 0.21 ] },
      { "t": 0.85, "rgb": [ 0.33, 0.31, 0.275 ] },
      { "t": 1.0, "rgb": [ 0.27, 0.27, 0.26 ] } ] },
    { "id": "mixed", "type": "mix", "in": "earth_colour", "in_b": "stone_colour", "fac": "stony.mask" },
    { "id": "straw", "type": "colorramp", "in": "litter.id", "stops": [
      { "t": 0.0, "rgb": [ 0.22, 0.145, 0.085 ] },
      { "t": 0.6, "rgb": [ 0.35, 0.245, 0.14 ] },
      { "t": 1.0, "rgb": [ 0.50, 0.40, 0.25 ] } ] },
    { "id": "colour", "type": "mix", "in": "mixed", "in_b": "straw", "fac": "litter_on" },
    { "id": "rough", "type": "levels", "in": "stony.mask", "params": { "out_min": 0.96, "out_max": 0.72 } },
    { "id": "ao", "type": "ao", "in": "height", "params": { "size": 0.014, "strength": 1.6 } }
  ],

  "out": { "base_color": "colour", "occlusion": "ao", "roughness": "rough", "metallic": 0, "height": "height" }
}
)daitex"
