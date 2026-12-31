# src/agent/export

What `export target=web` writes besides copying the built player.

- `web_export.*`: player, `game.dpk`, textures. Called by `../commands/cmd_export.cpp`.
- `texture_pack.*`: starts the native runtime once to fill a texture cache with every material and model, packs it with a manifest.
- `picture_swap.*`: replaces a source picture in `game.dpk` by a reference into the pack.

Gates: `tools/web/check_player.py`, `tools/web/check_drive.py` (both export through this).
