# src/motion/lips

A recording (wav) becomes 15 visemes and `jawOpen` at 30/s.

- With the text, Aulos speaks it to get the sounds (`read_aloud.cpp`), `align.cpp` moves their times onto the recording.
- Without it, `visemes.cpp` guesses open and narrow mouths from loudness and hiss.
- Callers: `cmd_motion_lips.cpp` (`motion.lips`), `src/film/speech.cpp` (`say ... by=`). Tests: `tests/test_motion.cpp`, `tests/agent_film_speech.py`.
