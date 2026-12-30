#!/usr/bin/env python3
"""Makes arm9/source/dsmenu/DsMenuFontData.cpp, the 10 pixel font of the DS menu.

The font is Fusion Pixel 10px proportional (SIL Open Font License, see
licenses/FusionPixel.txt), from the npm package
@fontsource/fusion-pixel-10px-proportional-sc 6.0.0.

Usage: make_dsmenu_font.py <package folder> <output file>
Needs fonttools, brotli and pillow.
"""
import glob
import os
import sys
import tempfile

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

# Latin, Greek, Cyrillic, punctuation, kana and full width letters. All kanji and hangul
# would add 600 KB to the launcher, so there are only the kanji of its own texts.
RANGES = [(0x20, 0x7E), (0xA0, 0x17F), (0x384, 0x3CE), (0x400, 0x45F), (0x2010, 0x2026),
          (0x2030, 0x203B), (0x20AC, 0x20AC), (0x2122, 0x2122), (0x2160, 0x2169), (0x2190, 0x2193),
          (0x25A0, 0x25CF), (0x2605, 0x2606), (0x2660, 0x266F), (0x3000, 0x3015), (0x3041, 0x30FF),
          (0xFF01, 0xFF5E)]
ROWS = 13
TEXTS = ("DsMenuText.cpp", "DsMenuTopScreen.cpp", "DsMenuPages.cpp")


def main():
    package, output = sys.argv[1:3]
    fonts = []
    with tempfile.TemporaryDirectory() as folder:
        for name in ("latin", "greek", "cyrillic", "extra"):
            path = glob.glob(f"{package}/files/*-sc-{name}-400-normal.woff2")[0]
            font = TTFont(path)
            font.flavor = None
            ttf = os.path.join(folder, name + ".ttf")
            font.save(ttf)
            # ten times the size, to read each pixel in its middle: at 10 pixels the
            # rasterizer moves some of the accents
            fonts.append((set(font.getBestCmap()), ImageFont.truetype(ttf, 100)))
        codes = {code for first, last in RANGES for code in range(first, last + 1)}
        for name in TEXTS:
            with open(os.path.join(os.path.dirname(output), name), encoding="utf-8") as text:
                codes |= {ord(letter) for letter in text.read() if 0x4E00 <= ord(letter) < 0xA000}
        glyphs = []
        for code in sorted(codes):
            font = next((f for cmap, f in fonts if code in cmap), None)
            if font is None:
                continue
            image = Image.new("1", (160, 160), 0)
            draw = ImageDraw.Draw(image)
            draw.fontmode = "1"
            draw.text((0, 0), chr(code), font=font, fill=1)
            rows = [sum(1 << (15 - x) for x in range(16) if image.getpixel((x * 10 + 5, y * 10 + 5))) for y in range(ROWS)]
            glyphs.append((code, round(font.getlength(chr(code)) / 10), rows))

    with open(output, "w") as out:
        out.write('#include "common.h"\n#include "DsMenuFontData.h"\n\n')
        out.write("// Made by tools/make_dsmenu_font.py from Fusion Pixel 10px proportional,\n")
        out.write("// Copyright (c) 2022, TakWolf, SIL Open Font License 1.1 (licenses/FusionPixel.txt).\n\n")
        out.write(f"const u32 gDsMenuGlyphCount = {len(glyphs)};\n\n")
        out.write("const DsMenuGlyph gDsMenuGlyphs[] =\n{\n")
        for code, width, rows in glyphs:
            data = ", ".join(f"0x{row:X}" for row in rows)
            out.write(f"    {{ 0x{code:X}, {width}, {{ {data} }} }},\n")
        out.write("};\n")
    print(len(glyphs), "glyphs")


main()
