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
    /// @brief The preview has to be shown again after it.
    void SetColors(const DsMenuColors& colors);
    /// @param name "" for the one in the console's settings.
    void SetUserName(const char* name);
    const char* GetUserName() const { return _userName; }
    /// @brief Whether to say so when the console's own pictures can't be used.
    void SetSystemMenuNote(bool isShown) { _systemMenuNoteShown = isShown; _drawn = false; }

    /// @brief Shows the wide tile of a game below the clock, which moves up for it.
    void ShowPreview(const GameTile* tile, const char* fileName, bool isFavorite, bool isCompleted);
    /// @brief Shows the one of the settings, as in the settings of the DS.
    void ShowSettingsPreview(const char* title, const char* line1, const char* line2);
    /// @brief Shows one with a USB plug.
    void ShowUsbPreview(const char* title, const char* line1, const char* line2);
    void HidePreview() { _previewShown = false; }

    /// @return \c true when the clock went on to another second.
    bool Update();
    void VBlank();

private:
    Canvas _canvas;
    /// @brief What stays in place when the clock moves up, as sprites: the status bar in
    ///        the first 16 lines and the preview of a game in the other 48.
    Canvas _sprites;
    OamManager _oam;
    bool _previewShown = false;
    bool _previewChanged = false;
    bool _statusBarChanged = false;
    /// @brief How far it is below its place, in 1/256 pixels.
    int _previewOffset = 48 * 256;
    DsMenuColors _colors = {};
    bool _drawn = false;
    bool _systemMenuNoteShown = true;
    u32 _framesToClock = 0;
    int _hour = -1, _minute = -1, _second = -1;
    int _day = -1, _month = -1, _year = -1;
    char _userName[41];

    void UpdatePreview();
    void DrawPreview(const char* title, int titleWidth, const char* line1, const char* line2);
    void DrawBackground();
    void DrawSystemMenuNote();
    void DrawStatusBar();
    void DrawClock();
    void DrawHand(int minutes, int length, u32 color);
    void DrawCalendar();
};
