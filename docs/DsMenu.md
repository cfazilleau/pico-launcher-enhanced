# The DS menu
The launcher starts with a home screen that looks and moves like the menu of a DS Lite. It follows the language, the name and the color in the console's settings, and all three can be [chosen in the launcher](#language-name-and-color) instead.

## The home screen
The top screen has the status bar, the clock and the calendar. The touch screen is one long page that scrolls and fades out at the bottom, and at the top once it has scrolled:

- The three buttons: brightness (DS Lite only), the DS button in the middle, and the settings. They scroll away with the page.
- The game you started last, in the place of the DS card. A starts it again. It can be hidden.
- PictoChat and DS Download Play. They can go to the end of the list or be hidden.
- Every game on the card, in one list or by folder. Accents don't matter for the order.

| Input | Action |
|---|---|
| Up / Down | Move the selector |
| A | Start the game on the save it was last played with, or open the folder |
| Right | Slide to the saves of the game, or open the folder |
| Left | Out of the folder |
| B | Out of the folder, or back to the top |
| X | Cheats of the save the game was last played with |
| Y | File menu |
| L / R | Previous or next initial |
| START | Settings |

On the touch screen, a first tap selects and a second one opens. Drag up and down to scroll, also in the settings, the cheats and the list of folders, drag to the left on a game for its saves or on a folder to open it, and drag to the right to leave the folder.

With folders on, a folder slides in from the right and out again, and the list shows one folder at a time, below the last game and the two tiles. The launcher starts in the folder that was open last.

The list is kept in `/_pico/dsmenu.idx`, so it is there right away when the launcher starts. The card is read again each time, and the list follows when something changed. The file can be deleted at any time.

## PictoChat, DS Download Play and the DS button
These are part of the console's own menu. The DS button restarts the console into that menu, without turning it off, and the two tiles go straight to PictoChat or DS Download Play, without the menu and the health warning. Nothing of the menu is in the launcher: it reads the menu's code from the console, checks it, and starts it the way the console does when it is turned on. For the two tiles it changes that copy in memory, so that the app opens in place of the menu; the console itself is never written to. The menu then sees no DS card, so to come back to the launcher, turn the console off and on.

When the launcher doesn't recognize the menu's version, the tiles open the menu instead.

When that code can't be read or doesn't pass the check, and on a DSi or 3DS, the launcher offers to turn the console off instead.

With dumps of PictoChat and DS Download Play from your own DSi or 3DS, saved as `/_pico/pictochat.nds` and `/_pico/dlplay.nds`, the tiles start those instead. They are not part of the launcher and can't be shared here.

