R"daitex({
  "daitex": 1,
  "name": "Conifer bark",
  "resolution": 1024,
  "seed": 503,
  "tiling_m": 0.6,
  "relief_m": 0.035,

  "nodes": [
    { "id": "bend", "type": "noise", "kind": "perlin", "params": { "cells": 6, "cells_y": 4, "octaves": 6, "gain": 0.62 } },
    { "id": "plates", "type": "cells", "params": { "cells": 10, "cells_y": 2, "jitter": 1 } },
    { "id": "plates_bent", "type": "warp", "in": "plates", "in_b": "bend", "params": { "strength": 0.2 } },
    { "id": "fissure", "type": "levels", "in": "plates_bent.edge", "params": { "in_min": 0.02, "in_max": 0.5, "gamma": 1.9 } },
    { "id": "strands", "type": "noise", "kind": "ridged", "params": { "cells": 22, "cells_y": 3, "octaves": 5, "gain": 0.6, "seed": 3 } },
    { "id": "strands_bent", "type": "warp", "in": "strands", "in_b": "bend", "params": { "strength": 0.08 } },
    { "id": "flakes", "type": "cells", "params": { "cells": 14, "cells_y": 16, "jitter": 1, "seed": 5 } },
    { "id": "flakes_bent", "type": "warp", "in": "flakes", "in_b": "bend", "params": { "strength": 0.12 } },
    { "id": "layered", "type": "mix", "in": "strands_bent", "in_b": "flakes_bent.id", "params": { "factor": 0.38 } },
    { "id": "raised", "type": "levels", "in": "layered", "params": { "out_min": 0.45 } },
    { "id": "height", "type": "mix", "kind": "mul", "in": "raised", "in_b": "fissure", "params": { "factor": 0.88 } },

    { "id": "wood", "type": "colorramp", "in": "height", "stops": [
      { "t": 0.0, "rgb": [ 0.075, 0.050, 0.036 ] },
      { "t": 0.25, "rgb": [ 0.185, 0.122, 0.085 ] },
      { "t": 0.55, "rgb": [ 0.345, 0.250, 0.185 ] },
      { "t": 1.0, "rgb": [ 0.560, 0.455, 0.365 ] } ] },
    { "id": "tone", "type": "colorramp", "in": "flakes_bent.id", "stops": [
      { "t": 0.0, "rgb": [ 0.56, 0.46, 0.40 ] },
      { "t": 1.0, "rgb": [ 0.46, 0.50, 0.52 ] } ] },
    { "id": "colour", "type": "mix", "kind": "overlay", "in": "wood", "in_b": "tone", "params": { "factor": 0.3 } },
    { "id": "rough", "type": "levels", "in": "height", "params": { "out_min": 0.98, "out_max": 0.8 } },
    { "id": "ao", "type": "ao", "in": "height", "params": { "size": 0.018, "strength": 1.7 } }
  ],

  "out": { "base_color": "colour", "occlusion": "ao", "roughness": "rough", "metallic": 0, "height": "height" }
}
)daitex"
