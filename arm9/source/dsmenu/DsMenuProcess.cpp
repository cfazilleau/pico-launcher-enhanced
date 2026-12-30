#include "common.h"
#include <string.h>
#include <algorithm>
#include <nds/system.h>
#include <nds/arm9/cache.h>
#include <libtwl/dma/dmaNitro.h>
#include <libtwl/gfx/gfx.h>
#include <libtwl/gfx/gfxBackground.h>
#include <libtwl/gfx/gfxOam.h>
#include <libtwl/gfx/gfxPalette.h>
#include <libtwl/mem/memVram.h>
#include <libtwl/rtos/rtosIrq.h>
#include <libtwl/sys/sysPower.h>
#include "core/StringUtil.h"
#include "PicoLoaderProcess.h"
#include "backlightIpc.h"
#include "picoLoaderBootstrap.h"
#include "systemMenu/SystemGraphics.h"
#include "DsMenuProcess.h"

/// The paper is behind the 128 KB of the bitmap: its tiles first, then its map.
#define PAPER_VRAM          ((vu8*)GFX_BG_MAIN + 0x20000)
#define PAPER_MAP_OFFSET    0x1000

/// In the overlay canvas, and in the sprites 64 tiles for each 64x32.
#define OVERLAY_MESSAGE_Y    0
#define OVERLAY_SELECTOR_Y   32
#define OVERLAY_MESSAGE_SIZE (256 * 32)
#define OVERLAY_POPUP_Y      48
#define OVERLAY_BAR_Y        144
/// The sprites of the popup: one row of 64x64 and one of 64x32.
#define POPUP_TILE_HEIGHT    96

#define MESSAGE_Y           162
#define MESSAGE_HEIGHT      25
#define MESSAGE_FRAMES      100

/// Where the popup is, and how far below that it comes from. As in the DS menu.
#define POPUP_X             25
#define POPUP_Y             62
#define POPUP_WIDTH         206
#define POPUP_HEIGHT        67
#define POPUP_TRAVEL        136
#define BAR_Y               168
#define BAR_TRAVEL          24

/// Where the rows start to fade out.
#define FADE_START_Y        168
#define FADE_HEIGHT         24

static u8 sOverlayTiles[OVERLAY_MESSAGE_SIZE + 256] alignas(32);
static u8 sPopupTiles[256 * (POPUP_TILE_HEIGHT + 32)] alignas(32);

/// The fade values of the home screen for each line, nullptr on other pages.
static const u16* volatile sShownFadeTable = nullptr;

static void startFade()
{
    dma_ntrStopDirect(0);
    const u16* table = sShownFadeTable;
    if (!table)
        return;
    // one value for each line, written while the line before it ends
    REG_BLDALPHA = table[0];
    dma_ntrSetParams(0, &table[1], &REG_BLDALPHA,
        DMACNT_ENABLE | DMACNT_MODE_HBLANK | DMACNT_16BIT | DMACNT_REPEAT |
        DMACNT_SRC_MODE_INCREMENT | DMACNT_DST_MODE_FIXED | DMACNT_COUNT(1));
}

static void vblankIrq(u32 irqMask)
{
    // also when drawing takes longer than a frame: the dma would go on after the table
    startFade();
    VBlank::NotifyIrq();
}

DsMenuProcess::DsMenuProcess(IAppSettingsService& appSettingsService, IGameDataService& gameDataService)
    : _appSettingsService(appSettingsService)
    , _gameDataService(gameDataService)
    , _settings(appSettingsService.GetAppSettings().dsMenu)
    , _inputProvider(&_keyInputSource, &_touchInputSource)
    , _inputRepeater(&_inputProvider,
        InputKey::DpadLeft | InputKey::DpadRight | InputKey::DpadUp | InputKey::DpadDown | InputKey::L | InputKey::R,
        22, 6)
    , _fileTypes(appSettingsService.GetAppSettings())
    , _tileCache(&_ioTaskQueue, &_fileTypes)
    , _launcher(appSettingsService, gameDataService, _fileTypes, _ioTaskQueue)
    , _canvas(512, 256)
    , _overlay(256, 192)
{
    _pathToSelect[0] = 0;
    _message[0] = 0;
    _newCheatsPath[0] = 0;
    _input[0] = 0;
}

