# src/motion/lips

A recording (wav) becomes 15 visemes and `jawOpen` at 30/s.

- With the text, Aulos speaks it to get the sounds, `align.cpp` moves their times onto the recording.
- Without it, `visemes.cpp` guesses open and narrow mouths from loudness and hiss.
- Caller: `cmd_motion_lips.cpp` (`motion.lips`). Test: `tests/test_motion.cpp`.
