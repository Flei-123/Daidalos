#!/usr/bin/env python3
"""Turns a finished Windows build into the files of one release.

    python3 tools/release/package.py --out dist [--build build-win]
    python3 tools/release/package.py --print-version
    python3 tools/release/package.py --check          # version and changelog only

dist/ then holds exactly what the GitHub release carries: the Windows zip, the
editor alone, the update manifest (version.json, the shape include/dai_update.h
reads), SHA256SUMS and notes.md (this version's section of CHANGELOG.md).
"""
import argparse
import datetime
import glob
import hashlib
import json
import os
import re
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

EDITOR = "DaidalosEditor.exe"
# The download host serves the editor here; relative, so the manifest works on any mirror.
EDITOR_URL = "/download/" + EDITOR

# name in the package -> name in the build folder
PROGRAMS = {
    EDITOR: "editor_demo.exe",
    "dai.exe": "dai.exe",
    "dai_pack.exe": "dai_pack.exe",
    "daidalos_runtime.exe": "daidalos_runtime.exe",
}
# Globs below the repository, kept under the same path in the package. Shaders
# are not listed: every program carries them inside.
DOCUMENTS = [
    "LICENSE", "NOTICE", "THIRD_PARTY.md", "CHANGELOG.md", "README.md",
    "docs/*.md", "api/*", "projects/ExportDemo/**",
]
# Licence texts of code compiled into the programs -> name in the package.
LICENCES = {
    "extern/quickjs/LICENSE": "licences/quickjs-ng.txt",
    "thirdparty/meshoptimizer/LICENSE.md": "licences/meshoptimizer.txt",
    "thirdparty/xatlas/LICENSE": "licences/xatlas.txt",
    "thirdparty/ltc/LICENSE": "licences/ltc-tables.txt",
}
SIBLINGS = ["talos", "aulos", "mnemosyne"]


def version():
    with open(os.path.join(ROOT, "include", "dai_version.h"), encoding="utf-8") as f:
        return re.search(r'#define DAI_VERSION\s+"([^"]+)"', f.read()).group(1)


def release_notes(number):
    with open(os.path.join(ROOT, "CHANGELOG.md"), encoding="utf-8") as f:
        sections = re.split(r"(?m)^## ", f.read())[1:]
    for section in sections:
        heading, _, body = section.partition("\n")
        if heading.split()[0] == number and body.strip():
            return body.strip() + "\n"
    raise SystemExit("package: CHANGELOG.md has no section '## %s'" % number)


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 16), b""):
            digest.update(block)
    return digest.hexdigest()


def commit_of(folder):
    run = subprocess.run(["git", "-C", folder, "rev-parse", "HEAD"], capture_output=True, text=True)
    return run.stdout.strip() if run.returncode == 0 else "unknown"


def build_info(number):
    lines = ["version " + number, "daidalos " + commit_of(ROOT)]
    for name in SIBLINGS:
        folder = os.environ.get(name.upper(), os.path.join(ROOT, "..", name))
        lines.append("%s %s" % (name, commit_of(folder)))
    return "\n".join(lines) + "\n"


def package_files(build):
    files = {name: os.path.join(build, source) for name, source in PROGRAMS.items()}
    for pattern in DOCUMENTS:
        found = [p for p in glob.glob(os.path.join(ROOT, pattern), recursive=True) if os.path.isfile(p)]
        if not found:
            raise SystemExit("package: nothing matches " + pattern)
        files.update({os.path.relpath(p, ROOT).replace(os.sep, "/"): p for p in found})
    files.update({name: os.path.join(ROOT, source) for source, name in LICENCES.items()})
    missing = sorted(p for p in files.values() if not os.path.isfile(p))
    if missing:
        raise SystemExit("package: missing " + ", ".join(missing))
    return files


def write_text(path, text):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def package(build, out):
    number = version()
    notes = release_notes(number)
    files = package_files(build)
    os.makedirs(out, exist_ok=True)

    folder = "daidalos-%s" % number
    archive = os.path.join(out, folder + "-windows-x64.zip")
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, source in sorted(files.items()):
            z.write(source, folder + "/" + name)
        z.writestr(folder + "/BUILD_INFO.txt", build_info(number))

    editor = os.path.join(out, EDITOR)
    with open(files[EDITOR], "rb") as source, open(editor, "wb") as target:
        target.write(source.read())

    manifest = os.path.join(out, "version.json")
    now = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    write_text(manifest, json.dumps({"version": number, "sha256": sha256(editor),
                                     "size": os.path.getsize(editor), "updated": now,
                                     "url": EDITOR_URL}) + "\n")

    write_text(os.path.join(out, "SHA256SUMS"), "".join(
        "%s  %s\n" % (sha256(p), os.path.basename(p)) for p in (archive, editor, manifest)))
    write_text(os.path.join(out, "notes.md"), notes)
    print("package: %s, %d files, editor sha256 %s" % (archive, len(files) + 1, sha256(editor)))


def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    args.add_argument("--build", default=os.path.join(ROOT, "build-win"))
    args.add_argument("--out", default=os.path.join(ROOT, "dist"))
    args.add_argument("--print-version", action="store_true")
    args.add_argument("--check", action="store_true")
    options = args.parse_args()
    if options.print_version:
        print(version())
    elif options.check:
        release_notes(version())
    else:
        package(options.build, options.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
