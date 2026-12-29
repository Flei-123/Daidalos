# Faces and bearing

What a figure with a face does, without a game around it: `play()` takes a clip and an
`Order` (channels, expression, gaze) and gives joints and shape weights back.

- `expressions`: "happy", "tired", ... as sums of the channels in include/dai_face.h
- `life`: blinking, breathing, wandering eyes, from a seed and the time alone
- `bearing`: turns chest, neck, head and eyes; a change of the look takes time (eyes first,
  then the head), computed from the past targets so one picture alone comes out the same

Callers: src/game/face, src/agent (`human.sheet`). Tests: tests/test_face.cpp.
