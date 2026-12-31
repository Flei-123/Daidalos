# gputex

Textures in the GPU's own formats. No renderer and no Vulkan in here.

| File | Job |
|---|---|
| `texture_data` | a format and its mip levels |
| `mips` | RGBA8 to a full chain; colours averaged as light, normals as directions, cut out leaves keep their coverage |
| `blocks.hpp`, `block_bc7`, `block_bc5` | encoders for one 4 x 4 block |
| `bc7_ramp`, `bc7_partition` | what BC7 spends its time on: the two ends of a ramp, and which pixels share one |
| `block_loops.hpp` | loops over the 16 pixels the compiler turns into vector code |
| `decode_bc7`, `decode_bc5` | and back; BC7 in all eight modes, for files of other tools |
| `compress` | a whole chain, on every core, and back |
| `prepare` | picture file to the texture the GPU gets: decode, mips, compress, cache; any thread; `keep_file` only sees to it that the cache has it |
| `ahead` | announced pictures prepared on worker threads, several at once, held within a budget |
| `picture` | any picture file (PNG, JPEG, KTX2) as RGBA8 |
| `reference` | a short file that stands for a cached texture; web exports ship it instead of the source picture |
| `ktx2` | the file format, read and written |
| `cache` | compressed textures on disk, named by a hash of their source; trimmed past 2 GB, never what was used in the last week |

Long loads: a loader announces its pictures (`dai_render_texture_announce`) before the first one
is loaded; the load then only uploads, and runs `dai_render_loading_hook` while it waits.

Callers: `src/game/texture_ahead.cpp`, ahead of a scene; `src/rhi_vulkan_texture_load.cpp`, which picks the format from
`dai_texture_use` and what the GPU can read; `src/daitex/graph.cpp` for pictures.

BC7 for colour and occlusion/roughness/metallic, BC5 (x and y) for normals: one
byte per pixel instead of four. A change to an encoder or to the mips has to
raise `ENCODER_VERSION`, or old files stay in use.

Tests: `tests/agent_loading.py` (first load of the runtime), `tests/test_gputex.cpp` (blocks, KTX2,
pictures, cache, ahead), `tests/test_texture_memory.cpp` (memory and pictures on a device).
