#pragma once
#include <memory>
#include "core/task/TaskQueue.h"
#include "gui/OamManager.h"
#include "gui/input/InputRepeater.h"
#include "gui/input/PadInputSource.h"
#include "gui/input/SampledInputProvider.h"
#include "gui/input/TouchInputSource.h"
#include "romBrowser/FileType/ExtensionFileTypeProvider.h"
#include "services/gamedata/IGameDataService.h"
#include "services/process/IProcess.h"
#include "services/settings/IAppSettingsService.h"
#include "Canvas.h"
#include "DsMenuArt.h"
#include "DsMenuSounds.h"
#include "DsMenuText.h"
#include "usbDriveIpc.h"
#include "DsMenuTopScreen.h"
#include "FileOperations.h"
#include "GameLauncher.h"
#include "GameLibrary.h"
#include "SaveCheats.h"
#include "systemMenu/SystemMenu.h"
#include "TileCache.h"

/// @brief The home screen that looks like the menu of the DS.
///
///        The touch screen is one 512x256 bitmap that wraps around. The page with the
///        games is on its left half, the saves of a game on the other, and
///        scrolling moves the whole bitmap over a background with the lines and dots.
///        Only the rows that come into view are drawn. The other pages, like the
///        settings, are drawn whole in the same bitmap.
///
///        DsMenuHome.cpp has the page with the games and saves, DsMenuPages.cpp the
///        other pages, with DsMenuInfo.cpp, DsMenuKeyboard.cpp and DsMenuUsbDrive.cpp, DsMenuProcess.cpp the rest.
class alignas(32) DsMenuProcess : public IProcess
{
public:
    DsMenuProcess(IAppSettingsService& appSettingsService, IGameDataService& gameDataService);

    void Run() override;
    void Exit() override;

private:
    enum class Page { Home, Settings, Info, UsbDrive, File, Move, Keyboard, Cheats, Working, Starting };
    /// @brief The lines of the settings page. The texts that describe them are in the same order.
    enum SettingItem
    {
        LAST_GAME_ITEM, APPS_ITEM, FOLDERS_ITEM, HIDDEN_FILES_ITEM, SORT_ITEM, SOUNDS_ITEM, LANGUAGE_ITEM,
        KEYBOARD_ITEM, NICKNAME_ITEM, COLOR_ITEM, NOTE_ITEM, SETTING_COUNT,
        /// @brief After the settings.
        INFO_ITEM = SETTING_COUNT,
        /// @brief Only with a DSpico.
        USB_DRIVE_ITEM
    };
    enum class RowType { Buttons, LastGame, Apps, Folder, Game, Message };
    enum class Question { Restart, PowerOff, Delete, DeleteSave, StopUsbDrive };
    enum class Operation { None, Rename, Move, Delete, NewFolder, RenameSave, DeleteSave, Nickname };

    struct Rect
    {
        int x, y, width, height;
    };

    enum class KeyType : u8 { Letter, Hiragana, Katakana, Voiced, HalfVoiced, Small, Space, Erase, Caps, Shift, Cancel, Confirm };

    /// @brief A key of the keyboard.
    struct Key
    {
        KeyType type;
        u8 x, y, width, height;
        /// @brief Starts with the letter to type, and goes on with those of the next keys.
        const char* text;
    };

    struct DrawnRow
    {
        int row;
        /// @brief Whether it still waits for its icon and title.
        bool isWaiting;
    };

    /// @brief Rows this far apart use the same lines of the bitmap.
    static constexpr int MAX_DRAWN_ROWS = 5;
    static constexpr int ROW_HEIGHT = 48;
    static constexpr int SAVES_X = 256;
    static constexpr int LIST_ROWS = 6;
    static constexpr u32 INPUT_LENGTH = 256;
    static constexpr int MAX_KEYS = 64;
    static constexpr int MAX_CHEAT_LEVELS = 4;

