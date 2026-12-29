# tools/release

The one way a version leaves this repository: package, GitHub release, editor
update. Guide and rollback: `docs/RELEASING.md`.

- `release.sh` - a developer's entry point; pushes the tags CI reacts to.
- `build_windows.sh` - the Windows programs (CI job `windows`, `.github/workflows/ci.yml`).
- `package.py` - zip, editor, `version.json`, `SHA256SUMS`, notes.
- `webhost_sync.sh` - runs on the download host, mirrors the latest release.
- `ready.sh` - puts the tree with its built `dai` into `/root/projects/dai-ready`, where films and other
  chats use it without building. Run it after every merge to `main`, in the tree that was tested.
- Test: `tests/test_release.py` (part of `tools/run_tests.sh`).
