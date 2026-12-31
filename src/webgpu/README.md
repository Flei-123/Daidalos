# src/webgpu

The part of Vulkan the renderer (`src/rhi_vulkan*`) uses, on WebGPU. Only the browser build
compiles it (group `webgpu` of `tools/sources.txt`, `tools/web/build_renderer.sh`); the renderer
itself has no browser branch.

| file | job |
|---|---|
| `context.*` | the one WebGPU device, waiting for its answers (JSPI) |
| `vk_device.cpp`, `formats.*` | what the device offers |
| `vk_memory.cpp`, `vk_image.cpp` | buffers (host memory is a shadow in the wasm heap), images, samplers |
| `vk_descriptors.cpp`, `bind_groups.cpp` | descriptor sets, turned into bind groups at a draw |
| `reflect.*`, `vk_pipeline.cpp` | pipeline layouts read from the WGSL, which is embedded under the `.spv` names |
| `vk_commands.cpp`, `vk_draw.cpp`, `passes.cpp` | recording; blits, clears and depth resolves as small passes |
| `vk_sync.cpp` | submit (hands over what the CPU wrote), readbacks behind fences |
| `queries.cpp` | pass timestamps; occlusion queries answer "seen" |
| `vk_swapchain.cpp`, `surface.hpp` | a canvas as swapchain, for `src/rhi_vulkan_window_web.cpp` |
| `shader_bindings.hpp` | the numbering shared with `tools/web/shaders` |

Not there: ray tracing, occlusion queries (everything counts as seen), a stand-in for browsers without dual source blending.

Gates: `tools/web/check_shaders.py` (shaders), `tools/web/check_scene.py` (a picture, against the
native renderer).
