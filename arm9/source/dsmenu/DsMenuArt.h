#pragma once
#include "Canvas.h"

/// @brief The two colors the title bars, the selector and the clock take from the
///        console's color, or from the one picked in the settings.
struct DsMenuColors
{
    u32 dark;
    u32 light;
};

/// The pictures of the DS menu. All of it is drawn here with rectangles, none of it
/// comes from the console's own software.
namespace DsMenuArt
{
    constexpr u32 INK = 0x20242E;
    constexpr u32 INK_DIM = 0x5A6275;
    constexpr u32 INK_FAINT = 0x8A91A1;
    constexpr u32 LINE = 0x2B3140;

    /// @param consoleColor The favorite color from the console's settings, 0 to 15.
    /// @param choice 0 for the console's color, 1 red, 2 green, 3 pink.
    DsMenuColors GetColors(u32 consoleColor, u32 choice);

    void Frame(Canvas& canvas, int x, int y, int width, int height, u32 top = 0xF4F5F9, u32 bottom = 0xA9B1C4);
    /// @brief The wide tile, with its icon cell on the left. 190x45.
    void WideTile(Canvas& canvas, int x, int y);
    void Brightness(Canvas& canvas, int x, int y, int level);
    void Gear(Canvas& canvas, int x, int y);
    void Console(Canvas& canvas, int x, int y, bool filled);
    void Wireless(Canvas& canvas, int x, int y);
    void PictoChatLogo(Canvas& canvas, int x, int y);
    void FolderIcon(Canvas& canvas, int x, int y, bool up);
    void SmallFolder(Canvas& canvas, int x, int y);
    void SaveCard(Canvas& canvas, int x, int y, const char* text);
    void EmptyCard(Canvas& canvas, int x, int y);
    /// @brief For games without an icon, with the extension of the file on it.
    void PlainFile(Canvas& canvas, int x, int y, const char* extension);
    void Heart(Canvas& canvas, int x, int y);
    void Check(Canvas& canvas, int x, int y, u32 color);
    /// @brief Text of digits and a slash in the tall numbers over the calendar, 5x9 in
    ///        steps of 8.
    void TallNumbers(Canvas& canvas, int x, int y, const char* text, u32 color);
    /// @brief The GBA slot in the status bar, 11x11.
    void GbaSlot(Canvas& canvas, int x, int y);
    /// @brief The start mode in the status bar, 11x11: "A" for automatic or "M" for manual.
    void StartMode(Canvas& canvas, int x, int y, bool isAuto);
    void Battery(Canvas& canvas, int x, int y, bool isLow);
    /// @brief A 4x7 triangle.
    void Arrow(Canvas& canvas, int x, int y, bool right, u32 color);
    void Backspace(Canvas& canvas, int x, int y);
    /// @brief One corner of the selector, in a 16x16 square. The others are mirrored.
    void SelectorCorner(Canvas& canvas, int x, int y, const DsMenuColors& colors);
}
