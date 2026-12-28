#pragma once

/// @brief The words of the DS menu, in the order of DsMenuText.cpp.
enum class DsText
{
    PictoChat, DownloadPlay, Settings, SettingsInfo1, SettingsInfo2, LastGame, AppsPosition, Top, Bottom, Hidden, Folders, OneList, Browse,
    HiddenFiles, Shown, SortBy, Name, Recent, Sounds,
    UsbDrive, UsbWaiting1, UsbWaiting2, UsbWaiting3, UsbConnected1, UsbConnected2, UsbConnected3,
    UsbGone1, UsbGone2, UsbGone3, UsbError, UsbStop1, UsbStop2, UsbStop3, TurnOffHint,
    Off, On, BackHint, ChangeHint, SelectHint, EraseHint, InputHint, Rename, RenameSave, Move, Delete, NewFolder, File,
    Favorite, NotFavorite, Completed, NotCompleted, Cheats, CheatsOffHint, MoveTo, MoveHereHint, SdCard,
    MainSave, Save, NewSave, NewSaveInfo, CheatsOn1, CheatsOn, LastUsed, NeverPlayed, EmptyFolder, Game,
    Games, Folder, DeleteGame1, DeleteGame2, DeleteGameOnly, DeleteFolder1, DeleteFolder2, YesHint, CancelHint,
    Restart1, Restart2, PowerOff1, PowerOff2, PowerOff3, Starting, Cancel, Confirm, NoCheats, Done, NoGamePlayed, Reading, NoGames,
    Working, PlayedOnce, PlayedTimes, ErrorNeedsDsi, ErrorSaveName, ErrorFolderPath, ErrorReadGame,
    ErrorGameGone, ErrorNameTaken, ErrorBadName, ErrorNameTooLong, ErrorProtected, ErrorIntoItself,
    ErrorCard, ErrorNotEmpty, ErrorMemory, ErrorPartly, Count
};

const char* GetDsText(DsText text);
