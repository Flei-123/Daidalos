# tools/rig_probe

`model.rig` and `walk` on foreign CC0 models: downloads what `models.json` lists
(licence and page per entry), removes any skeleton, rigs, walks,
prints foot slide and torn edges and renders side and front strips.

    tools/rig_probe/probe.py WORKDIR

Needs `build/dai`, numpy and the net. The files stay in WORKDIR, never in git.
The same measure guards the tests: `tests/glb_skinning.py`.
