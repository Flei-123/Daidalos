# examples/tentacle_pit

`kit.tentacle` to look at: the middle arm reaches for a drifting orb, winds round
a post, lets go and draws back; seven more idle around it.

`./build.py` writes `project/` (not in git), `pit.film` films it:
`dai film.render project=examples/tentacle_pit/project film=pit.film out=pit.mp4`
after copying `pit.film` into `project/`. Test of the behaviour:
`tests/agent_tentacle.py`.