void DsMenuProcess::Exit()
{
    _exit = true;
}

void DsMenuProcess::Run()
{
    int backlightLevel = _appSettingsService.GetAppSettings().backlightLevel;
    if (backlightLevel >= 0)
        backlight_setLevel(backlightLevel);

    SystemGraphics::StartLoading();
    InitVram();
    rtos_setIrqFunc(RTOS_IRQ_VBLANK, vblankIrq);
    SystemGraphics::FinishLoading();
    InitDsMenuSounds();
    ApplyLook();
    _ioTaskQueue.StartThread(1, _ioTaskThreadStack, sizeof(_ioTaskThreadStack));

    // the session the last launch opened ends here, with the time the loader measured
    if (_gameDataService.CloseOpenSession(pload_getPlaySeconds()))
        _gameDataService.SaveAsync(&_ioTaskQueue);

    BuildItems();
    SnapView();
    StartScan(true);

    while (true)
    {
        Update();
        VBlank::Wait();
        VBlank();
        if (_exit && _screenFade == 16)
            break;
    }

    FinishSaving();
    _tileCache.Clear();
    _ioTaskQueue.StopThread();
    SystemGraphics::Unload();
    if (_usbWasConnected)
    {
        // for the launcher that starts over after this
        _library.reset();
        _appSettingsService.Reload();
        _gameDataService.Reload();
    }

    gProcessManager.SetupDefaultVBlankHandler();
    sShownFadeTable = nullptr;
    dma_ntrStopSafe(0);
    REG_BLDCNT = 0;
    REG_DISPCNT = 0x10000;
    REG_DISPCNT_SUB = 0x10000;
    REG_BG0HOFS = 0;
    REG_BG0VOFS = 0;
    REG_BG2HOFS = 0;
    REG_BG2VOFS = 0;
}

void DsMenuProcess::InitVram()
{
    REG_MASTER_BRIGHT = 0x4010;
    REG_MASTER_BRIGHT_SUB = 0x4010;
    REG_DISPCNT = 0;
    REG_DISPCNT_SUB = 0;
    mem_setVramAMapping(MEM_VRAM_AB_MAIN_BG_00000);
    mem_setVramBMapping(MEM_VRAM_AB_MAIN_BG_20000);
    mem_setVramCMapping(MEM_VRAM_C_SUB_BG_00000);
    mem_setVramDMapping(MEM_VRAM_D_SUB_OBJ_00000);
    mem_setVramEMapping(MEM_VRAM_E_MAIN_OBJ_00000);
    mem_setVramFMapping(MEM_VRAM_FG_LCDC);
    mem_setVramGMapping(MEM_VRAM_FG_LCDC);
    mem_setVramHMapping(MEM_VRAM_H_LCDC);
    mem_setVramIMapping(MEM_VRAM_I_LCDC);
    sys_setMainEngineToBottomScreen();

    InitPaper();
    // the bitmap: 512x256 in 256 colors, wrapping around
    REG_BG2CNT = (2 << 14) | (1 << 13) | (1 << 7) | 1;
    REG_BG2PA = 256;
    REG_BG2PB = 0;
    REG_BG2PC = 0;
    REG_BG2PD = 256;
    // the bitmap fades into the paper
    REG_BLDCNT = (1 << 2) | (1 << 6) | (1 << 8) | (1 << 13);

    _oam.Clear();
    _oam.Apply(GFX_OAM_MAIN);
    // extended bitmaps, the paper, the bitmap and sprites of 128 byte steps, with text
    // backgrounds from 0x20000 on
    REG_DISPCNT = 0x10005 | (1 << 4) | (2 << 20) | (1 << 8) | (1 << 10) | (1 << 12) | (2 << 24) | (2 << 27);
    _topScreen.InitVram();
}

