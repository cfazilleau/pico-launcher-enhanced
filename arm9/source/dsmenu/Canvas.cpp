#include "common.h"
#include <stdlib.h>
#include <malloc.h>
#include <string.h>
#include <algorithm>
#include <nds/arm9/cache.h>
#include <libtwl/dma/dmaNitro.h>
#include "systemMenu/SystemGraphics.h"
#include "DsMenuFontData.h"
#include "Canvas.h"

/// The next character of UTF-8 text. A broken sequence gives '?' and one byte.
static u32 nextCharacter(const char*& text)
{
    u32 first = (u8)*text++;
    if (first < 0x80)
        return first;
    int extra = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
    if (extra == 0)
        return '?';
    u32 character = first & (0x3F >> extra);
    for (int i = 0; i < extra; i++)
    {
        if (((u8)text[i] & 0xC0) != 0x80)
            return '?';
        character = (character << 6) | ((u8)text[i] & 0x3F);
    }
    text += extra;
    return character;
}

Canvas::Canvas(u32 width, u32 height)
    : _width(width), _height(height)
{
    _pixels = (u8*)memalign(32, width * height);
    memset(_pixels, 0, width * height);
    memset(_palette, 0, sizeof(_palette));
    memset(_changed, 0xFF, sizeof(_changed));
}

Canvas::~Canvas()
{
    free(_pixels);
}

void Canvas::ResetColors()
{
    _colorCount = 1;
}

u32 Canvas::Ink(u32 color)
{
    return InkOfValue(((color >> 19) & 31) | (((color >> 11) & 31) << 5) | (((color >> 3) & 31) << 10));
}

u32 Canvas::InkOfValue(u16 value)
{
    for (u32 i = 1; i < _colorCount; i++)
    {
        if (_palette[i] == value)
            return i;
    }
    if (_colorCount < ICON_PALETTE_START)
    {
        _palette[_colorCount] = value;
        _paletteChanged = true;
        return _colorCount++;
    }

    // full: the closest one will do
    int r = value & 31, g = (value >> 5) & 31, b = (value >> 10) & 31;
    u32 best = 1;
    int bestDistance = INT32_MAX;
    for (u32 i = 1; i < _colorCount; i++)
    {
        int dr = (_palette[i] & 31) - r, dg = ((_palette[i] >> 5) & 31) - g, db = ((_palette[i] >> 10) & 31) - b;
        int distance = dr * dr + dg * dg + db * db;
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = i;
        }
    }
    return best;
}

void Canvas::MarkChanged(int x, int y, int width, int height)
{
    for (int i = 0; i < height; i++)
    {
        int line = (y + i) & 255;
        if (x < 256)
            _changed[0][line >> 5] |= 1u << (line & 31);
        if (x + width > 256)
            _changed[1][line >> 5] |= 1u << (line & 31);
    }
}

void Canvas::FillInk(int x, int y, int width, int height, u32 ink)
{
    x += _originX;
    y += _originY;
    if (x < 0)
    {
        width += x;
        x = 0;
    }
    if (x + width > _width)
        width = _width - x;
    if (width <= 0 || height <= 0)
        return;
    for (int i = 0; i < height; i++)
    {
        int line = (y + i) & 255;
        if (line >= _height)
            continue;
        u8* pixels = &_pixels[line * _width + x];
        if (width < 8)
        {
            for (int j = 0; j < width; j++)
                pixels[j] = ink;
        }
        else
        {
            memset(pixels, ink, width);
        }
    }
    MarkChanged(x, y, width, height);
}

void Canvas::Fill(int x, int y, int width, int height, u32 color)
{
    FillInk(x, y, width, height, Ink(color));
}

void Canvas::Clear(int x, int y, int width, int height)
{
    FillInk(x, y, width, height, 0);
}

