R"daitex({
  "daitex": 1,
  "name": "Rust alone, dust over crust",
  "resolution": 1024,
  "tiling_m": 0.5,
  "relief_m": 0.0022,
  "seed": 4243,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 9, "octaves": 5, "gain": 0.6 } },
    { "id": "age", "type": "noise", "kind": "perlin", "params": { "cells": 5, "octaves": 6, "gain": 0.6, "seed": 1 } },
    { "id": "grain", "type": "noise", "kind": "perlin", "params": { "cells": 64, "octaves": 4, "gain": 0.65, "seed": 2 } },
    { "id": "scab", "type": "noise", "kind": "ridged", "params": { "cells": 20, "octaves": 5, "gain": 0.6, "seed": 3 } },
    { "id": "scab_bent", "type": "warp", "in": "scab", "in_b": "bend", "params": { "strength": 0.05 } },
    { "id": "crust", "type": "mix", "in": "scab_bent", "in_b": "grain", "params": { "factor": 0.55 } },
    { "id": "tone", "type": "mix", "in": "age", "in_b": "crust", "params": { "factor": 0.45 } },
    { "id": "colour", "type": "colorramp", "in": "tone", "stops": [
      { "t": 0.22, "rgb": [ 0.12, 0.066, 0.05 ] },
      { "t": 0.4, "rgb": [ 0.215, 0.115, 0.075 ] },
      { "t": 0.55, "rgb": [ 0.33, 0.18, 0.10 ] },
      { "t": 0.74, "rgb": [ 0.47, 0.285, 0.16 ] } ] },
    { "id": "dull", "type": "levels", "in": "crust", "params": { "out_min": 0.78, "out_max": 0.97 } }
  ],

  "out": { "base_color": "colour", "roughness": "dull", "metallic": 0.0, "height": "crust" }
}
)daitex"