/// The lines and dots repeat every 48 pixels, six tiles. The same as in the DS menu.
void DsMenuProcess::InitPaper()
{
    // in the last palette of 16, which no game icon uses: see Canvas::Icon
    static const u32 colors[3] = { 0xF8F8F8, 0xE0E0E0, 0xA8A8A8 };
    for (int tile = 0; tile < 36; tile++)
    {
        for (int y = 0; y < 8; y++)
        {
            u32 row = 0;
            for (int x = 0; x < 8; x++)
            {
                int pageX = tile % 6 * 8 + x, pageY = tile / 6 * 8 + y;
                int color = 1 + (pageY & 1);
                if (pageX >= 30 && pageX <= 32 && pageY >= 25 && pageY <= 29)
                    color = 1;
                if (pageX == 31 || pageY == 23 ||
                    (pageX >= 30 && pageX <= 32 && pageY >= 22 && pageY <= 24))
                    color = 3;
                row |= color << (x * 4);
            }
            *(vu32*)(PAPER_VRAM + tile * 32 + y * 4) = row;
        }
    }
    vu16* map = (vu16*)(PAPER_VRAM + PAPER_MAP_OFFSET);
    for (int y = 0; y < 32; y++)
    {
        for (int x = 0; x < 64; x++)
            map[(x >> 5) * 1024 + y * 32 + (x & 31)] = (y % 6 * 6 + x % 6) | (15 << 12);
    }
    REG_BG0CNT = (1 << 14) | (PAPER_MAP_OFFSET / 0x800 << 8) | 2;
    for (int i = 0; i < 3; i++)
    {
        u32 color = colors[i];
        u16 value = ((color >> 19) & 31) | (((color >> 11) & 31) << 5) | (((color >> 3) & 31) << 10);
        _canvas.SetFixedColor(15 * 16 + 1 + i, value);
    }
}

/// Takes over the language, name and color of the console, or those from the settings.
void DsMenuProcess::ApplyLook()
{
    // consoles from China and Korea have two more languages, which get English
    u32 language = _settings.language == DsMenuLanguage::Console ? PersonalData->language : (u32)_settings.language - 1;
    SetDsLanguage(language < (u32)DsLanguage::Count ? (DsLanguage)language : DsLanguage::English);
    _topScreen.SetUserName(_settings.nickname);
    _previewOutdated = true;
    _colors = DsMenuArt::SetColor(_settings.color < 0 ? PersonalData->theme : _settings.color);
    _topScreen.SetColors(_colors);
    _topScreen.SetSystemMenuNote(_settings.showSystemMenuNote);
    _overlay.ResetColors();
    _overlay.SetOrigin(0, 0);
    _overlay.Clear(0, 0, 256, 192);
    DsMenuArt::SelectorCorner(_overlay, 0, OVERLAY_SELECTOR_Y, _colors);
    _messageDrawn = false;
    _overlayChanged = true;
}

/// Nothing may still be on its way to the card when the launcher ends.
void DsMenuProcess::FinishSaving()
{
    if (_settingsSaveFrames > 0)
        SaveSettings();
    _ioTaskQueue.WaitForQueued();
    // a save that waited for the one still being written
    _gameDataService.SavePendingAsync(&_ioTaskQueue);
    _ioTaskQueue.WaitForQueued();
}

void DsMenuProcess::SaveSettings()
{
    _settingsSaveFrames = 0;
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        _appSettingsService.Save();
        return TaskResult<void>::Completed();
    });
}