## Saves
Right on a DS game slides to its saves: the main save, the [extra saves](/docs/Enhanced.md#save-slots) with their names and dates, and a new save. A starts the game on the one that is selected. Left or B goes back.

Y on a save opens a menu for that save only, to rename it, delete it, or mark it as a favorite or completed. The game and its other saves stay as they are.

- A name is only shown in the launcher: the file keeps its own, which the loader needs. An empty name brings back the first one.
- The marks of the main save are those of the game: set on one, they show on both. Every extra save has its own.
- After its save is deleted, the main save stays in the list to start on, and keeps its marks and cheats. A save that another game uses too, like `Game.nds` and `Game.dsi`, can't be deleted here.

A game starts on the save it was last played with. When that isn't the main save, its tile says so in place of the maker, like "Using save 1".

Meanwhile the top screen shows the icon, title and file name of the game below the clock, with its favorite and completed marks. It does so in the cheats and the file menu too.

## Cheats
X on a save opens its cheats: every save has its own, and its tile says how many are on. They are kept in `/_pico/cheats/`, in one file per game, and `usrcheat.dat` is only read. A save without a choice of its own uses the cheats that are on in `usrcheat.dat`, and a new save starts with none.

## File menu
Y on a game or folder in the list opens a menu to rename, move or delete a game or folder, to make a new folder, and to mark a game as a favorite or completed.

- The saves of a game go with it when it is renamed, moved or deleted: `.sav` and `.sav1` to `.sav9`, next to it and in a `saves` folder. When a game that runs in an emulator is deleted, its save stays.
- A game can't get a name, or move to a folder, where a save with that name already is. It would start on that save otherwise.
- Renaming also takes your own cover, icon and banner along, and favorites, play time, cheats and the names of saves are kept.
- Nothing is ever replaced: a name that is taken is turned down. When a rename or move fails half way, what was done is put back.
- Only empty folders can be deleted.
- The launcher and the `_pico` folder can't be changed.

The keyboard is the one of the console's own menu: A types, B erases, Y goes to the next page of keys, with accents, Japanese letters or signs, and START goes to Confirm. On the page with Japanese letters, the keys on the left choose hiragana or katakana, and change the letter that was typed last: か to が, は to ぱ or つ to っ, and back. There is no conversion to kanji. The page with small faces is left out. Signs that a file name can't have are turned down.

## Settings
The top screen says what the selected one does. They are kept in `/_pico/settings.json`, under `dsMenu`:

| Setting | Key | Values |
|---|---|---|
| Last game | `lastGame` | `true` (default), `false` to leave out its tile |
| PictoChat / Download | `apps` | `top` (default), `bottom`, `hidden` |
| Folders | `folders` | `false` for one list (default), `true` to browse folders |
| The open folder | `folder` | Its full path, or empty. Not in the menu |
| Hidden files | `hiddenFiles` | `false` (default), `true`. Hidden are files with the hidden attribute and names that start with `.` or `_` |
| Sort by | `sort` | `name` (default), `recent` |
| Sounds | `sounds` | `true` (default), `false` |
| Language | `language` | `console` (default), `ja`, `en`, `fr`, `de`, `it`, `es` |
| Keyboard | `keyboard` | `auto` (default), `qwerty`, `azerty`, `qwertz`, `kana` |
| Nickname | `nickname` | Up to 10 letters, or empty for the console's (default) |
| Color | `color` | `-1` for the console's (default), or `0` to `15` in the order of the console's settings: gray, brown, red, pink, orange, yellow, light green, green, dark green, sea green, light blue, blue, dark blue, dark purple, violet, magenta |
| Console message | `consoleMessage` | `true` (default), `false` to hide the text on the top screen that says why the [console's own pictures](#the-pictures-letters-and-sounds) aren't used |

### Language, name and color
They only count for this launcher. PictoChat, Download Play and the games still use what is in the console's settings, which are never changed.

- The languages are the six of a DS Lite. A console from China or Korea, with a language of its own, gets English. The names of the days, the order of dates and the titles of games follow the language too, as they do in the console's menu.
- The console has no setting for its keyboard: it is QWERTY in every language. "Automatic" here is AZERTY for French, QWERTZ for German, the page with Japanese letters for Japanese, and QWERTY for the others. The other pages of keys can be reached with every layout.
- To go back to the name of the console, erase the nickname and confirm.

The browser of Pico Launcher, with its themes, background music, statistics and filters, isn't part of this launcher.

## Info
Below the settings, "Info" opens a page with what helps to find out why something fails on a console. It fits on one screen, so a photo of it is enough for a report, and its lines are in English in every language.

| Line | What it says |
|---|---|
| Launcher | The version of Pico Launcher Enhanced it is based on, and the commit it was built from, with a `+` when there were changes on top of it |
| Console | The type in the console's firmware. It doesn't tell a DSi from a 3DS |
| Runs as | DS or DSi mode, and the language of the console |
| Firmware | Its name, the day it was made, and the checksums of its menu code and its start code. A changed firmware has others than the original with the same day |
| DS menu | The checksum of the menu's pictures, and whether [they are used](#the-pictures-letters-and-sounds) |
| Card driver | The name in the DLDI driver of the flashcart |
| SD card, Free space | The size, file system and cluster size of the card |
| Pico Loader | The API version of the one in `/_pico`, and whether it is Pico Loader Enhanced |
| Boot file | The file the launcher was started from |
| Games | How many games and folders are in the list |
| Last error | The last line of `/_pico/launcher.log`. It can be from an earlier start, since the file stays until there is a new error |

The page leaves out the Wi-Fi address and the name of the owner. The status bar of the top screen does show that name.

## Connect to a PC
With a DSpico, the last line of the settings shows the SD card to a PC as a USB drive. Plug a cable into the DSpico's USB port and the card turns up like any memory stick. It is USB full speed, so at most about 1 MB per second: fine for a few games, slow for a whole card.

The launcher saves everything first and stays off the card from then on, because two sides that write to it would destroy its files. Eject the drive on the PC when you are done, then press B. The launcher starts over and reads the card again, since it doesn't know what the PC changed. As long as no PC has connected, B just goes back. Closing the lid doesn't put the console to sleep meanwhile.

The page shows what the PC does with the card: whether it writes or reads, the speed with a bar for each of the last 47 seconds, how much went each way, the time connected and the free space. It can't show file names or how much is left, since a PC only asks for blocks of the card. The free space is read before the PC gets the card and then follows what the PC writes to the FAT, so it can be a few seconds behind. "Safe to unplug" shows after an eject, and also when the PC goes away with everything written: "Safely remove" in the taskbar of Windows tells the drive nothing, so the launcher checks the mark that Windows and Linux keep on the card while they write. If that mark is still there, or a card that had it before was written to in the last second, it says that the PC was still writing.

The DSpico's firmware has a [known fault](https://github.com/LNH-team/dspico-firmware/pull/29) with USB: it has room for four starts of the USB port, and only gets it back when it loses power. Each run of the launcher that opens this page takes one, and a plugged cable probably keeps the DSpico powered while the console is off. When a PC doesn't find the drive, unplug the cable, turn the console off and on, and plug the cable in again. Opening the page more than once in the same run takes no more.

## The pictures, letters and sounds
The icons, bars, letters and sounds are the ones of the console's own menu. None of them are in the launcher: it reads them from the console's firmware each time it starts, into memory only. It knows where they are in one version of the menu, the one with checksum `4F5D`. On any other version, and on a DSi or 3DS, it uses pictures it draws itself, its own font and a few beeps. The top screen then says why, below the calendar, with the checksum of a version it doesn't know.

| Console | The console's own pictures, letters and sounds |
|---|---|
| DS Lite with menu version `4F5D` | Yes. This is the only version tested |
| Any other DS or DS Lite, also from China or Korea | Only if its menu has the same checksum. Which ones do isn't known |
| DS or DS Lite with FlashMe or another changed firmware | Only if the change left that part of the menu as it was. Not tested |
| DSi, 3DS | No, they don't have the menu of the DS |

The card makes no difference, since all of this comes from the console: any card that can start the launcher works. Only "Connect to a PC" needs a DSpico.

The sounds of the menu are notes and very short samples. The launcher plays each of the ten it uses into memory once, when it starts. One of them is the tick of the clock, which the beeps don't have.

The letters of that font are [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font), 10 pixels, under the SIL Open Font License (see `licenses/FusionPixel.txt`). `tools/make_dsmenu_font.py` makes `arm9/source/dsmenu/DsMenuFontData.cpp` from it. Of the kanji there are only those in the launcher's own texts, so it has to run again when a translation gets a new one.
