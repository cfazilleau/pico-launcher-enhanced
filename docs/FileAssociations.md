# File Associations
Pico Launcher supports custom file associations for file extensions other than `.nds`.
By setting up a file association, files with the specified extension will be opened using the specified DS application.
The file path is passed via argv.

## How to setup file associations
1. Open `/_pico/settings.json`.
2. If not present yet, add a `fileAssociations` key.
3. For each file association add a key inside the `fileAssociations` key. For example:
    ```json
    "fileAssociations": {
      "xyz": {
        "appPath": "/path/to/xyz/app.nds"
      },
      "gba": {
        "appPath": "/myGbaApp.nds"
      }
    }
    ```
    With this setup `.xyz` files will be opened by `/path/to/xyz/app.nds` and `.gba` files will be opened by `/myGbaApp.nds`.

## Files opened through a file association are games

A file opened through a file association counts as a game, like a DS game: it is in the list, and can be renamed, moved, deleted and marked. When it is deleted, its save stays: an emulator may name its save its own way, and a `.sav` with the same name may belong to a DS game in the same folder. `.gba` and `.agb` files are the exception: deleting one also deletes its `.sav`, as for a DS game.

These extensions are not games, so they are left out of the list, also with an association: `txt`, `bmp`, `png`, `jpg`, `jpeg`, `gif`, `dpg`, `avi`, `mp3`, `ogg`, `wav`, `mod`, `xm`, `mid` and `nsf`.