void DsMenuProcess::StartScan(bool readIndex)
{
    if (_scanRunning)
    {
        // the one that runs may have missed what changed
        _scanAgain = true;
        return;
    }
    _scanRunning = true;
    _scanReadsIndex = readIndex;
    _newLibraryReady = false;
    _scanFailed = false;
    if (readIndex)
    {
        _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
        {
            f_chdir("/");
            if (f_getcwd(_root, sizeof(_root)) != FR_OK)
                strcpy(_root, "/");
            _newLibrary = std::make_unique<GameLibrary>();
            if (!_newLibrary->ReadIndex(_root, _settings.showHiddenFiles))
                _newLibrary.reset();
            _newLibraryReady = true;
            return TaskResult<void>::Completed();
        });
        return;
    }
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        u64 start = gTickCounter.GetValue();
        _newLibrary = std::make_unique<GameLibrary>();
        _scanFailed = !_newLibrary->Scan(_root, _fileTypes,
            _appSettingsService.GetAppSettings().saveLocation, _settings.showHiddenFiles);
        LOG_DEBUG("Card scan: %d entries in %d us\n", _newLibrary->GetCount(),
            (u32)TickCounter::TicksToMicroSeconds(gTickCounter.GetValue() - start));
        _newLibraryReady = true;
        return TaskResult<void>::Completed();
    });
}

/// Takes over a list that was read from the card.
void DsMenuProcess::UpdateLibrary()
{
    if (!_scanRunning || !_newLibraryReady || _launcher.IsStarting())
        return;
    _scanRunning = false;
    bool fromIndex = _scanReadsIndex;

    if (_newLibrary && !_scanFailed)
    {
        bool isSame = _library && _library->IsSameAs(*_newLibrary);
        // paths to keep across the change, since the numbers of the entries can change
        char selected[256] = "", folder[256] = "", saves[256] = "", target[256] = "";
        if (_library)
        {
            u32 entry;
            GetRow(_row, entry);
            if (entry != GameLibrary::NO_ENTRY)
                strcpy(selected, _library->GetPath(entry));
            if (_folder != GameLibrary::NO_ENTRY)
                strcpy(folder, _library->GetPath(_folder));
            if (_savesGame != GameLibrary::NO_ENTRY)
                strcpy(saves, _library->GetPath(_savesGame));
            if (_target != GameLibrary::NO_ENTRY)
                strcpy(target, _library->GetPath(_target));
        }
        else if (_settings.showFolders)
        {
            // the one that was open the last time
            strcpy(folder, _settings.folder);
        }
        // the index may still be written from the old one
        _ioTaskQueue.WaitForQueued();
        _library = std::move(_newLibrary);
        _countedGame = GameLibrary::NO_ENTRY;
        _libraryIsScanned = !fromIndex;
        if (!isSame)
        {
            _folder = folder[0] ? _library->Find(folder) : GameLibrary::NO_ENTRY;
            _target = target[0] ? _library->Find(target) : GameLibrary::NO_ENTRY;
            u32 savesGame = saves[0] ? _library->Find(saves) : GameLibrary::NO_ENTRY;
            _previewOutdated = true;
            if (savesGame == GameLibrary::NO_ENTRY || !_savesOpen)
                _savesOpen = false;
            _savesGame = savesGame;
            int oldRow = _row;
            BuildItems();
            if (_pathToSelect[0])
                SelectPath(_pathToSelect);
            else if (oldRow >= GetFirstItemRow() && selected[0])
                SelectPath(selected);
            // the list behind open saves has to be in place too, since they come next to it
            bool savesOpen = _savesOpen;
            _savesOpen = false;
            ScrollToSelection();
            _savesOpen = savesOpen;
            if (_savesOpen)
                OpenSaves(_savesGame);
            InvalidateHome();
            if (!fromIndex)
            {
                _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
                {
                    _library->WriteIndex(_settings.showHiddenFiles);
                    return TaskResult<void>::Completed();
                });
            }
        }
        _pathToSelect[0] = 0;
    }
    if (_scanFailed)
    {
        // what was there stays, or an empty list
        if (!_library)
            _library = std::make_unique<GameLibrary>();
        _newLibrary.reset();
        BuildItems();
        InvalidateHome();
        Say(DsText::ErrorReadGame);
    }
    if (fromIndex || _scanAgain)
    {
        _scanAgain = false;
        StartScan(false);
    }
}

