# tools/effects

Particle shaders ready to be taken into a project (docs/EFFECTS.md). A build script calls
`ProjectBuilder.dust_cloud(name)`; by hand, copy the file to `assets/shaders/`.

- `dust_cloud.glsl`: lit billows of dust for collapses and digs.

Test: `tests/agent_destruction.py`.
