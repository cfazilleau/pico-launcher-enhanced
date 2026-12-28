#pragma once

/// @brief The words of the DS menu, in the order of DsMenuText.cpp.
enum class DsText
{
    PictoChat, DownloadPlay, Settings, SettingsInfo1, SettingsInfo2, AppsPosition, Top, Bottom, Hidden, Folders, OneList, Browse,
    HiddenFiles, Shown, SortBy, Name, Recent, Sounds,
    Off, On, DsMenu, BackHint, ChangeHint, SelectHint, EraseHint, InputHint, Rename, Move, Delete, NewFolder, File,
    Favorite, NotFavorite, Completed, NotCompleted, Cheats, CheatsOffHint, MoveTo, MoveHereHint, SdCard,
    MainSave, Save, NewSave, NewSaveInfo, CheatsOn1, CheatsOn, LastUsed, NeverPlayed, ParentFolder, Game,
    Games, Folder, DeleteGame1, DeleteGame2, DeleteGameOnly, DeleteFolder1, DeleteFolder2, Yes, No,
    Restart1, Restart2, Restart3, PowerOff1, PowerOff2, PowerOff3, Starting, Cancel, Confirm, NoCheats, Done, NoGamePlayed, Reading, NoGames,
    Working, PlayedOnce, PlayedTimes, ErrorNeedsDsi, ErrorSaveName, ErrorFolderPath, ErrorReadGame,
    ErrorGameGone, ErrorNameTaken, ErrorBadName, ErrorNameTooLong, ErrorProtected, ErrorIntoItself,
    ErrorCard, ErrorNotEmpty, ErrorMemory, ErrorPartly, Count
};

const char* GetDsText(DsText text);