void DsMenuProcess::MoveTo(int& value, int target)
{
    int distance = target - value;
    if (distance > -160 && distance < 160)
        value = target;
    else
        value += (int)((s64)distance * 87 / 256); // a list of thousands is too long for an int
}

void DsMenuProcess::Say(const char* text)
{
    StringUtil::Copy(_message, text, sizeof(_message));
    Canvas::FitText(_message, sizeof(_message), 220);
    _messageFrames = MESSAGE_FRAMES;
    _messageDrawn = false;
}

void DsMenuProcess::OpenPage(Page page)
{
    _page = page;
    _item = 0;
    _itemScroll = 0;
    // a pen that is still down belongs to the old page
    _touching = false;
    // the old page stays until it has faded to white
    _pageOpening = true;
}

/// Gets the canvas ready for a new page, when nothing is to be seen.
void DsMenuProcess::StartPage()
{
    _pageOpening = false;
    _pageChanged = true;
    _canvas.ResetColors();
    if (_page == Page::Home)
    {
        _canvas.SetOrigin(0, 0);
        _canvas.Clear(0, 0, 512, 256);
        InvalidateHome();
        ScrollToSelection();
        SnapView();
    }
}

void DsMenuProcess::Update()
{
    _gameDataService.SavePendingAsync(&_ioTaskQueue);
    UpdateLibrary();
    if (_settingsSaveFrames > 0 && --_settingsSaveFrames == 0)
        SaveSettings();
    if (_operation != Operation::None && _operationDone)
        FinishOperation();

    if (_launcher.IsStarting())
    {
        DsText error;
        if (!_launcher.Update(error))
        {
            if (_launchIsApp && error == DsText::ErrorGameGone)
            {
                // no dump of it on the card, so it is the console's own that is needed
                StartSystemMenu(_appIsPictoChat ? SystemMenu::App::PictoChat : SystemMenu::App::DownloadPlay);
            }
            else
            {
                PlaySound(DsMenuSound::Refuse);
                OpenPage(Page::Home);
                Say(error);
            }
        }
        else if (_launcher.IsReady() && !_exit && !_pageOpening && _pageFade == 0)
        {
            gProcessManager.Goto<PicoLoaderProcess>();
        }
    }

    if (_systemMenu)
        UpdateSystemMenu();

    if (!_exit && !_pageOpening && _pageFade < 12)
    {
        UpdateTouch();
        if (_popupOpen)
            HandlePopupKeys();
        else if (_page == Page::Home)
            HandleHomeKeys();
        else
            HandlePageKeys();
    }

    if (_pageOpening && _pageFade == 16)
        StartPage();
    if (!_pageOpening)
    {
        _oam.Clear();
        if (_page == Page::Home)
            UpdateHome();
        else
            UpdatePage();
        DrawOverlay();
        _shownPage = _page;
    }
    UpdatePreview();
    if (_topScreen.Update())
        PlaySound(DsMenuSound::Tick);
}

