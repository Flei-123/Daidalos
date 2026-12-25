# assetlib

Free assets from the net into a project. Use and rules: `docs/ASSET_LIBRARY.md`.

| File | Job |
|---|---|
| `source` | what a source is, and the list of them |
| `source_polyhaven.cpp`, `source_ambientcg.cpp` | one library each: search and download |
| `answer.hpp` | reading a source's JSON, refusing links that lead elsewhere |
| `surface` | pictures to engine maps: packing, measuring the relief |
| `model_read` | a glTF as triangles in metres, a collection taken apart |
| `model_material` | its materials; opacity pictures become alpha |
| `model` | triangle budget, levels of detail, one `.glb` per piece |
| `licences` | `assets/library/licences.json` |
| `install` | download, files, licence, in that order |

A new source: its file with one `Source`, one line in `source.cpp`. Read the
licence on the source's own page first and link that page.

Caller: `src/agent/commands/cmd_asset.cpp`. No renderer, no editor; built into
`build/libdaidalos_model.a` (`tools/build_model_lib.sh`).

Tests: `tests/test_assetlib.cpp`, `tests/test_assetlib_models.cpp`, which bring their own net. Nothing in the test
run downloads anything.
