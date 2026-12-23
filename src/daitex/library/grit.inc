R"daitex({
  "daitex": 1,
  "detail": true,
  "name": "Mineral grit",
  "resolution": 512,
  "seed": 77,
  "tiling_m": 0.15,
  "relief_m": 0.0016,

  "nodes": [
    { "id": "grains", "type": "cells", "params": { "cells": 40, "jitter": 1.0 } },
    { "id": "round", "type": "levels", "in": "grains.edge", "params": { "in_max": 0.45, "gamma": 1.5 } },
    { "id": "sizes", "type": "mix", "kind": "mul", "in": "round", "in_b": "grains.id" },
    { "id": "dust", "type": "noise", "kind": "perlin", "params": { "cells": 24, "octaves": 5, "gain": 0.7 } },
    { "id": "height", "type": "mix", "in": "dust", "in_b": "sizes", "params": { "factor": 0.55 } },
    { "id": "tone", "type": "mix", "in": "dust", "in_b": "grains.id", "params": { "factor": 0.45 } },
    { "id": "light", "type": "levels", "in": "tone", "params": { "out_min": 0.52, "out_max": 0.78 } }
  ],

  "out": { "base_color": "light", "height": "height" }
})daitex"
