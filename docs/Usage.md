# Usage
How to use the home screen is on [its own page](/docs/DsMenu.md).

## Settings
Settings are stored on your SD card in `/_pico/settings.json`. They can be edited with any text editor.

If you go back to the official Pico Launcher for a while, it rewrites `settings.json` with only the settings it knows, so `dsMenu`, `saveLocation`, `launchTracking`, `backlightLevel` and `exitCombo` are back to their defaults when you return. Favorites, completed marks and play stats in `gamedata.json` are kept. If you use `"saveLocation": "saves"`, set it again before launching a game, or the game won't find its save in the `saves` folder. The official launcher doesn't know that folder either, so games started from it use the save next to the game.

The following settings are available:
- `saveLocation` - Where the save file of a DS game is kept: `rom` (the default) puts it next to the game as `<game name>.sav`; `saves` puts it in a `saves` folder inside the game's folder, the layout TWiLight Menu++ uses, so both launchers can share one card. It applies to DS games only: homebrew and DSiWare keep their saves where they are, and games launched through an emulator keep the emulator's own save location. The first time a game is launched with `saves`, a save still next to it is moved into the folder (moved, not copied; nothing is deleted). If the folder already has a save for that game, that one is used and the one next to the game is left alone. Switching back to `rom` does not move saves back: a game whose save is in the folder starts fresh until you move `saves/<game name>.sav` next to it again. While `saves` is on, folders named `saves` are left out of the list.
- `launchTracking` - When `false`, the launcher stops keeping track of launches: no launch count, no play time and no last played date are written from then on. What was recorded before stays as it is. Favorites and completed marks keep working. `true` by default.
- `dsMenu` - The settings of the home screen that looks like the DS menu, see [DsMenu.md](/docs/DsMenu.md#settings).
- `exitCombo`: The keys held in a DS game to go back to the launcher with Pico Loader Enhanced, like `"L+R+Start+Down"`. Without it they are L + R + Right + Select. See [Enhanced.md](/docs/Enhanced.md#in-game-exit-keys) for the keys it takes.
- `lastUsedFilePath` - Specifies the path of the most recently launched homebrew or game, such that it can be selected the next time Pico Launcher is started. It is automatically updated by Pico Launcher.
- `backlightLevel` - The brightness of a DS Lite, `0` to `3`. The button on the home screen sets it.
- `fileAssociations` - See [FileAssociations.md](/docs/FileAssociations.md) for information about how to use this setting.
- `language`, `theme`, `romBrowserLayout`, `romBrowserSortMode`, `romBrowserHideEmptyFolders` - For the browser of the official Pico Launcher and of Enhanced. This launcher keeps them for when you go back, but doesn't use them.
