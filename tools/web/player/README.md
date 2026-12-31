# tools/web/player

The page of an exported web game, copied into `build/web/player/` by `tools/web/build_player.sh`
next to the runtime; `dai export target=web` puts that folder around a game.

- `player.js`: entry; requirements, game files, saves, fullscreen, then the runtime.
- `requirements.js`: what a browser must offer, else a message instead of a black picture.
- `game_files.js`: `game.dpk` and `textures.pack`, cached under the export's version.
- `i18n/texts.js`: the player's texts (German, English).
- `gate.js`: only with `?report=`, for `check_player.py` and `check_drive.py`.
