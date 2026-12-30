# Enhanced features
What this launcher does for games beyond its [home screen](/docs/DsMenu.md), kept from Pico Launcher Enhanced.

## DSi-only games on a DS
On a DS or DS Lite, a game made for the DSi only cannot run: the console never enters DSi mode, and launching it ends in a white screen. The launcher now checks the game's own header when you press A and, if the game is DSi-only, stays where it is and says `Needs a DSi or 3DS` at the bottom of the screen. DSiWare titles count as DSi-only too. Homebrew is left alone: many homebrew apps say DSi only in their header and still run on a DS. On a DSi or 3DS nothing changes.

## Launch tracking and play time
Every launch is recorded automatically, unless you switch that off (see below).

Play time is measured by the game itself, and only with the optional Pico Loader Enhanced: it counts the frames a DS game runs, and the launcher adds them up in the [game data](GameData.md) when you leave the game with the in-game exit. It isn't shown. Because of how it is counted:
- Time with the console asleep is not counted. A game that keeps running with the lid closed keeps counting.
- A session that ends by switching the console off adds nothing, and neither do games without the in-game exit, homebrew, GBA games through an emulator or the official Pico Loader.
- Play time from earlier versions, which timed a session until the next launcher boot, stays in the game data.

If you would rather the launcher kept no record of your launches, set `"launchTracking": false` in `settings.json` (see [Usage.md](/docs/Usage.md#settings)). Launching a game then writes nothing to the game data: no launch count, no play time, no last played date. What is still written is which save a game with extra saves was started on, when it changes, so the game starts on it next time, and a new save clears the name and date a deleted save left in its slot. (The launcher still remembers the last game you launched, as it always did, so it can highlight it on the next boot.) What was recorded before stays, and favorites and completed marks keep working.

## Save slots
A DS game can have up to nine extra saves, `<game name>.sav1` to `<game name>.sav9`, the names TWiLight Menu++ gives them. See [Saves](/docs/DsMenu.md#saves) for how to use them. A new save takes the lowest free number. When the folder and file name are long enough that `<game name>.sav3` next to the game would pass about 250 bytes (a Japanese character takes 3), the game doesn't start on it; a shorter file or folder name fixes it. The main save is not affected.

## In-game exit keys
With the optional Pico Loader Enhanced, holding L + R + Right + Select for a moment in a DS game goes back to the launcher. Other keys can be set with `exitCombo` in `settings.json` (see [Usage.md](/docs/Usage.md#settings)), for example `"exitCombo": "L+R+Start+Down"`. The names are L, R, Start, Select, Up, Down, Left and Right, joined by `+` in any order.

The combo needs at least three keys, with Start or Select among them. Left with Right and Up with Down can't be held together on the d-pad, and L + R + Start + Select resets many games before the exit is held long enough, so those are not taken, and neither are A, B, X and Y. A combo the loader doesn't take, or a name it doesn't know, gives L + R + Right + Select. Holding the combo for about three quarters of a second leaves the game and loses what wasn't saved, so pick keys the game doesn't keep held. It needs a Pico Loader Enhanced newer than v1.0.1.

## Data storage
Favorites, completed marks, launch counts, play time and each game's save slot and language are all stored in a single file, `/_pico/gamedata.json`, written by the launcher itself. Saves are atomic, and if the file ever fails to parse the launcher refuses to overwrite it rather than starting over. Deleting the file resets all of it.

**Each entry belongs to one ROM file, identified by its file name.** That single rule explains most surprises:

| What you see | Why |
|---|---|
| A game lost its heart and its play time | The file was renamed outside the launcher. The launcher sees a different file, so it starts over. The old entry stays in the file, unused |
| The same game in two folders has separate favorites | They are two files. Marking one does not mark the other |
| A ROM hack does not inherit the base game's marks | Same reason: different files, even though they share an internal game code |
| Two copies with the *same* file name share one entry | The name is the identity, so same name means same entry. Deleting one through the launcher removes the entry both were using |
| A game with a long file name lost its heart and its play time | An older launcher ran on the card. Versions up to v1.11.0 cannot store a file name longer than 96 bytes, and what a newer version stored for that game is gone the first time they save |

The file format is documented in [GameData.md](GameData.md) for anyone writing external tools.
