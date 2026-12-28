#pragma once

/// @brief The words of the DS menu, in the order of DsMenuText.cpp.
enum class DsText
{
    PictoChat, DownloadPlay, Settings, AppsPosition, Top, Bottom, Hidden, Folders, OneList, Browse,
    HiddenFiles, Shown, SortBy, Name, Recent, TopButtons, Scroll, Fixed, TopScreen, Clock, Cover,
    Sounds, Off, On, Color, Console, Red, Green, Pink, Language, French, English, Style, DsMenu, Classic,
    BackHint, ChangeHint, SelectHint, OkHint, Rename, Move, Delete, NewFolder, File, Favorite, NotFavorite,
    Completed, NotCompleted, Cheats, CheatsOffHint, MoveTo, MoveHereHint, SdCard, MainSave, Save, NewSave, NewSaveInfo,
    LastUsed, NeverPlayed, ParentFolder, Game, Games, Folder, DeleteGame1, DeleteGame2, DeleteGameOnly, DeleteFolder1,
    DeleteFolder2, Yes, No, PowerOff1, PowerOff2, PowerOff3, Starting, Space, Shift, NoCheats,
    Done, NoGamePlayed, Reading, NoGames, Working, PlayedOnce, PlayedTimes,
    ErrorNeedsDsi, ErrorSaveName, ErrorFolderPath, ErrorReadGame, ErrorGameGone, ErrorNameTaken, ErrorBadName,
    ErrorNameTooLong, ErrorProtected, ErrorIntoItself, ErrorCard, ErrorNotEmpty, ErrorMemory, ErrorPartly,
    Count
};

/// @brief The text in the language set with SetDsMenuFrench, English at first.
const char* GetDsText(DsText text);
void SetDsMenuFrench(bool french);
bool IsDsMenuFrench();
/// @brief Whether a count goes with the singular, which zero does in French.
bool IsDsMenuOne(u32 count);
/// @brief Two letters for a day of the week, 0 for Sunday.
const char* GetDsDayName(u32 day);
