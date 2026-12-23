R"daitex({
  "daitex": 1,
  "name": "Conifer needles",
  "resolution": 1024,
  "seed": 88,
  "tiling_m": 0.4,
  "relief_m": 0.016,

  "nodes": [
    { "id": "low", "type": "scatter", "kind": "needle",
      "params": { "cells": 18, "density": 6, "length": 3, "width": 0.055, "spread": 0.5, "seed": 4 } },
    { "id": "top", "type": "scatter", "kind": "needle",
      "params": { "cells": 18, "density": 5, "length": 3.2, "width": 0.05, "spread": 0.32 } },
    { "id": "tuft", "type": "noise", "kind": "perlin", "params": { "cells": 6, "octaves": 3 } },
    { "id": "deep", "type": "levels", "in": "low.height", "params": { "out_max": 0.5 } },
    { "id": "cover", "type": "levels", "in": "tuft", "params": { "in_min": 0.3, "in_max": 0.6, "out_min": 0.42, "out_max": 0.6 } },
    { "id": "pile", "type": "height_blend", "in": "deep", "in_b": "top.height", "fac": "cover", "params": { "soft": 0.04 } },

    { "id": "fresh", "type": "colorramp", "in": "top.id", "stops": [
      { "t": 0.0, "rgb": [ 0.120, 0.215, 0.105 ] },
      { "t": 0.7, "rgb": [ 0.205, 0.325, 0.140 ] },
      { "t": 0.95, "rgb": [ 0.340, 0.430, 0.185 ] },
      { "t": 1.0, "rgb": [ 0.430, 0.310, 0.140 ] } ] },
    { "id": "old", "type": "colorramp", "in": "low.id", "stops": [
      { "t": 0.0, "rgb": [ 0.075, 0.130, 0.075 ] },
      { "t": 0.9, "rgb": [ 0.130, 0.200, 0.095 ] },
      { "t": 1.0, "rgb": [ 0.240, 0.165, 0.080 ] } ] },
    { "id": "leaf", "type": "mix", "in": "old", "in_b": "fresh", "fac": "pile.mask" },
    { "id": "light", "type": "levels", "in": "pile.height", "params": { "in_max": 0.8, "out_min": 0.22, "gamma": 1.2 } },
    { "id": "colour", "type": "mix", "kind": "mul", "in": "leaf", "in_b": "light", "params": { "factor": 1 } },
    { "id": "rough", "type": "levels", "in": "pile.height", "params": { "out_min": 0.9, "out_max": 0.5 } },
    { "id": "ao", "type": "ao", "in": "pile.height", "params": { "size": 0.012, "strength": 1.2 } }
  ],

  "out": { "base_color": "colour", "occlusion": "ao", "roughness": "rough", "metallic": 0, "height": "pile.height" }
}
)daitex"