void Canvas::Box(int x, int y, int width, int height, u32 color)
{
    u32 ink = Ink(color);
    FillInk(x, y, width, 1, ink);
    FillInk(x, y + height - 1, width, 1, ink);
    FillInk(x, y, 1, height, ink);
    FillInk(x + width - 1, y, 1, height, ink);
}

u32 Canvas::Mix(u32 color1, u32 color2, int amount, int total)
{
    u32 result = 0;
    for (int shift = 0; shift < 24; shift += 8)
    {
        int c1 = (color1 >> shift) & 0xFF, c2 = (color2 >> shift) & 0xFF;
        result |= (u32)(c1 + (c2 - c1) * amount / total) << shift;
    }
    return result;
}

void Canvas::Gradient(int x, int y, int width, int height, u32 topColor, u32 bottomColor)
{
    // eight steps, with every other line a bit further, as the DS menu does it
    for (int i = 0; i < height; i++)
    {
        int step = height > 1 ? (i * 8 + (height - 1) / 2) / (height - 1) * 16 : 0;
        if (i & 1)
            step = std::min(step + 8, 128);
        Fill(x, y + i, width, 1, Mix(topColor, bottomColor, step, 128));
    }
}

/// The letter the console's own menu has, or the drawn one. Gives a question mark and
/// \c false when neither has it.
static bool findLetter(u32 character, bool isSmall, SystemGraphics::Letter& letter)
{
    if (SystemGraphics::FindLetter(character, isSmall, letter))
        return true;
    const DsMenuGlyph* end = gDsMenuGlyphs + gDsMenuGlyphCount;
    const DsMenuGlyph* glyph = std::lower_bound(gDsMenuGlyphs, end, character,
        [] (const DsMenuGlyph& glyph, u32 value) { return glyph.character < value; });
    bool isFound = glyph != end && glyph->character == character;
    if (!isFound)
        glyph = &gDsMenuGlyphs['?' - ' '];
    letter.advance = glyph->advance;
    letter.above = 4;
    letter.height = 13;
    memcpy(letter.rows, glyph->rows, sizeof(letter.rows));
    return isFound;
}

bool Canvas::HasLetter(const char* text)
{
    SystemGraphics::Letter letter;
    return findLetter(nextCharacter(text), false, letter);
}

void Canvas::Text(int x, int y, const char* text, u32 color)
{
    u32 ink = Ink(color);
    // the large letters of the console are two dots higher than the drawn ones
    if (SystemGraphics::IsLoaded() && !_smallText)
        y--;
    while (*text)
    {
        SystemGraphics::Letter letter;
        findLetter(nextCharacter(text), _smallText, letter);
        for (int row = 0; row < letter.height; row++)
        {
            u32 pixels = letter.rows[row];
            for (int column = 0; pixels != 0; column++, pixels = (pixels << 1) & 0xFFFF)
            {
                if (pixels & 0x8000)
                    FillInk(x + column, y - letter.above + row, 1, 1, ink);
            }
        }
        x += letter.advance;
    }
}

void Canvas::TextCentered(int x, int y, const char* text, u32 color)
{
    Text(x - MeasureText(text, _smallText) / 2, y, text, color);
}

void Canvas::TextRight(int x, int y, const char* text, u32 color)
{
    Text(x - MeasureText(text, _smallText), y, text, color);
}

int Canvas::MeasureText(const char* text, bool smallText)
{
    int width = 0;
    while (*text)
    {
        SystemGraphics::Letter letter;
        findLetter(nextCharacter(text), smallText, letter);
        width += letter.advance;
    }
    return width;
}

void Canvas::FitText(char* text, u32 bufferSize, int maxWidth, bool smallText)
{
    if (MeasureText(text, smallText) <= maxWidth)
        return;
    maxWidth -= MeasureText("...", smallText);
    int width = 0;
    const char* position = text;
    const char* next = text;
    while (*next)
    {
        SystemGraphics::Letter letter;
        findLetter(nextCharacter(next), smallText, letter);
        width += letter.advance;
        if (width > maxWidth || (u32)(next - text) + 4 > bufferSize)
            break;
        position = next;
    }
    strcpy(text + (position - text), "...");
}

