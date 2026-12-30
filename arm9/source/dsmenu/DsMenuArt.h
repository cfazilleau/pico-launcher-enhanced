#pragma once
#include "Canvas.h"

/// @brief The colors that follow the favorite color in the console's settings.
struct DsMenuColors
{
    u32 dark;
    u32 light;
    /// @brief Text on the blue bars.
    u32 text;
    /// @brief The box around today in the calendar, with an edge of two colors.
    u32 today;
    u32 todayEdge1;
    u32 todayEdge2;
};

/// The pictures of the DS menu. They are the ones of the console it runs on where
/// SystemGraphics knows them, and otherwise drawn here with rectangles.
namespace DsMenuArt
{
    constexpr u32 INK = 0x282828;
    constexpr u32 INK_DIM = 0x606060;
    constexpr u32 INK_FAINT = 0xA0A0A0;
    constexpr u32 LINE = 0x303030;

    /// @param consoleColor One of the colors in the console's settings, 0 to 15. The pictures
    ///        get it too.
    DsMenuColors SetColor(u32 consoleColor);

    void Frame(Canvas& canvas, int x, int y, int width, int height, u32 top = 0xF8F8F8, u32 bottom = 0xC0C0C0);
    /// @brief The blue bar over a page, 24 high.
    void TopBar(Canvas& canvas, const DsMenuColors& colors);
    /// @brief The blue bar under a page, from line 168 on, with one or two buttons on it.
    /// @param text1 "B Back": a letter of a button, a space and what it does.
    /// @param text2 The one on the right, "" for none.
    void BottomBar(Canvas& canvas, const DsMenuColors& colors, const char* text1, const char* text2,
        u32 textColor = 0x484018);
    /// @brief The dark panel of a popup, with an orange edge. Its height is odd.
    void Panel(Canvas& canvas, int x, int y, int width, int height);
    /// @brief The background of the status bar, 16 high.
    void StatusBar(Canvas& canvas, const DsMenuColors& colors);
    /// @brief The wide tile at the bottom of the top screen, 256x48.
    void PreviewTile(Canvas& canvas, int y);
    /// @brief The frame of a game's icon in it, with room for 32x32 at 8, 8.
    void PreviewIconFrame(Canvas& canvas, int x, int y);
    /// @brief The wide tile, with its icon cell on the left. 190x45.
    /// @param isDim In the pale colors the menu has for an empty slot.
    void WideTile(Canvas& canvas, int x, int y, bool isDim = false);
    /// @brief The two smaller tiles, 94x45.
    void PictoChatTile(Canvas& canvas, int x, int y);
    void DownloadPlayTile(Canvas& canvas, int x, int y, const char* text);
    /// @brief The button in the middle, 24x24.
    void DsButton(Canvas& canvas, int x, int y);
    void Brightness(Canvas& canvas, int x, int y, int level);
    void Gear(Canvas& canvas, int x, int y);
    void Console(Canvas& canvas, int x, int y, bool filled);
    void Wireless(Canvas& canvas, int x, int y);
    void PictoChatLogo(Canvas& canvas, int x, int y);
    void FolderIcon(Canvas& canvas, int x, int y);
    void SmallFolder(Canvas& canvas, int x, int y);
    void SaveCard(Canvas& canvas, int x, int y, const char* text);
    void EmptyCard(Canvas& canvas, int x, int y);
    /// @brief For games without an icon, with the extension of the file on it.
    void PlainFile(Canvas& canvas, int x, int y, const char* extension);
    /// @brief What the SD card, the PC and the cable between them look like.
    void MemoryCard(Canvas& canvas, int x, int y, u32 color);
    void Computer(Canvas& canvas, int x, int y, bool isOn);
    void UsbPlug(Canvas& canvas, int x, int y);
    void Heart(Canvas& canvas, int x, int y);
    void Check(Canvas& canvas, int x, int y, u32 color);
    /// @brief Text of digits, a slash or a point in the tall numbers over the calendar, 5x9 in
    ///        steps of 8.
    void TallNumbers(Canvas& canvas, int x, int y, const char* text, u32 color);
    /// @brief The screen GBA games are on, in the status bar, 11x11.
    void GbaScreen(Canvas& canvas, int x, int y, bool isLower);
    /// @brief The start mode in the status bar, 11x11: "A" for automatic or "M" for manual.
    void StartMode(Canvas& canvas, int x, int y, bool isAuto);
    void Battery(Canvas& canvas, int x, int y, bool isLow);
    /// @brief A 4x7 triangle.
    void Arrow(Canvas& canvas, int x, int y, bool right, u32 color);
    void Backspace(Canvas& canvas, int x, int y, u32 color);
    /// @brief One of the buttons left of the keyboard, 17x16.
    void KeyboardTab(Canvas& canvas, int x, int y, int tab, bool isSelected, const DsMenuColors& colors);
    /// @brief One corner of the selector, in a 16x16 square. The others are mirrored.
    void SelectorCorner(Canvas& canvas, int x, int y, const DsMenuColors& colors);
}
