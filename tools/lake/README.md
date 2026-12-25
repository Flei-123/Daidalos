# lake - dawn over a mountain lake

The Gosausee with a glass mark that glows, as in the XoffiOS film. It shows what the
renderer makes of a landscape: water, mist, painted sky, edge-lit glass, snowy rock.
The camera is that of the Blender pictures it is measured against.

| File | Task |
|---|---|
| `prepare.py` | writes the data folder from the scan of the valley (needs numpy, scipy, rasterio) |
| `lake_data.*` | reads it |
| `lake_scene.*`, `lake_parts.hpp` | puts the parts together, light, camera |
| `dawn.cpp` | sky, air and water of a moment |
| `mark.cpp` | the glass and the lamps that carry its light |
| `boat.cpp`, `spruce.cpp`, `rounded_block.cpp`, `geometry.hpp` | meshes |
| `lake_shot.cpp` | command line: one picture, median GPU and frame time |

```sh
python3 tools/lake/prepare.py <valley folder> <data>
build/lake_shot <data> still.png --size 1920x1080 --samples 16
build/lake_shot <data> f230.png --view flight --time 9.5833 --size 2580x1080 --effects "quality=ultra"
build/lake_shot <data> - --size 1920x1080 --frames 60 --effects "quality=medium"
```

The data (70 MB) is not in the repository. Built by `build.sh` and `build_win.sh`;
the checks are in `tests/test_landscape.cpp` and `tests/test_glow.cpp`.
