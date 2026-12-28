R"daitex({
  "daitex": 1,
  "name": "The order in which paint comes off: dark goes first",
  "resolution": 1024,
  "tiling_m": 0.7,
  "relief_m": 0.0005,
  "seed": 71,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 11, "octaves": 5, "gain": 0.6, "seed": 0 } },
    { "id": "large", "type": "noise", "kind": "perlin", "params": { "cells": 7, "octaves": 7, "gain": 0.62, "seed": 1 } },
    { "id": "torn", "type": "warp", "in": "large", "in_b": "bend", "params": { "strength": 0.05 } },
    { "id": "small", "type": "noise", "kind": "perlin", "params": { "cells": 44, "octaves": 5, "gain": 0.62, "seed": 2 } },
    { "id": "both", "type": "mix", "in": "torn", "in_b": "small", "params": { "factor": 0.42 } },
    { "id": "order", "type": "levels", "in": "both", "params": { "in_min": 0.32, "in_max": 0.68, "out_min": 0.03 } }
  ],

  "out": { "base_color": "order", "roughness": 0.8, "height": "order" }
}
)daitex"
