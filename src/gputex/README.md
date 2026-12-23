# gputex

Textures in the GPU's own formats. No renderer and no Vulkan in here.

| File | Job |
|---|---|
| `texture_data` | a format and its mip levels |
| `mips` | RGBA8 to a full chain; colours averaged as light, normals as directions |
| `blocks.hpp`, `block_bc7`, `block_bc5` | encoders for one 4 x 4 block |
| `compress` | a whole chain, on every core |
| `ktx2` | the file format, read and written |
| `cache` | compressed textures on disk, named by a hash of their source |

Caller: `src/rhi_vulkan_texture_load.cpp`, which picks the format from
`dai_texture_use` and what the GPU can read.

BC7 for colour and occlusion/roughness/metallic, BC5 (x and y) for normals: one
byte per pixel instead of four. A change to an encoder or to the mips has to
raise `ENCODER_VERSION`, or old files stay in use.

Tests: `tests/test_gputex.cpp` (blocks against a reader of their own, KTX2,
cache), `tests/test_texture_memory.cpp` (memory and pictures on a device).
