# src/webgpu

What the browser build of the renderer needs on top of WebGPU. Not there yet: the Vulkan subset
that `src/rhi_vulkan*` will run on. `shader_bindings.hpp` is the numbering shared with
`tools/web/shaders`. Gate of the shaders: `tools/web/check_shaders.py`.