void DsMenuProcess::UpdateTouch()
{
    Point point;
    if (_inputRepeater.Triggered(InputKey::Touch) && _inputRepeater.GetCurrentTouchPoint(point))
    {
        _touching = true;
        _dragged = false;
        _swiped = false;
        _touchStart = point;
        _touchPoint = point;
        _touchScroll = _page != Page::Home ? _itemScroll : _savesOpen ? _savesScroll : _scroll;
    }
    else if (_touching && _inputRepeater.GetCurrentTouchPoint(point))
    {
        _touchPoint = point;
        if (_page == Page::Home && !_popupOpen)
            HandleDrag();
        else if (!_popupOpen)
            HandlePageDrag();
    }
    else if (_touching && !_inputRepeater.Current(InputKey::Touch))
    {
        _touching = false;
        if (_popupOpen)
        {
            HandlePopupTap(_touchStart);
        }
        else if (_page != Page::Home)
        {
            if (!_dragged)
                HandlePageTap(_touchStart);
        }
        else if (_dragged)
        {
            // stops on a whole row, with the selection in view
            if (_savesOpen)
            {
                _savesScroll = (_savesScroll + ROW_HEIGHT / 2) / ROW_HEIGHT * ROW_HEIGHT;
                int first = _savesScroll / ROW_HEIGHT;
                _savesRow = std::clamp(_savesRow, first, first + 2);
            }
            else
            {
                _scroll = (_scroll + ROW_HEIGHT / 2) / ROW_HEIGHT * ROW_HEIGHT;
                int first = _scroll / ROW_HEIGHT + 1;
                _row = std::clamp(_row, first, std::min(first + 2, GetRowCount() - 1));
                _column = 0;
            }
        }
        else if (!_swiped)
        {
            HandleHomeTap(_touchStart);
        }
    }
}

/// Fades the rows out at the bottom, and at the top as far as something scrolled away
/// there: at the start of the page nothing is above the buttons.
void DsMenuProcess::UpdateFade(int topAmount)
{
    if (topAmount == _fadeTopAmount)
        return;
    _fadeTopAmount = topAmount;
    // the other one is still being read for the screen
    _fadeTableToShow ^= 1;
    u16* table = _fadeTables[_fadeTableToShow];
    for (int y = 0; y < 192; y++)
    {
        int paper = 0;
        if (y >= FADE_START_Y)
            paper = ((y - FADE_START_Y + 1) * 16 + 12) / FADE_HEIGHT;
        else if (y < FADE_HEIGHT)
            paper = ((FADE_HEIGHT - y) * 16 + 12) / FADE_HEIGHT * topAmount / FADE_HEIGHT;
        table[y] = (16 - paper) | (paper << 8);
    }
    table[192] = 16;
    DC_FlushRange(table, sizeof(_fadeTables[0]));
}

/// Four corners around the rectangle, over everything.
void DsMenuProcess::DrawSelector(const Rect& rect, bool scrolls)
{
    int target[4] = { rect.x * 256, rect.y * 256, rect.width * 256, rect.height * 256 };
    for (int i = 0; i < 4; i++)
        MoveTo(_selector[i], target[i]);
    int left = (_selector[0] + 128) >> 8, top = (_selector[1] + 128) >> 8;
    int right = (_selector[0] + _selector[2] + 128) >> 8, bottom = (_selector[1] + _selector[3] + 128) >> 8;
    // the popup has buttons of its own
    if (_popupOpen)
        return;
    if (scrolls)
    {
        int viewX = (_viewX + 128) >> 8, viewY = (_viewY + 128) >> 8;
        left -= viewX;
        right -= viewX;
        top -= viewY;
        bottom -= viewY;
    }
    for (int i = 0; i < 4; i++)
    {
        int x = i & 1 ? right - 16 : left;
        int y = i & 2 ? bottom - 16 : top;
        if (x <= -16 || x >= 256 || y <= -16 || y >= 192)
            continue;
        gfx_oam_entry_t* oam = _oam.AllocOams(1);
        oam->attr0 = GFX_OAM_ATTR0_Y(y) | GFX_OAM_ATTR0_PLTT256 | GFX_OAM_ATTR0_SHAPE_16_16;
        oam->attr1 = GFX_OAM_ATTR1_X(x) | GFX_OAM_ATTR1_SIZE_16_16 |
            (i & 1 ? GFX_OAM_ATTR1_HFLIP : 0) | (i & 2 ? GFX_OAM_ATTR1_VFLIP : 0);
        oam->attr2 = OVERLAY_MESSAGE_SIZE / 128;
    }
}

