# Customization
The launcher supports custom icons and banners for files by placing files in the right locations on the SD card. They follow the same folder structure: nds and gba files by game code, and user files by filename. Covers and the icons and banners of folders, which Pico Launcher shows, aren't used here.

## Icons
Custom icons are `.bmp` files. DS roms already show the icon from their internal banner, so custom icons are mainly useful for GBA roms and other file types.

### Icons by game code
Place a `<gamecode>.bmp` file under `/_pico/icons/nds/` or `/_pico/icons/gba/`. For example:
- `/_pico/icons/gba/ABCD.bmp` - icon for the GBA game with game code `ABCD`
- `/_pico/icons/nds/EFGH.bmp` - icon for the NDS game with game code `EFGH` (overrides the built-in banner icon)

### User icons (by filename)
Place a `<filename>.bmp` file under `/_pico/icons/user/`. For example, `myGame.gba.bmp` will be used for any file named `myGame.gba`. This takes precedence over a game code based icon and over the internal banner icon of DS roms.

### Icon priority
User icon (`/_pico/icons/user/`) > game code based icon (`/_pico/icons/nds/` or `/_pico/icons/gba/`) > internal banner > a drawn one.

### Icon format
Icons must be **32×32 pixels, 4 bpp (up to 16 colors), uncompressed `.bmp`** files, with the first palette color treated as transparent. An icon in another format is ignored, and the next one in the priority chain is shown.

## Banners
Custom banners are `.bnr` files containing custom game titles, subtitles and icons. This is especially useful for adding custom titles and icons to GBA ROMs or other systems.

### Banners by game code
Place a `<gamecode>.bnr` file under `/_pico/banners/nds/` or `/_pico/banners/gba/`. For example:
- `/_pico/banners/gba/ABCD.bnr` - banner for the GBA game with game code `ABCD`
- `/_pico/banners/nds/EFGH.bnr` - banner for the NDS game with game code `EFGH` (overrides the built-in banner)

### User banners (by filename)
Place a `<filename>.bnr` file under `/_pico/banners/user/`. For example, `myGame.gba.bnr` will be used for any file named `myGame.gba`.

### Banner priority
User banner (`/_pico/banners/user/`) > game code based banner (`/_pico/banners/nds/` or `/_pico/banners/gba/`) > built-in ROM banner.

### Banner format
Banners must be standard Nintendo DS(i) banner files. Both static icons and animated DSi-style icons are supported. The launcher only looks for the `.bnr` extension, so a banner that comes as a `.bin` file, like `banner.bin` or the animated icons some sites offer, works once you rename it to `.bnr`.
