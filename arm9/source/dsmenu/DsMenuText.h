#pragma once

/// @brief The words of the DS menu, in the order of DsMenuText.cpp.
enum class DsText
{
    NoSystemMenu, OtherSystemMenu, SystemMenuFailed, OwnPictures,
    PictoChat, DownloadPlay, Settings, SettingsInfo1, SettingsInfo2, LastGame, AppsPosition, Top, Bottom, Hidden, Folders, OneList, Browse,
    HiddenFiles, Shown, SortBy, Name, Recent, Sounds, ConsoleMessage,
    Info, InfoLauncher, InfoConsole, InfoMode, InfoFirmware, InfoMenu, InfoCard, InfoSd, InfoSdFree, InfoLoader,
    InfoBootFile, InfoGames, InfoError, InfoUnknown, InfoNone, InfoNotFound,
    InfoMenuUsed, InfoMenuOther, InfoMenuFailed, InfoTip1, InfoTip2,
    UsbDrive, UsbStep1A, UsbStep1B, UsbStep2A, UsbStep2B, UsbStep3A, UsbStep3B,
    UsbPreparing, UsbPreparingInfo, UsbWaiting, UsbWaitingInfo, UsbIdle, UsbIdleInfo, UsbWriting, UsbReading,
    UsbBusyInfo, UsbEjected, UsbEjectedInfo, UsbGone, UsbGoneInfo, UsbCardError, UsbErrorOnce, UsbErrorTimes, UsbNoCard,
    UsbTip1, UsbTip2, UsbTipCable1, UsbTipCable2, UsbTipEjected1, UsbTipEjected2, UsbTipGone1, UsbTipGone2,
    UsbTipError1, UsbTipError2,
    UsbTopSpeed, UsbGraphTime, UsbSpeed, UsbSpeedUnit, UsbToCard, UsbToPc, UsbTime, UsbFree,
    UsbStop1, UsbStop2, UsbStop3, UsbStopWriting1, UsbStopWriting2,
    Off, On, BackHint, ChangeHint, SelectHint, EraseHint, InputHint, Rename, RenameSave, Move, Delete, NewFolder, File,
    Favorite, NotFavorite, Completed, NotCompleted, Cheats, CheatsOffHint, MoveTo, MoveHereHint, SdCard,
    MainSave, Save, NewSave, NewSaveInfo, UsingSave, UsingNamedSave, CheatsOn1, CheatsOn, LastUsed, NeverPlayed, NotSavedYet, EmptyFolder, Game,
    Games, Folder, DeleteGame1, DeleteGame2, DeleteGameOnly, DeleteFolder1, DeleteFolder2, DeleteSave1, DeleteSave2, YesHint, CancelHint,
    Restart1, Restart2, PowerOff1, PowerOff2, PowerOff3, Starting, Cancel, Confirm, NoCheats, Done, NoGamePlayed, Reading, NoGames,
    Working, PlayedOnce, PlayedTimes, ErrorNeedsDsi, ErrorSaveName, ErrorFolderPath, ErrorReadGame,
    ErrorGameGone, ErrorNameTaken, ErrorSaveTaken, ErrorBadName, ErrorNameTooLong, ErrorProtected, ErrorIntoItself,
    ErrorCard, ErrorNotEmpty, ErrorSharedSave, ErrorPartly, Count
};

const char* GetDsText(DsText text);

/// @brief Writes a letter as UTF-8, 1 to 3 bytes without a null after them, and returns how many.
u32 EncodeUtf8(u32 letter, char* text);
