R"daitex({
  "daitex": 1,
  "name": "The wet print of a right boot, toes up; lay it 0.13 m wide and 0.32 m long",
  "resolution": 512,
  "tiling_m": 0.34,
  "relief_m": 0.0004,
  "seed": 7,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 7, "octaves": 4, "gain": 0.55, "seed": 0 } },
    { "id": "worn", "type": "noise", "kind": "perlin", "params": { "cells": 12, "octaves": 4, "gain": 0.55, "seed": 3 } },
    { "id": "ball", "type": "patch", "kind": "box", "params": { "x": 0.5, "y": 0.27, "width": 0.9, "height": 0.4, "round": 0.2, "soft": 0 } },
    { "id": "toe", "type": "patch", "kind": "box", "params": { "x": 0.43, "y": 0.17, "width": 0.72, "height": 0.26, "round": 0.13, "soft": 0 } },
    { "id": "arch", "type": "patch", "kind": "box", "params": { "x": 0.55, "y": 0.5, "width": 0.58, "height": 0.36, "round": 0.1, "soft": 0 } },
    { "id": "heel", "type": "patch", "kind": "box", "params": { "x": 0.55, "y": 0.8, "width": 0.7, "height": 0.28, "round": 0.14, "soft": 0 } },
    { "id": "front", "type": "mix", "kind": "max", "in": "ball", "in_b": "toe", "params": { "factor": 1 } },
    { "id": "sole_front", "type": "mix", "kind": "max", "in": "front", "in_b": "heel", "params": { "factor": 1 } },
    { "id": "bars", "type": "brick", "params": { "rows": 26, "cols": 3, "gap": 0.3, "shift": 0.5, "bevel": 0.1 } },
    { "id": "tread", "type": "levels", "in": "bars", "params": { "in_min": 0.05, "in_max": 0.35, "out_min": 0.12 } },
    { "id": "printed", "type": "mix", "kind": "mul", "in": "sole_front", "in_b": "tread", "params": { "factor": 1 } },
    { "id": "arch_faint", "type": "levels", "in": "arch", "params": { "in_min": 0, "in_max": 1, "out_max": 0.22 } },
    { "id": "sole", "type": "mix", "kind": "max", "in": "printed", "in_b": "arch_faint", "params": { "factor": 1 } },
    { "id": "wet_edge", "type": "warp", "in": "sole", "in_b": "bend", "params": { "strength": 0.012 } },
    { "id": "patchy", "type": "levels", "in": "worn", "params": { "in_min": 0.3, "in_max": 0.52, "out_min": 0.15 } },
    { "id": "left", "type": "mix", "kind": "mul", "in": "wet_edge", "in_b": "patchy", "params": { "factor": 1 } },
    { "id": "cover", "type": "levels", "in": "left", "params": { "in_min": 0, "in_max": 1, "out_max": 0.9 } },
    { "id": "colour", "type": "colorramp", "in": "worn", "stops": [{ "t": 0.3, "rgb": [0.055, 0.05, 0.042] }, { "t": 0.7, "rgb": [0.095, 0.085, 0.07] }] }
  ],

  "out": { "base_color": "colour", "opacity": "cover", "roughness": 0.1, "height": "cover" }
}
)daitex"
