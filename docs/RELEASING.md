# Releasing

One path for the version number, the Windows package, the GitHub release and
the editor's self update. Tools: `tools/release/`.

## Version

`include/dai_version.h` is the only place. Scheme `YYYY.MM.DD-n` (UTC date,
n-th release of that day). `dai --version`, the command `version` (also over
MCP), the editor's About panel and the Windows file properties show it.

## Steps

1. Raise `include/dai_version.h`, add `## <version>` to `CHANGELOG.md`, merge to
   `main` with a green CI.
2. `tools/release/release.sh candidate` - pushes tag `v<version>`. CI tests,
   builds Windows, packages and creates a GitHub **pre-release**.
3. Try exactly those files on a Windows machine: start the editor with a scene,
   `dai.exe render.shot`, update an old editor (below). Until step 4 the live
   server still offers the previous build, so a candidate editor would swap
   itself back to it: first put `<editor>.version` next to it, holding the live
   `sha256`.
4. `tools/release/release.sh publish` - pushes tag `publish-v<version>`; the
   pre-release becomes the latest release.
5. Within 5 minutes the download host serves it and installed editors update at
   their next start. Check:
   `curl -s https://daidalos.fleitec.com/api/version.json` against
   `curl -s https://daidalos.fleitec.com/download/DaidalosEditor.exe | sha256sum`.

## How the editor updates

It reads `https://daidalos.fleitec.com/api/version.json` at start-up and
compares the **sha256** of the build it offers with its own; the version number
is for people. A different hash is downloaded, verified and swapped in. So
serving an older file again also brings installed editors back to it.

## Trying an update without the live server

The editor has the manifest address built in. In a test folder, patch a *copy*
of an old editor to a local address of the same or shorter length
(`http://127.0.0.1:8123/api/version.json`, padded with zero bytes), serve
`version.json` and `download/DaidalosEditor.exe` there, and start the copy.
`<editor>.exe.update.log` records what happened.

## Rollback

On the download host:

```sh
/usr/local/bin/daidalos-sync.sh rollback 2026.08.26-6   # serve it, stop following releases
/usr/local/bin/daidalos-sync.sh resume                  # follow releases again
```

Every version that was served is kept as
`download/DaidalosEditor-<version>.exe` with `api/version-<version>.json`.
`2026.08.26-6`, the last build of the old path, has sha256
`759c33015a3116c2ca432ce1f42ec0b14c3be9252a9b87b6ebd7b7da063498dc`.

## Download host (once)

`tools/release/webhost_sync.sh` is installed as
`/usr/local/bin/daidalos-sync.sh`; `/etc/cron.d/daidalos-sync` runs it every
5 minutes and appends to `/var/log/daidalos-sync.log`. Install it again after
changing the script.