    IAppSettingsService& _appSettingsService;
    IGameDataService& _gameDataService;
    DsMenuSettings& _settings;

    // all tasks use members after these, so they are waited for in Run
    TaskQueue<32, sizeof(TaskBase) + 32> _ioTaskQueue;
    /// @brief 4 KB, as in App: FatFs puts its long name buffer on this stack in every call.
    u32 _ioTaskThreadStack[4096 / 4];

    PadInputSource _keyInputSource;
    TouchInputSource _touchInputSource;
    SampledInputProvider _inputProvider;
    InputRepeater _inputRepeater;

    ExtensionFileTypeProvider _fileTypes;
    TileCache _tileCache;
    GameLauncher _launcher;

    Canvas _canvas;
    /// @brief What is over the page, as sprites: the message at the bottom, the corner of
    ///        the selector, and the popup with its buttons.
    Canvas _overlay;
    OamManager _oam;
    DsMenuTopScreen _topScreen;
    DsMenuColors _colors = {};

    // ---- the list of games ----
    std::unique_ptr<GameLibrary> _library;
    std::unique_ptr<GameLibrary> _newLibrary;
    volatile bool _newLibraryReady = false;
    volatile bool _scanFailed = false;
    /// @brief Whether _library is what is on the card, and not the list of last time.
    bool _libraryIsScanned = false;
    bool _scanRunning = false;
    /// @brief Whether that is the list of last time being read, before the real scan.
    bool _scanReadsIndex = false;
    bool _scanAgain = false;
    char _root[16];
    /// @brief The path to go to when the scan is done, "" to stay.
    char _pathToSelect[256];

    // ---- home ----
    Page _page = Page::Home;
    std::unique_ptr<u16[]> _items;
    u32 _itemCount = 0;
    u32 _folder = GameLibrary::NO_ENTRY;
    /// @brief The frames until the settings are saved, 0 for never.
    int _settingsSaveFrames = 0;
    u32 _lastGame = GameLibrary::NO_ENTRY;
    int _row = 1;
    int _column = 0;
    int _scroll = 0;
    /// @brief Whether the saves of _savesGame are shown, or still slide out.
    bool _savesOpen = false;
    u32 _savesGame = GameLibrary::NO_ENTRY;
    /// @brief The game on the top screen below the clock, NO_ENTRY for none.
    u32 _previewGame = GameLibrary::NO_ENTRY;
    bool _settingsPreviewShown = false;
    /// @brief The setting that is described there.
    int _previewSetting = 0;
    bool _previewOutdated = false;
    int _savesTop = 0;
    int _savesRow = 0;
    int _savesScroll = 0;
    u8 _saveSlots[IGameDataService::kMaxSaveSlot + 2];
    int _saveCount = 0;
    int _newSaveSlot = 0;
    // where things are on the screen now, moving to where they should be. 1/256 pixels
    int _viewX = 0;
    int _viewY = 0;
    /// @brief The half of the bitmap the games are in, 0 or 256. The saves are in the other
    ///        one, and so is the old list while another folder slides in.
    int _homeX = 0;
    /// @brief Where the page starts in the bitmap, a multiple of the squares of the paper.
    ///        It makes the rows of two folders level while one slides in.
    int _homeTop = 0;
    /// @brief How far the page still has to slide to the open folder.
    int _slide = 0;
    int _slideFade = 0;
    int _selector[4];
    DrawnRow _drawnRows[2][MAX_DRAWN_ROWS + 1];
    int _drawnRowCount[2] = {};

