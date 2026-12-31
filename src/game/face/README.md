# Faces in a scene

The `face.*` fields of a node (include/dai_node_fields.h) on a model with morph targets.
`game_poses.cpp` asks `pose_faces()` who has one and `play_face()` for pose and weights.
`gaze_track.*` notes tick by tick what each face looked at, the input for that turn.
What a face does is in `src/face`; docs: docs/PEOPLE.md; tests: tests/test_face.cpp, tests/agent_people.py.
