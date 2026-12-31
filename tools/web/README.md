# tools/web

Everything that brings the engine into a browser.

- `get_shader_tools.sh`: fetches naga and SPIRV-Tools once.
- `shaders/to_wgsl.py`: SPIR-V of the engine's shaders to WGSL, at build time.
- `serve.py`: static server that also takes reports from a page.
- `browser.py`: opens a page in a windowless browser and waits for its report.
