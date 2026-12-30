#pragma once
#include "core/String.h"

enum class DsMenuAppsPosition : u8 { Top, Bottom, Hidden, Count };
/// @brief The first ones are the settings that follow the console.
enum class DsMenuLanguage : u8 { Console, Japanese, English, French, German, Italian, Spanish, Count };
/// @brief Kana starts on the page with the Japanese letters, over QWERTY.
enum class DsMenuKeyboard : u8 { Automatic, Qwerty, Azerty, Qwertz, Kana, Count };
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
    DsMenuLanguage language = DsMenuLanguage::Console;
    /// @brief Automatic is the one that goes with the language.
    DsMenuKeyboard keyboard = DsMenuKeyboard::Automatic;
    /// @brief The name in the status bar, "" for the one in the console's settings.
    String<char, 41> nickname = "";
    /// @brief One of the 16 colors of the console, -1 for the one in its settings.
    int color = -1;
    /// @brief The text on the top screen when the console's own pictures can't be used.
    bool showSystemMenuNote = true;
};