    // ---- the other pages ----
    /// @brief What the file pages are about.
    u32 _target = GameLibrary::NO_ENTRY;
    /// @brief The save the file menu was opened on, -1 for none.
    int _targetSlot = -1;
    int _item = 0;
    int _itemScroll = 0;
    bool _pageChanged = true;
    /// @brief Whether the text and the keys on the keyboard page have to be drawn again.
    bool _inputChanged = false;
    /// @brief The keys there are now. _item is the selected one.
    Key _keys[MAX_KEYS];
    int _keyCount = 0;
    /// @brief Which page of keys: letters, letters with accents, Japanese letters, or signs.
    int _keyTab = 0;
    bool _shift = false;
    bool _caps = false;
    bool _katakana = false;
    /// @brief The key below the stylus, -1 for none, and for how many frames.
    int _heldKey = -1;
    int _heldFrames = 0;
    char _input[INPUT_LENGTH];
    Question _question = Question::PowerOff;
    enum class UsbActivity { Idle, Writing, Reading, Error };
    static constexpr int USB_HISTORY_LENGTH = 47;
    u32 _usbState = 0;
    /// @brief The free space is still being read. _usbPrepared says when that is done.
    bool _usbPreparing = false;
    vu8 _usbPrepared = false;
    usb_drive_data_t _usbData;
    /// @brief The size of a cluster, 0 when the free space isn't known.
    u32 _usbClusterBlocks = 0;
    UsbActivity _usbActivity = UsbActivity::Idle;
    u32 _usbFrames = 0;
    u32 _usbIdleFrames = 0;
    u32 _usbErrorFrames = 0;
    u32 _usbSeconds = 0;
    /// @brief The counts a frame ago, and when the last second began.
    u32 _usbLastBlocks[2] = {};
    u32 _usbSecondBlocks[2] = {};
    u32 _usbLastErrors = 0;
    /// @brief The KB of each second, the newest last. Below 0 is what went to the PC.
    s16 _usbHistory[USB_HISTORY_LENGTH] = {};
    int _usbSpeed = 0;
    /// @brief The PC may have changed the card, so the launcher has to start over.
    bool _usbWasConnected = false;
    // ---- the info page, what the io thread reads from the card for it ----
    vu32 _infoRead = 0;
    /// @brief How many times it was asked for. It is there when _infoRead is the same.
    u32 _infoAsked = 0;
    bool _infoShown = false;
    u32 _infoLoaderVersion = 0;
    bool _infoLoaderIsEnhanced = false;
    /// @brief The size of the card and what is free, in KB. 0 for a card that can't be read.
    u32 _infoCardSize = 0;
    u32 _infoCardFree = 0;
    /// @brief The last line of the log, "" for none.
    char _infoError[64];
    bool _settingsChanged = false;
    bool _hiddenFilesChanged = false;
    bool _appIsPictoChat = false;
    bool _launchIsApp = false;
    /// @brief Set while the console's own menu is being started.
    std::unique_ptr<SystemMenu> _systemMenu;
    SystemMenu::App _systemMenuApp = SystemMenu::App::Menu;
    bool _systemMenuUnpacking = false;
    bool _fadeToWhite = false;
    volatile bool _systemMenuDone = false;
    volatile bool _systemMenuWorks = false;
    std::unique_ptr<u16[]> _folders;
    int _folderCount = 0;

    std::unique_ptr<GameCheats> _cheats;
    volatile u32 _cheatsRead = 0;
    /// @brief How many times cheats were asked for. They are read when _cheatsRead is there too.
    u32 _cheatsAsked = 0;
    bool _cheatsChanged = false;
    /// @brief Whether _cheats is for this thread: the io thread is done with it.
    bool _cheatsShown = false;
    const CheatEntry* _cheatCategories[MAX_CHEAT_LEVELS];
    /// @brief The category that was opened on each level, to go back to.
    int _cheatItems[MAX_CHEAT_LEVELS];
    int _cheatLevel = 0;

    Operation _operation = Operation::None;
    /// @brief What the keyboard is for.
    Operation _operationToName = Operation::None;
    volatile bool _operationDone = false;
    DsText _operationResult = DsText::Done;
    char _oldPath[256];
    char _newPath[256];
    FileOperations::Item _operationItem;
    /// @brief The game data and the pictures go by the file name, without the folder.
    ///        With the same name in two folders they stay as they are.
    bool _sameNameElsewhere = false;

