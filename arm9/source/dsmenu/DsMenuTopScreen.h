#pragma once
#include <memory>
#include "rtcIpc.h"
#include "Canvas.h"
#include "DsMenuArt.h"

/// @brief The top screen: the status bar, the clock and the calendar.
class DsMenuTopScreen
{
public:
    DsMenuTopScreen();

    void InitVram();
    void SetColors(const DsMenuColors& colors);
    /// @brief Draws everything again, for another color or language.
    void Invalidate() { _drawn = false; }

    /// @brief Shows a cover in place of the clock, or the clock again.
    /// @param cover 128x96 pixels in rows from the bottom up, with 106 of the 128 used.
    ///        Has to stay there until the next vblank.
    /// @param title A title under the cover, UTF-8.
    void ShowCover(const u8* cover, const u16* palette, const char* title);
    void HideCover();

    void Update();
    void VBlank();

private:
    Canvas _canvas;
    DsMenuColors _colors = {};
    bool _drawn = false;
    u32 _framesToClock = 0;
    int _hour = -1, _minute = -1, _second = -1;
    int _day = -1, _month = -1, _year = -1;
    char _userName[41];
    const u8* _coverToUpload = nullptr;
    const u16* _coverPaletteToUpload = nullptr;
    bool _coverShown = false;
    char _coverTitle[64];

    void DrawFrame();
    void DrawTime();
    void DrawDate();
    void DrawClock();
    void DrawHand(int angle, int length, int thickness, u32 color);
    void DrawCalendar();
};