void DsMenuProcess::DrawOverlay()
{
    UpdatePopup();
    if (_messageFrames > 0)
    {
        _messageFrames--;
        if (!_messageDrawn)
        {
            _messageDrawn = true;
            _overlayChanged = true;
            _overlay.Clear(0, OVERLAY_MESSAGE_Y, 256, 32);
            // as wide as the text needs, and never narrower than it is high
            int width = std::max(Canvas::MeasureText(_message) + 28, 41) | 1;
            DsMenuArt::Panel(_overlay, 128 - width / 2, OVERLAY_MESSAGE_Y, width, MESSAGE_HEIGHT);
            _overlay.TextCentered(129, OVERLAY_MESSAGE_Y + 8, _message, 0xF8F8F8);
        }
        // comes up from the edge of the screen and goes back there
        int moving = std::min(_messageFrames, MESSAGE_FRAMES - 1 - _messageFrames);
        AddOverlaySprites(std::max(MESSAGE_Y, 192 - moving * 4), 0, false);
    }

    // done here, to have more of the vblank for the rows
    if (_overlayChanged)
    {
        for (int i = 0; i < 4; i++)
            _overlay.CopyAsTiles(i * 64, OVERLAY_MESSAGE_Y, 8, 4, sOverlayTiles + i * 64 * 32);
        _overlay.CopyAsTiles(0, OVERLAY_SELECTOR_Y, 2, 2, sOverlayTiles + OVERLAY_MESSAGE_SIZE);
        DC_FlushRange(sOverlayTiles, sizeof(sOverlayTiles));
    }
}

/// Asks something in a panel that comes up from below, as the DS menu does. What is behind
/// it stays.
void DsMenuProcess::OpenPopup(const char* line1, const char* line2, const char* line3)
{
    _overlay.Clear(0, OVERLAY_POPUP_Y, 256, POPUP_TILE_HEIGHT);
    DsMenuArt::Panel(_overlay, POPUP_X, OVERLAY_POPUP_Y, POPUP_WIDTH, POPUP_HEIGHT);
    const char* lines[3] = { line1, line2, line3 };
    int count = line3 ? 3 : 2;
    for (int i = 0; i < count; i++)
    {
        char text[256];
        StringUtil::Copy(text, lines[i], sizeof(text));
        Canvas::FitText(text, sizeof(text), POPUP_WIDTH - 14);
        _overlay.TextCentered(128, OVERLAY_POPUP_Y + 35 - count * 6 + i * 12, text, 0xF8F8F8);
    }
    _overlay.SetOrigin(0, OVERLAY_BAR_Y - BAR_Y);
    DsMenuArt::BottomBar(_overlay, _colors, GetDsText(DsText::CancelHint), GetDsText(DsText::YesHint), 0x000000);
    _overlay.SetOrigin(0, 0);

    u8* tiles = sPopupTiles;
    for (int i = 0; i < 4; i++, tiles += 64 * 64)
        _overlay.CopyAsTiles(i * 64, OVERLAY_POPUP_Y, 8, 8, tiles);
    for (int i = 0; i < 4; i++, tiles += 64 * 32)
        _overlay.CopyAsTiles(i * 64, OVERLAY_POPUP_Y + 64, 8, 4, tiles);
    for (int i = 0; i < 4; i++, tiles += 64 * 32)
        _overlay.CopyAsTiles(i * 64, OVERLAY_BAR_Y, 8, 4, tiles);
    DC_FlushRange(sPopupTiles, sizeof(sPopupTiles));
    _popupChanged = true;
    _popupOpen = true;
    _popupOffset = POPUP_TRAVEL;
    _barOffset = BAR_TRAVEL;
}

