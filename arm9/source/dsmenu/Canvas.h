#pragma once
#include "core/math/ColorConverter.h"

/// @brief A 256 color picture in main memory that is drawn with plain rectangles and
///        letters, then copied to a bitmap background.
///
///        Colors are given as 0xRRGGBB. Each new one takes the next free place in the
///        palette, so a screen can use any color without a list of them somewhere.
///        Lines wrap every 256, which the home screen scrolls with: a row that leaves
///        at the top makes place for one at the bottom.
class Canvas
{
public:
    /// @brief The colors from here on are for the game icons, 16 for each of them.
    static constexpr u32 ICON_PALETTE_START = 80;
    static constexpr u32 ICON_PALETTE_COUNT = 10;

    /// @param width 256 or 512.
    /// @param height 192 or 256.
    Canvas(u32 width, u32 height);
    ~Canvas();

    /// @brief Forgets the colors, for a screen that is drawn from nothing.
    void ResetColors();
    /// @brief Sets a color after the icon palettes, for another background. The canvas
    ///        itself doesn't use it.
    void SetFixedColor(u32 index, u16 color) { _palette[index] = color; _paletteChanged = true; }
    /// @brief The palette place of \p color, 0xRRGGBB.
    u32 Ink(u32 color);
    /// @brief Text is in the small letters of the status bar from here on.
    void SetSmallText(bool smallText) { _smallText = smallText; }

    /// @brief Everything is drawn this far to the right and down from here on.
    void SetOrigin(int x, int y) { _originX = x; _originY = y; }

    void Fill(int x, int y, int width, int height, u32 color);
    /// @brief Makes a part see-through again.
    void Clear(int x, int y, int width, int height);
    /// @brief The outline of a rectangle.
    void Box(int x, int y, int width, int height, u32 color);
    void Gradient(int x, int y, int width, int height, u32 topColor, u32 bottomColor);
    void Pixel(int x, int y, u32 color) { Fill(x, y, 1, 1, color); }

    /// @brief Draws UTF-8 text with the top of its capitals on \p y.
    void Text(int x, int y, const char* text, u32 color);
    void TextCentered(int x, int y, const char* text, u32 color);
    void TextRight(int x, int y, const char* text, u32 color);
    /// @brief Whether there is a picture of the first letter of \p text.
    static bool HasLetter(const char* text);
    static int MeasureText(const char* text, bool smallText = false);
    /// @brief Shortens \p text in place, with "..." at the end, until it is at most
    ///        \p maxWidth pixels wide.
    /// @param bufferSize The size of the buffer \p text is in.
    static void FitText(char* text, u32 bufferSize, int maxWidth, bool smallText = false);

    /// @brief Draws a 32x32 icon in the 16 color tile format of the banners.
    /// @param paletteSlot Which of the icon palettes it takes, less than ICON_PALETTE_COUNT.
    /// @param dimmed Mixes the colors with white, for hidden files.
    void Icon(int x, int y, const u8* tiles, const u16* palette, u32 paletteSlot, bool dimmed);

    /// @brief Draws a picture of 16 color tiles.
    /// @param right Leaves out what is on or after this x.
    void Tiles(int x, int y, int width, int height, const u8* tiles, const u16* palette, bool flipX, bool flipY,
        int right);

    /// @brief Copies what changed to the bitmap in video memory. Only during vblank.
    void Upload(vu16* bitmap, vu16* palette);
    /// @brief Copies a block of 8x8 tiles, for a tiled 256 color background.
    void CopyAsTiles(int x, int y, int tilesWide, int tilesHigh, u8* tiles) const;
    const u16* GetPaletteData() const { return _palette; }

    static u32 Mix(u32 color1, u32 color2, int amount, int total);

private:
    u8* _pixels;
    u16 _palette[256] alignas(32);
    int _width;
    int _height;
    int _originX = 0;
    int _originY = 0;
    bool _smallText = false;
    u32 _colorCount = 1;
    bool _paletteChanged = true;
    /// @brief The lines to copy, as one bit each, for the left and the right 256 pixels.
    u32 _changed[2][8];

    void MarkChanged(int x, int y, int width, int height);
    void FillInk(int x, int y, int width, int height, u32 ink);
    u32 InkOfValue(u16 value);
};
