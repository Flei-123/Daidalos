#!/usr/bin/env python3
"""The release path: one version number, a package whose manifest matches its
bytes, and the download host script (run against file:// releases). Also red
when one of the replaced publishing scripts comes back.

    python3 tests/test_release.py          prints "N passed, M failed"
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools", "release"))
import package  # noqa: E402

SYNC = os.path.join(ROOT, "tools", "release", "webhost_sync.sh")
REPLACED = ["tools/deploy_editor.sh", "tools/dai_publish.py"]

passed = failed = 0


def check(ok, what):
    global passed, failed
    if ok:
        passed += 1
    else:
        failed += 1
        print("  FAIL %s" % what)


def read(path, mode="r"):
    with open(path, mode) as f:
        return f.read()


def version_checks():
    header = read(os.path.join(ROOT, "include", "dai_version.h"))
    text = package.version()
    commas = re.search(r"#define DAI_VERSION_COMMAS\s+([\d,]+)", header).group(1)
    check(re.fullmatch(r"\d{4}\.\d\d\.\d\d-\d+", text), "version is date-count: " + text)
    check([int(n) for n in commas.split(",")] == [int(n) for n in re.split(r"[.-]", text)],
          "both lines of dai_version.h name one number: %s / %s" % (text, commas))
    check(package.release_notes(text), "CHANGELOG.md has notes for this version")
    for path in REPLACED:
        check(not os.path.exists(os.path.join(ROOT, path)), "replaced by tools/release: " + path)


def fake_build(folder, editor_bytes):
    os.makedirs(folder, exist_ok=True)
    for name in package.PROGRAMS.values():
        with open(os.path.join(folder, name), "wb") as f:
            f.write(editor_bytes if name == "editor_demo.exe" else name.encode())


def package_checks(tmp):
    build, out = os.path.join(tmp, "build"), os.path.join(tmp, "dist")
    fake_build(build, b"MZ new editor")
    # quickjs is fetched, not committed; a tree without it cannot be packaged.
    if not os.path.isfile(os.path.join(ROOT, "extern", "quickjs", "LICENSE")):
        print("  note: extern/quickjs missing, package checks skipped")
        return None
    package.package(build, out)
    manifest = json.loads(read(os.path.join(out, "version.json")))
    editor = read(os.path.join(out, package.EDITOR), "rb")
    check(manifest["sha256"] == hashlib.sha256(editor).hexdigest() and manifest["size"] == len(editor),
          "version.json matches the editor")
    check(manifest["version"] == package.version() and manifest["url"] == package.EDITOR_URL,
          "version.json names version and download address: %s" % manifest)
    for line in read(os.path.join(out, "SHA256SUMS")).splitlines():
        digest, name = line.split("  ")
        check(digest == package.sha256(os.path.join(out, name)), "checksum of " + name)
    with zipfile.ZipFile(os.path.join(out, "daidalos-%s-windows-x64.zip" % package.version())) as z:
        names = {n.split("/", 1)[1] for n in z.namelist()}
    wanted = set(package.PROGRAMS) | {"LICENSE", "NOTICE", "THIRD_PARTY.md", "CHANGELOG.md",
                                      "docs/MIGRATING.md", "BUILD_INFO.txt"}
    check(wanted <= names, "the zip holds %s" % sorted(wanted - names))
    return out


def sync(web, release, *args):
    env = dict(os.environ, DAI_WEB_ROOT=web, DAI_RELEASE_URL="file://" + release)
    return subprocess.run(["bash", SYNC] + list(args), env=env, capture_output=True, text=True, timeout=60)


def host_checks(tmp, release):
    web = os.path.join(tmp, "web")
    for folder in ("download", "api"):
        os.makedirs(os.path.join(web, folder))
    exe = os.path.join(web, "download", package.EDITOR)
    manifest = os.path.join(web, "api", "version.json")
    old = b"MZ old editor"
    with open(exe, "wb") as f:
        f.write(old)
    with open(manifest, "w") as f:
        json.dump({"version": "2026.08.26-6", "sha256": hashlib.sha256(old).hexdigest()}, f)

    check(sync(web, os.path.join(tmp, "no-release")).returncode == 0 and read(exe, "rb") == old,
          "no published release: the served editor stays")
    broken = os.path.join(tmp, "broken")
    os.makedirs(broken)
    with open(os.path.join(broken, "version.json"), "w") as f:
        f.write(read(os.path.join(release, "version.json")))
    with open(os.path.join(broken, package.EDITOR), "wb") as f:
        f.write(b"MZ truncated")
    check(sync(web, broken).returncode != 0 and read(exe, "rb") == old,
          "a download that does not match its manifest is not served")

    run = sync(web, release)
    check(run.returncode == 0 and read(exe, "rb") == b"MZ new editor", "a new release is served: " + run.stderr)
    check(read(manifest) == read(os.path.join(release, "version.json")), "with the release's manifest")

    run = sync(web, release, "rollback", "2026.08.26-6")
    check(run.returncode == 0 and read(exe, "rb") == old, "rollback serves the kept editor: " + run.stderr)
    check(json.loads(read(manifest))["version"] == "2026.08.26-6", "and its manifest")
    check(sync(web, release).returncode == 0 and read(exe, "rb") == old, "a rollback holds")
    check(sync(web, release, "resume").returncode == 0 and read(exe, "rb") == b"MZ new editor",
          "resume follows the releases again")
    check(sync(web, release, "rollback", "1999.01.01-1").returncode != 0, "an unknown version is refused")


def main():
    version_checks()
    with tempfile.TemporaryDirectory(prefix="dai-release-") as tmp:
        release = package_checks(tmp)
        if release:
            host_checks(tmp, release)
    print("%d passed, %d failed" % (passed, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