    // ---- the cheats of each save ----
    u32 _cheatSlot = 0;
    /// @brief The save the cheats are being written for. Other cheats can be open already.
    char _writtenCheatsPath[256];
    u32 _writtenCheatsSlot = 0;
    char _cheatSaveName[GameSaveInfo::kMaxNameBytes + 24];
    bool _cheatsAreNew = false;
    volatile bool _cheatsFailed = false;
    /// @brief The new save that got cheats before its first start.
    char _newCheatsPath[256];
    u32 _newCheatsSlot = 0;
    /// @brief The game whose saves _cheatCounts is for.
    u32 _countedGame = GameLibrary::NO_ENTRY;
    u32 _cheatCounts[SaveCheats::SLOT_COUNT];
    char _countPath[256];
    int _countNewSlot = -1;
    bool _countRunning = false;
    volatile bool _countDone = false;

    // ---- the frame ----
    u16 _fadeTables[2][192 + 16] alignas(32);
    int _fadeTableToShow = 0;
    int _fadeTopAmount = -1;
    int _pageFade = 16;
    /// @brief Whether _page isn't drawn yet, with the one before it still fading out.
    bool _pageOpening = false;
    Page _shownPage = Page::Home;
    int _screenFade = 16;
    char _message[96];
    int _messageFrames = 0;
    bool _messageDrawn = false;
    bool _overlayChanged = true;
    bool _popupOpen = false;
    bool _popupChanged = false;
    /// @brief How far the popup and the bar with its buttons are below their places.
    int _popupOffset = 1000;
    int _barOffset = 1000;
    volatile bool _exit = false;

    bool _touching = false;
    bool _dragged = false;
    bool _swiped = false;
    Point _touchStart;
    Point _touchPoint;
    int _touchScroll = 0;

    // DsMenuProcess.cpp
    void InitVram();
    void InitPaper();
    void Update();
    void VBlank();
    void ApplyLook();
    void StartScan(bool readIndex);
    void UpdateLibrary();
    void UpdateTouch();
    void UpdateFade(int topAmount);
    void DrawOverlay();
    void OpenPopup(const char* line1, const char* line2, const char* line3);
    void UpdatePopup();
    void AddOverlaySprites(int y, int firstTile, bool isTall);
    void UploadOverlay();
    void DrawSelector(const Rect& rect, bool scrolls);
    void Say(const char* text);
    void Say(DsText text) { Say(GetDsText(text)); }
    void OpenPage(Page page);
    void StartPage();
    void PlaySound(DsMenuSound sound);
    void SaveSettings();
    void FinishSaving();
    static void MoveTo(int& value, int target);

    // DsMenuHome.cpp
    void BuildItems();
    void FindLastGame();
    void SelectPath(const char* path);
    int GetRowCount() const;
    int GetFirstItemRow() const;
    RowType GetRow(int row, u32& entry) const;
    static int GetRowTop(int row) { return row == 0 ? -24 : 24 + ROW_HEIGHT * (row - 1); }
    static int GetRowAt(int y) { return y < 24 ? 0 : 1 + (y - 24) / ROW_HEIGHT; }
    int GetMaxScroll() const;
    void ScrollToSelection();
    void InvalidateHome();
    void SnapView();
    void ClearOtherHalf();
    void UpdateHome();
    void UpdatePreview();
    void UpdateRows(int half, int firstRow, int lastRow);
    bool DrawHomeRow(int row);
    bool DrawSaveRow(int row);
    bool DrawGameTile(int x, int y, u32 entry, u32 paletteSlot, bool showArrow);
    void DrawTileText(int x, int y, const char* line1, const char* line2, const char* line3, bool isDim);
    void DrawButtons(int y);
    Rect GetHomeSelection() const;
    void HandleHomeKeys();
    void HandleSavesKeys();
    void HandleHomeTap(const Point& point);
    void HandleDrag();
    void ActivateRow();
    u32 GetLastSlot(u32 game) const;
    bool IsNewSave(u32 game, u32 slot) const;
    void GetSaveName(u32 game, u32 slot, char* name, u32 size) const;
    void UpdateCheatCounts();
    void OpenSaves(u32 game);
    void CloseSaves();
    void JumpToLetter(int direction);
    void LaunchGame(u32 game, int saveSlot);
    void OpenApp(bool pictoChat);
    void StartSystemMenu(SystemMenu::App app);
    void UpdateSystemMenu();
    void OpenFolder(u32 folder);
    void LeaveFolder();
    void StartSlide(int direction);
    void ChangeBrightness();