void DsMenuProcess::UpdatePopup()
{
    if (_popupOpen)
    {
        _popupOffset = std::max(_popupOffset - 8, 0);
        _barOffset = std::max(_barOffset - 2, 0);
    }
    else
    {
        _popupOffset = std::min(_popupOffset + 8, POPUP_TRAVEL);
        _barOffset = std::min(_barOffset + 2, BAR_TRAVEL);
    }
    int firstTile = sizeof(sOverlayTiles) / 128;
    AddOverlaySprites(POPUP_Y + _popupOffset, firstTile, true);
    AddOverlaySprites(POPUP_Y + 64 + _popupOffset, firstTile + 256 * 64 / 128, false);
    AddOverlaySprites(BAR_Y + _barOffset, firstTile + 256 * POPUP_TILE_HEIGHT / 128, false);
}

/// A row of four sprites, 64x64 or 64x32, as wide as the screen.
void DsMenuProcess::AddOverlaySprites(int y, int firstTile, bool isTall)
{
    if (y >= 192)
        return;
    gfx_oam_entry_t* oam = _oam.AllocOams(4);
    for (int i = 0; i < 4; i++)
    {
        oam[i].attr0 = GFX_OAM_ATTR0_Y(y) | GFX_OAM_ATTR0_PLTT256 |
            (isTall ? GFX_OAM_ATTR0_SHAPE_64_64 : GFX_OAM_ATTR0_SHAPE_64_32);
        oam[i].attr1 = GFX_OAM_ATTR1_X(i * 64) | (isTall ? GFX_OAM_ATTR1_SIZE_64_64 : GFX_OAM_ATTR1_SIZE_64_32);
        oam[i].attr2 = firstTile + i * 64 * (isTall ? 64 : 32) / 128;
    }
}

void DsMenuProcess::VBlank()
{
    _inputProvider.Sample();
    _inputRepeater.Update();
    _oam.Apply(GFX_OAM_MAIN);

    int viewX = 0, viewY = 0;
    if (_shownPage == Page::Home)
    {
        viewX = _homeX + ((_viewX + _slide + 128) >> 8);
        viewY = _homeTop + ((_viewY + 128) >> 8);
        sShownFadeTable = _fadeTables[_fadeTableToShow];
        startFade();
    }
    else
    {
        sShownFadeTable = nullptr;
        startFade();
        REG_BLDALPHA = 16;
    }
    REG_BG2X = (viewX & 511) << 8;
    REG_BG2Y = (viewY & 255) << 8;
    // the squares line up with the tiles on both halves
    REG_BG0HOFS = ((viewX * 240 / 256 % 48) + 48) % 48;
    REG_BG0VOFS = ((viewY % 48) + 48) % 48;

    if (_exit || _fadeToWhite)
    {
        if (_screenFade < 16)
            _screenFade++;
    }
    else if (_screenFade > 0)
    {
        _screenFade--;
    }
    if (_pageOpening)
        _pageFade = std::min(_pageFade + 4, 16);
    else if (_pageFade > 0)
        _pageFade -= 2;
    REG_MASTER_BRIGHT = 0x4000 | std::max(_pageFade, _screenFade);
    REG_MASTER_BRIGHT_SUB = 0x4000 | _screenFade;

    _canvas.Upload(GFX_BG_MAIN, GFX_PLTT_BG_MAIN);
    if (_overlayChanged || _popupChanged)
        UploadOverlay();
    _topScreen.VBlank();
}

void DsMenuProcess::UploadOverlay()
{
    if (_overlayChanged)
        dma_ntrCopy32(3, sOverlayTiles, GFX_OBJ_MAIN, sizeof(sOverlayTiles));
    if (_popupChanged)
        dma_ntrCopy32(3, sPopupTiles, (vu8*)GFX_OBJ_MAIN + sizeof(sOverlayTiles), sizeof(sPopupTiles));
    _overlayChanged = false;
    _popupChanged = false;
    DC_FlushRange(_overlay.GetPaletteData(), 512);
    dma_ntrCopy32(3, _overlay.GetPaletteData(), GFX_PLTT_OBJ_MAIN, 512);
}

void DsMenuProcess::PlaySound(DsMenuSound sound)
{
    if (_settings.sounds)
        PlayDsMenuSound(sound);
}
