#pragma once

/// @brief The words of the DS menu, in the order of DsMenuText.cpp.
enum class DsText
{
    NoSystemMenu, OtherSystemMenu, SystemMenuFailed, OwnPictures, PictoChat, DownloadPlay, Settings, LastGame,
    AppsPosition, Top, Bottom, Hidden, Folders, OneList, Browse, HiddenFiles, Shown, SortBy, Name, Recent,
    Sounds, Language, Keyboard, Automatic, Nickname, Color, FromConsole, ConsoleMessage, Info, InfoPageTip1,
    InfoPageTip2, UsbDrive, LastGameTip1, LastGameTip2, AppsTip1, AppsTip2, FoldersTip1, FoldersTip2,
    HiddenFilesTip1, HiddenFilesTip2, SortTip1, SortTip2, SoundsTip1, SoundsTip2, LanguageTip1, LanguageTip2,
    KeyboardTip1, KeyboardTip2, NicknameTip1, NicknameTip2, ColorTip1, ColorTip2, NoteTip1, NoteTip2, InfoTip1,
    InfoTip2, UsbDriveTip1, UsbDriveTip2, UsbStep1A, UsbStep1B, UsbStep2A, UsbStep2B, UsbStep3A, UsbStep3B,
    UsbPreparing, UsbPreparingInfo, UsbWaiting, UsbWaitingInfo, UsbIdle, UsbIdleInfo, UsbWriting, UsbReading,
    UsbBusyInfo, UsbEjected, UsbEjectedInfo, UsbGone, UsbGoneInfo, UsbCardError, UsbErrorOnce, UsbErrorTimes,
    UsbNoCard, UsbTip1, UsbTip2, UsbTipCable1, UsbTipCable2, UsbTipEjected1, UsbTipEjected2, UsbTipGone1,
    UsbTipGone2, UsbTipError1, UsbTipError2, UsbTopSpeed, UsbGraphTime, UsbSpeed, UsbSpeedUnit, UsbToCard,
    UsbToPc, UsbTime, UsbFree, UsbStop1, UsbStop2, UsbStop3, UsbStopWriting1, UsbStopWriting2, Off, On,
    BackHint, ChangeHint, SelectHint, EraseHint, InputHint, Rename, RenameSave, Move, Delete, NewFolder, File,
    Favorite, NotFavorite, Completed, NotCompleted, Cheats, CheatsOffHint, MoveTo, MoveHereHint, SdCard,
    MainSave, Save, SaveNumber, SaveCount1, SaveCount, NewSave, NewSaveInfo, UsingSave, UsingNamedSave,
    CheatsOn1, CheatsOn, LastUsed, NeverPlayed, NotSavedYet, EmptyFolder, GameCount1, GameCount, Folder,
    DeleteGame1, DeleteGame2, DeleteGameOnly, DeleteFolder1, DeleteFolder2, DeleteSave1, DeleteSave2, YesHint,
    CancelHint, Restart1, Restart2, PowerOff1, PowerOff2, PowerOff3, Starting, Cancel, Confirm, NoCheats, Done,
    NoGamePlayed, Reading, NoGames, Working, PlayedOnce, PlayedTimes, ErrorNeedsDsi, ErrorSaveName,
    ErrorFolderPath, ErrorReadGame, ErrorGameGone, ErrorNameTaken, ErrorSaveTaken, ErrorBadName,
    ErrorNameTooLong, ErrorProtected, ErrorIntoItself, ErrorCard, ErrorNotEmpty, ErrorSharedSave, ErrorPartly,
    Count
};

/// @brief The languages of a DS Lite, in the order of its settings. The titles in a game are
///        in the same order.
enum class DsLanguage : u8 { Japanese, English, French, German, Italian, Spanish, Count };

void SetDsLanguage(DsLanguage language);
DsLanguage GetDsLanguage();
const char* GetDsText(DsText text);

/// @brief Writes a date the way the console does in this language, as in "30/12/2026", which
///        has 10 letters in all of them.
void FormatDsDate(char* text, u32 size, int year, int month, int day);

/// @brief Writes a letter as UTF-8, 1 to 3 bytes without a null after them, and returns how many.
u32 EncodeUtf8(u32 letter, char* text);
