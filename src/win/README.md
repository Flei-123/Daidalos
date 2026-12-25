# src/win

Windows-only build resources.

- `version.rc` puts `include/dai_version.h` into the file properties of every
  shipped exe. `build_win.sh` compiles it to `build-win/version.o`; it and
  `tools/build_runtime.sh windows` link that object.
- Checked by `tests/test_release.py`.
