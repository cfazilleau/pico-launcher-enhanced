#pragma once
#include <memory>
#include "rtcIpc.h"
#include "gui/OamManager.h"
#include "Canvas.h"
#include "DsMenuArt.h"
#include "TileCache.h"

/// @brief The top screen: the status bar, the clock and the calendar.
class alignas(32) DsMenuTopScreen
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

    /// @brief Shows the wide tile of a game below the clock, or takes it away again
    ///        with \c nullptr.
    void ShowPreview(const GameTile* tile, const char* fileName, bool isFavorite, bool isCompleted);

    void Update();
    void VBlank();

private:
    Canvas _canvas;
    /// @brief The preview of a game, as sprites.
    Canvas _preview;
    OamManager _oam;
    bool _previewShown = false;
    bool _previewChanged = false;
    /// @brief How far it is below its place, in 1/256 pixels.
    int _previewOffset = 48 * 256;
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

    void UpdatePreview();
    void DrawFrame();
    void DrawTime();
    void DrawDate();
    void DrawClock();
    void DrawHand(int angle, int length, int thickness, u32 color);
    void DrawCalendar();
};
