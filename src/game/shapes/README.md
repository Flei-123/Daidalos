# Shapes the engine makes

`mesh_data` collects triangles and uploads them. `worn_meshes` keeps what a node
wears of them and hands it to the renderer.

Callers: `../lights/`, `../dirt/`. Tests: `tests/agent_scene_kit.py`.
