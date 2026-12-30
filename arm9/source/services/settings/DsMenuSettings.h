#pragma once
#include "core/String.h"

enum class DsMenuAppsPosition : u8 { Top, Bottom, Hidden, Count };
enum class DsMenuSort : u8 { Name, Recent, Count };

/// @brief The settings of the home screen that looks like the menu of the DS.
class DsMenuSettings
{
public:
    /// @brief The tile of the game that was started last, in the place of the DS card.
    bool showLastGame = true;
    /// @brief Where the PictoChat and DS Download Play tiles are.
    DsMenuAppsPosition appsPosition = DsMenuAppsPosition::Top;
    /// @brief Folders to open, in place of one list with every game.
    bool showFolders = false;
    /// @brief The one that was open last, "" for the root of the card.
    String<char, 256> folder = "";
    bool showHiddenFiles = false;
    DsMenuSort sort = DsMenuSort::Name;
    bool sounds = true;
    /// @brief The text on the top screen when the console's own pictures can't be used.
    bool showSystemMenuNote = true;
};