void Canvas::Tiles(int x, int y, int width, int height, const u8* tiles, const u16* palette, bool flipX, bool flipY,
    int right)
{
    x += _originX;
    y += _originY;
    right = std::min(right + _originX, _width);
    u32 inks[16] = {};
    for (int row = 0; row < height; row++)
    {
        int line = (y + (flipY ? height - 1 - row : row)) & 255;
        if (line >= _height)
            continue;
        const u8* tileRow = &tiles[(row >> 3) * (width >> 3) * 32 + (row & 7) * 4];
        for (int column = 0; column < width; column++)
        {
            u32 pixel = tileRow[(column >> 3) * 32 + ((column & 7) >> 1)];
            pixel = column & 1 ? pixel >> 4 : pixel & 15;
            int pixelX = x + (flipX ? width - 1 - column : column);
            // color 0 is see-through
            if (pixel == 0 || pixelX < 0 || pixelX >= right)
                continue;
            if (inks[pixel] == 0)
                inks[pixel] = InkOfValue(palette[pixel] & 0x7FFF);
            _pixels[line * _width + pixelX] = inks[pixel];
        }
    }
    MarkChanged(x, y, width, height);
}

void Canvas::Icon(int x, int y, const u8* tiles, const u16* palette, u32 paletteSlot, bool dimmed)
{
    u32 firstInk = ICON_PALETTE_START + paletteSlot * 16;
    for (u32 i = 0; i < 16; i++)
    {
        u32 color = palette[i] & 0x7FFF;
        // half way to white
        if (dimmed)
            color = ((color >> 1) & 0x3DEF) + 0x4210;
        _palette[firstInk + i] = color;
    }
    _paletteChanged = true;

    x += _originX;
    y += _originY;
    for (int row = 0; row < 32; row++)
    {
        u8* line = &_pixels[((y + row) & 255) * _width + x];
        const u8* tileRow = &tiles[(row >> 3) * 4 * 32 + (row & 7) * 4];
        for (int column = 0; column < 32; column++)
        {
            u32 pixel = tileRow[(column >> 3) * 32 + ((column & 7) >> 1)];
            pixel = column & 1 ? pixel >> 4 : pixel & 15;
            // color 0 of an icon is see-through
            if (pixel != 0)
                line[column] = firstInk + pixel;
        }
    }
    MarkChanged(x, y, 32, 32);
}

void Canvas::Upload(vu16* bitmap, vu16* palette)
{
    for (int half = 0; half < 2; half++)
    {
        for (int line = 0; line < _height; line++)
        {
            if (!(_changed[half][line >> 5] & (1u << (line & 31))))
                continue;
            const u8* pixels = &_pixels[line * _width + half * 256];
            DC_FlushRange(pixels, 256);
            dma_ntrCopy32(3, pixels, (vu8*)bitmap + line * _width + half * 256, 256);
        }
        if (_width == 256)
            break;
    }
    memset(_changed, 0, sizeof(_changed));

    if (_paletteChanged)
    {
        _paletteChanged = false;
        DC_FlushRange(_palette, sizeof(_palette));
        dma_ntrCopy32(3, _palette, palette, sizeof(_palette));
    }
}

void Canvas::CopyAsTiles(int x, int y, int tilesWide, int tilesHigh, u8* tiles) const
{
    for (int tileY = 0; tileY < tilesHigh; tileY++)
    {
        for (int tileX = 0; tileX < tilesWide; tileX++)
        {
            for (int row = 0; row < 8; row++, tiles += 8)
                memcpy(tiles, &_pixels[((y + tileY * 8 + row) & 255) * _width + x + tileX * 8], 8);
        }
    }
}
