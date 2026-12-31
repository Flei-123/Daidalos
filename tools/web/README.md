# tools/web

Everything that brings the engine into a browser.

- `get_shader_tools.sh`: fetches naga and SPIRV-Tools once.
- `shaders/to_wgsl.py`: SPIR-V of the engine's shaders to WGSL, at build time.
- `serve.py`: static server that also takes reports from a page.
- `browser.py`: opens a page in a windowless browser and waits for its report.
- `build_renderer.sh`: the unchanged renderer on `src/webgpu/` with a program that draws, as wasm.
- `check_scene.py`: gate, the picture of `tests/web_scene.cpp` in the browser against the native one
  (needs a real graphics card, taken through `bin/heavy --anywhere --gpu`).
- `scene/page.html`: runs such a program and posts its picture and log back.
- `run_programs.py`: builds such programs, sends them to a card and collects their logs.
- `check_renderer_tests.py`: gate, the engine's own render tests (`tests/test_*.cpp`) in the browser.
- `build_player.sh`: the web player (`player/` plus the runtime) that `dai export target=web` uses.
- `exported_page.py`: what the two page gates share.
- `check_drive.py`: gate, the exported game accelerates, steers and brakes like the native one.
- `check_player.py`: gate, that page starts, keeps running and reports frame times, sound and saves.
