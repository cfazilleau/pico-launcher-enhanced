# Pico Launcher Enhanced

[![Latest release](https://img.shields.io/github/v/release/rasalopa/pico-launcher-enhanced?display_name=tag&sort=semver&label=release)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/rasalopa/pico-launcher-enhanced/total?label=downloads)](../../releases)
[![License](https://img.shields.io/github/license/rasalopa/pico-launcher-enhanced)](LICENSE.txt)

A launcher for the DSpico and other flashcarts with a home screen that looks and moves like the menu of a DS Lite. It is a fork of [Pico Launcher Enhanced](https://github.com/rasalopa/pico-launcher-enhanced) by rasalopa, which is a fork of [Pico Launcher](https://github.com/LNH-team/pico-launcher) by the LNH team. It isn't meant to replace them: their browser, with its layouts, themes and panels, isn't part of this launcher.

## Features

- **The menu of the DS**: the last game, PictoChat, DS Download Play and every game on the card on one scrolling page. See [The DS menu](docs/DsMenu.md)
- **Saves**: up to nine extra saves for each DS game, with names, dates and marks of their own
- **Cheats** from `usrcheat.dat`, turned on for each save; see [Cheats](docs/Cheats.md)
- **File menu**: rename, move and delete games and folders with everything that belongs to them, on the keyboard of the DS
- **Favorites and completed marks** for games and saves
- **The SD card as a USB drive** with a DSpico
- **ROMs run by an emulator** through [file associations](docs/FileAssociations.md), and [custom icons and banners](docs/Customization.md)
- **Go back to the launcher from inside a game** (optional), with Pico Loader Enhanced; see [Installation](#optional-the-in-game-exit)

See [Usage](docs/Usage.md) for the settings file and [Enhanced features](docs/Enhanced.md) for launch tracking, exit keys and where the data is kept.

## Installation

1. Download `Pico_Launcher_Enhanced.zip` from the [latest release](../../releases/latest).
2. Take `LAUNCHER.nds` out of it, rename it to `_picoboot.nds` and place it in the root of your SD card, replacing the existing one.

No other changes to your SD card are needed: the `_pico` folder from a stock setup keeps working as-is.

> [!NOTE]
> To use Pico Launcher, the Pico Loader files (`aplist.bin`, `patchlist.bin`, `savelist.bin`, `picoLoader7.bin` and `picoLoader9.bin`) must also be present in the `/_pico` folder on your SD card.

On another flashcart, like an R4 or a DSTT, the steps are the same when the card starts `_picoboot.nds` from the root, as the DSTT setup from flashcarts.net does. Keep the Pico Loader files made for that card in `/_pico`: LNH has a zip for each card in the [Pico Loader releases](https://github.com/LNH-team/pico-loader/releases).

### Optional: the in-game exit

The release also has a second zip, Pico Loader Enhanced: a version of Pico Loader that lets you go back to the launcher from inside a DS game by holding L + R + Right + Select for a moment. To use it, copy its `picoLoader7.bin`, `picoLoader9.bin` and `patchlist.bin` into `/_pico/`, over the official ones. It is optional: without it the launcher works as before, but play time, the language per game and your own exit keys stay off. It is the DSpico build, so on another flashcart keep the loader made for that card. Which games get the exit, and the known issues, are in the [release notes](../../releases/latest).

## Building from source
We recommend using WSL (Windows Subsystem for Linux), or MSYS2 to compile this repository.
The steps provided will assume you already have one of those environments set up.

1. Install [BlocksDS](https://blocksds.skylyrac.net/docs/setup/)
2. Fetch the submodules: `git submodule update --init`

## Compiling

1. Run `make`

Alternatively, build with Docker (the same image used by CI) without installing BlocksDS locally:

```sh
docker run --rm -v "$PWD":/work -w /work skylyrac/blocksds:slim-v1.16.0 make
```

The launcher can be found in the root directory under the name `LAUNCHER.nds`.

2. Copy `LAUNCHER.nds` to your SD card.
    - If you are using DSpico, rename to `_picoboot.nds` and place it in the root of your SD card.

For DSpico the final directory structure will look like this:
```
.
├── _pico
│   ├── aplist.bin
│   ├── savelist.bin
│   ├── picoLoader7.bin
│   └── picoLoader9.bin
└── _picoboot.nds
```
Note: If you want to play DSiWare on the DSpico, additional files are required. See the [Pico Loader](https://github.com/LNH-team/pico-loader) readme for more information.

## Extra tools

The [`tools/`](tools/) directory contains desktop helper scripts for preparing SD card content: cover art converters and fetchers, and banner and icon generators. See [Tools](docs/Tools.md).

## Data formats

The fork stores per-game data (favorites, launch counts, play time) in `/_pico/gamedata.json`. Each entry belongs to one ROM file. If a favorite or a play count is not where you expect it, [Data storage](docs/Enhanced.md#data-storage) explains why in a table. The file format itself is documented in [Game data](docs/GameData.md) for tool authors.

## Contributing

Bug reports, ideas and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

What Pico Launcher Enhanced changed on top of upstream is mapped in [The fork against upstream](docs/Upstream.md).

### Taking over changes from Pico Launcher Enhanced

The code shared with it is kept as it is where possible, so its fixes can be merged:

```sh
git fetch https://github.com/rasalopa/pico-launcher-enhanced enhanced
git merge FETCH_HEAD
# changes to files of the browser, which aren't here
git status --porcelain | sed -n 's/^DU //p' | xargs -r -d '\n' git rm -q --
```

What is left are real conflicts. New files that only the browser uses can be deleted.

## License

Icons by [icons8](https://icons8.com/)

This project is licensed under the Zlib license. For details, see `LICENSE.txt`.

Additional licenses may apply to the project. For details, see the `license` directory.

## Contributors

Pico Launcher, by the LNH team:

- [@Gericom](https://github.com/Gericom)
- [@XLuma](https://github.com/XLuma)
- [@Dartz150](https://github.com/Dartz150)
- [@lifehackerhansol](https://github.com/lifehackerhansol)

All credit for the launcher's foundation goes to the LNH team. This fork only builds on their excellent work.

Pico Launcher Enhanced:

- [@rasalopa](https://github.com/rasalopa), who keeps the fork
- [@marlooonxdd](https://github.com/marlooonxdd): sleep when the lid closes ([#23](https://github.com/rasalopa/pico-launcher-enhanced/pull/23)) and a fix in the selector of the icon buttons ([#24](https://github.com/rasalopa/pico-launcher-enhanced/pull/24))
- [@BigBrainAFK](https://github.com/BigBrainAFK): save slots for DS games ([#32](https://github.com/rasalopa/pico-launcher-enhanced/pull/32))
- [@cgimenes](https://github.com/cgimenes): found the causes of blank and mixed up titles and of folders disappearing ([#40](https://github.com/rasalopa/pico-launcher-enhanced/pull/40), [#42](https://github.com/rasalopa/pico-launcher-enhanced/pull/42)), and of display settings opening on the wrong layout ([#43](https://github.com/rasalopa/pico-launcher-enhanced/pull/43))
- [@Smealm](https://github.com/Smealm): proposed the in-game exit keys ([#51](https://github.com/rasalopa/pico-launcher-enhanced/pull/51))