    // DsMenuPages.cpp
    void UpdatePage();
    void HandlePageKeys();
    void HandlePageDrag();
    void HandlePageTap(const Point& point);
    void DrawPage();
    void DrawTitle(const char* title, const char* hint1, const char* hint2);
    bool DrawListRow(int item, int& y);
    void DrawListBar(int count);
    Rect GetPageSelection() const;
    void MoveInList(int count);
    void ShowItem();
    void GoBack();
    static int GetSettingCount();
    static DsText GetSettingName(int item);
    void DrawSettings();
    void ChangeSetting(int direction);
    void CloseSettings();
    void ReturnToSettings(int item);

    void OpenInfo();
    void DrawInfo();
    void DrawInfoLine(int line, const char* name, const char* text);

    void OpenUsbDrive();
    void UpdateUsbDrive();
    void UpdateUsbTraffic();
    void DrawUsbDrive();
    void DrawUsbDots();
    void DrawUsbNumbers();
    void ShowUsbPreview();
    void OpenFileMenu(u32 entry, int saveSlot);
    void DrawFileMenu();
    void ActivateFileMenu();
    void DrawSaveMenu();
    void ActivateSaveMenu();
    void ToggleMark(bool isFavorite);
    bool GetSaveDate(u32 game, u32 slot, char* text) const;
    bool IsProtected(u32 entry) const;
    /// @brief Whether deleting a game deletes its save. The one of an emulator's game stays,
    ///        as in the original browser: a save with that name may be for another game.
    bool IsSaveDeleted(u32 game) const;
    void OpenMove();
    void DrawMove();
    void MoveToFolder();
    void OpenKeyboard(Operation operation);
    void AddKey(KeyType type, int x, int y, int width, const char* text);
    void LayOutKeys();
    int FindKey(const Point& point) const;
    int FindKeyInNextRow(int direction) const;
    int FindKeyInRow(int direction) const;
    void DrawInput();
    void DrawKeySelector(const Key& key);
    void DrawKeys();
    void DrawKeyboardButton(const Key& key, bool isOn);
    void DrawKeyboard();
    const char* GetInputExtension() const;
    DsMenuKeyboard GetKeyboard() const;
    void DrawKanaKey(const Key& key, u32 color);
    void HandleKeyboardKeys();
    void UpdateHeldKey();
    void HandleKeyboardTap();
    void OpenKeyTab(int tab);
    void PressKey(int index);
    void Type(const char* letter);
    void ChangeKana(KeyType type);
    void EraseLetter();
    void FinishKeyboard();
    void OpenCheats(u32 game, u32 slot);
    int GetCheatCount() const;
    void DrawCheats();
    void TurnCheatsOff();
    void ActivateCheat();
    void CloseCheats();
    void OpenQuestion(Question question);
    void HandlePopupKeys();
    void HandlePopupTap(const Point& point);
    void AnswerQuestion(bool isYes);
    void DrawStarting();
    void StartRename(Operation operation, u32 folder, const char* name);
    void StartOperation(Operation operation);
    void FinishOperation();
};
