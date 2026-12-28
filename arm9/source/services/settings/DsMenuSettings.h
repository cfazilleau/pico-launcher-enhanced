#pragma once

enum class DsMenuAppsPosition : u8 { Top, Bottom, Hidden, Count };
enum class DsMenuSort : u8 { Name, Recent, Count };

/// @brief The settings of the home screen that looks like the menu of the DS.
class DsMenuSettings
{
public:
    /// @brief Where the PictoChat and DS Download Play tiles are.
    DsMenuAppsPosition appsPosition = DsMenuAppsPosition::Top;
    /// @brief Folders to open, in place of one list with every game.
    bool showFolders = false;
    bool showHiddenFiles = false;
    DsMenuSort sort = DsMenuSort::Name;
    /// @brief The three buttons stay at the top in place of scrolling away.
    bool fixedButtons = false;
    /// @brief The cover of the selected game in place of the clock.
    bool showCover = false;
    bool sounds = false;
};
