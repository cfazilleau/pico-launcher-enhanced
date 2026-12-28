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
#include "App.h"
#include "PicoLoaderProcess.h"
#include "backlightIpc.h"
#include "picoLoaderBootstrap.h"
#include "DsMenuProcess.h"

/// The paper is behind the 128 KB of the bitmap: its tiles first, then its map.
#define PAPER_VRAM          ((vu8*)GFX_BG_MAIN + 0x20000)
#define PAPER_MAP_OFFSET    0x1000

/// In the overlay canvas, and in the sprites 64 tiles for each 64x32.
#define OVERLAY_BUTTONS_Y   0
#define OVERLAY_MESSAGE_Y   32
#define OVERLAY_SELECTOR_Y  64
#define OVERLAY_ROW_SIZE    (256 * 32)

/// The message bar covers the bottom 19 lines.
#define MESSAGE_Y           173
#define MESSAGE_FRAMES      100

/// Where the rows start to fade out.
#define FADE_START_Y        168
#define FADE_HEIGHT         24

static u8 sOverlayTiles[OVERLAY_ROW_SIZE * 2 + 256] alignas(32);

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
    , _overlay(256, 96)
{
    _pathToSelect[0] = 0;
    _message[0] = 0;
    _coverPath[0] = 0;
    _input[0] = 0;
}

void DsMenuProcess::Exit()
{
    _exit = true;
}

void DsMenuProcess::Leave(ExitTo exitTo)
{
    _exitTo = exitTo;
    if (exitTo == ExitTo::Loader)
        gProcessManager.Goto<PicoLoaderProcess>();
    else
        gProcessManager.Goto<App>();
}

void DsMenuProcess::Run()
{
    int backlightLevel = _appSettingsService.GetAppSettings().backlightLevel;
    if (backlightLevel >= 0)
        backlight_setLevel(backlightLevel);

    InitDsMenuSounds();
    InitVram();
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

    // a save that waited for the one still being written
    _ioTaskQueue.WaitForQueued();
    _gameDataService.SavePendingAsync(&_ioTaskQueue);
    _ioTaskQueue.WaitForQueued();
    _tileCache.Clear();
    _ioTaskQueue.StopThread();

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

/// The lines and dots repeat every 48 pixels, six tiles.
void DsMenuProcess::InitPaper()
{
    // in the last palette of 16, which no game icon uses: see Canvas::Icon
    static const u32 colors[4] = { 0xF2F3F7, 0xE6E8EF, 0xB9BFCD, 0x8D95A8 };
    for (int tile = 0; tile < 36; tile++)
    {
        for (int y = 0; y < 8; y++)
        {
            u32 row = 0;
            for (int x = 0; x < 8; x++)
            {
                int pageX = tile % 6 * 8 + x, pageY = tile / 6 * 8 + y;
                int color = 1 + (pageY & 1);
                if (pageX == 31 || pageY == 23)
                    color = 3;
                if (pageX >= 30 && pageX <= 32 && pageY >= 22 && pageY <= 24)
                    color = 4;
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
    for (int i = 0; i < 4; i++)
    {
        u32 color = colors[i];
        u16 value = ((color >> 19) & 31) | (((color >> 11) & 31) << 5) | (((color >> 3) & 31) << 10);
        _canvas.SetFixedColor(15 * 16 + 1 + i, value);
    }
}

/// Takes over the language and color from the settings.
void DsMenuProcess::ApplyLook()
{
    bool french = _settings.language == DsMenuLanguage::French ||
        (_settings.language == DsMenuLanguage::Console && PersonalData->language == 2);
    SetDsMenuFrench(french);
    _tileCache.SetFrench(french);
    _colors = DsMenuArt::GetColors(PersonalData->theme, (u32)_settings.color);
    _topScreen.SetColors(_colors);
    _overlay.ResetColors();
    _overlay.SetOrigin(0, 0);
    _overlay.Clear(0, 0, 256, 96);
    DsMenuArt::SelectorCorner(_overlay, 0, OVERLAY_SELECTOR_Y, _colors);
    _fixedButtonsDrawn = -1;
    _messageDrawn = false;
}

void DsMenuProcess::SaveSettings()
{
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
            u32 entry = GetSelectedEntry();
            if (entry != GameLibrary::NO_ENTRY)
                strcpy(selected, _library->GetPath(entry));
            if (_folder != GameLibrary::NO_ENTRY)
                strcpy(folder, _library->GetPath(_folder));
            if (_savesGame != GameLibrary::NO_ENTRY)
                strcpy(saves, _library->GetPath(_savesGame));
            if (_target != GameLibrary::NO_ENTRY)
                strcpy(target, _library->GetPath(_target));
        }
        // the index may still be written from the old one
        _ioTaskQueue.WaitForQueued();
        _library = std::move(_newLibrary);
        _libraryIsScanned = !fromIndex;
        if (!isSame)
        {
            _folder = folder[0] ? _library->Find(folder) : GameLibrary::NO_ENTRY;
            _target = target[0] ? _library->Find(target) : GameLibrary::NO_ENTRY;
            u32 savesGame = saves[0] ? _library->Find(saves) : GameLibrary::NO_ENTRY;
            if (savesGame == GameLibrary::NO_ENTRY || !_savesOpen)
                _savesOpen = false;
            _savesGame = savesGame;
            int oldRow = _row;
            BuildItems();
            if (_pathToSelect[0])
                SelectPath(_pathToSelect);
            else if (oldRow >= GetFirstItemRow() && selected[0])
                SelectPath(selected);
            if (_savesOpen)
                OpenSaves(_savesGame);
            ScrollToSelection();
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
        value += distance * 87 / 256;
}

void DsMenuProcess::Say(const char* text)
{
    StringUtil::Copy(_message, text, sizeof(_message));
    Canvas::FitText(_message, sizeof(_message), 244);
    _messageFrames = MESSAGE_FRAMES;
    _messageDrawn = false;
}

void DsMenuProcess::OpenPage(Page page)
{
    _page = page;
    _item = 0;
    _itemScroll = 0;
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
    UpdateCover();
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
                OpenQuestion(Question::PowerOff);
            }
            else
            {
                PlaySound(DsMenuSound::Refuse);
                BackToHome();
                Say(error);
            }
        }
        else if (_launcher.IsReady() && !_exit && !_pageOpening && _pageFade == 0)
        {
            Leave(ExitTo::Loader);
        }
    }

    if (!_exit && !_pageOpening && _pageFade < 12)
    {
        UpdateTouch();
        if (_page == Page::Home)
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
    _topScreen.Update();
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
        _touchScroll = _savesOpen ? _savesScroll : _scroll;
    }
    else if (_touching && _inputRepeater.GetCurrentTouchPoint(point))
    {
        _touchPoint = point;
        if (_page == Page::Home)
            HandleDrag();
    }
    else if (_touching && !_inputRepeater.Current(InputKey::Touch))
    {
        _touching = false;
        if (_page != Page::Home)
        {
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

void DsMenuProcess::UpdateCover()
{
    if (_coverRunning)
    {
        if (!_coverDone)
            return;
        _coverRunning = false;
        if (_coverFound)
        {
            const char* fileName = strrchr(_coverPath, '/') + 1;
            char title[96];
            StringUtil::Copy(title, fileName, sizeof(title));
            char* extension = strrchr(title, '.');
            if (extension)
                *extension = 0;
            _topScreen.ShowCover(_coverPixels.get(), _coverPalette, title);
        }
        else
        {
            _topScreen.HideCover();
        }
        return;
    }

    u32 entry = _settings.showCover && _library ? (_savesOpen ? _savesGame : GetSelectedEntry()) : GameLibrary::NO_ENTRY;
    if (entry == GameLibrary::NO_ENTRY || _library->GetEntry(entry).isFolder)
    {
        _coverPath[0] = 0;
        _topScreen.HideCover();
        return;
    }
    if (_page != Page::Home || strcmp(_library->GetPath(entry), _coverPath) == 0)
        return;
    // waits until the selector rests, and for the game code the covers go by
    if (_row != _coverRow)
    {
        _coverRow = _row;
        _coverFrames = 0;
    }
    if (++_coverFrames < 12)
        return;
    const GameTile* tile = _tileCache.Get(*_library, entry);
    if (!tile)
        return;
    if (!_coverPixels)
        _coverPixels = std::unique_ptr<u8[]>(new(cache_align) u8[128 * 96]);
    strcpy(_coverPath, tile->path);
    strcpy(_coverGameCode, tile->gameCode);
    _coverFile = tile->fileRef;
    _coverDone = false;
    _coverRunning = true;
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        _coverFound = _tileCache.ReadCover(_coverPath, _coverFile, _coverGameCode, _coverPixels.get(), _coverPalette);
        _coverDone = true;
        return TaskResult<void>::Completed();
    });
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
        oam->attr2 = 2 * OVERLAY_ROW_SIZE / 128;
    }
}

void DsMenuProcess::DrawOverlay()
{
    if (_messageFrames > 0)
    {
        _messageFrames--;
        if (!_messageDrawn)
        {
            _messageDrawn = true;
            _overlayChanged = true;
            _overlay.Clear(0, OVERLAY_MESSAGE_Y, 256, 32);
            _overlay.Fill(0, OVERLAY_MESSAGE_Y, 256, 192 - MESSAGE_Y, DsMenuArt::INK);
            _overlay.TextCentered(128, OVERLAY_MESSAGE_Y + 6, _message, 0xFFFFFF);
        }
        // comes up from the edge of the screen and goes back there
        int moving = std::min(_messageFrames, MESSAGE_FRAMES - 1 - _messageFrames);
        AddOverlayRow(1, std::max(MESSAGE_Y, 188 - moving * 4));
    }

    // done here, to have more of the vblank for the rows
    if (_overlayChanged)
    {
        for (int i = 0; i < 8; i++)
            _overlay.CopyAsTiles(i % 4 * 64, i / 4 * 32, 8, 4, sOverlayTiles + i * 64 * 32);
        _overlay.CopyAsTiles(0, OVERLAY_SELECTOR_Y, 2, 2, sOverlayTiles + 2 * OVERLAY_ROW_SIZE);
        DC_FlushRange(sOverlayTiles, sizeof(sOverlayTiles));
    }
}

void DsMenuProcess::AddOverlayRow(int row, int y)
{
    gfx_oam_entry_t* oam = _oam.AllocOams(4);
    for (int i = 0; i < 4; i++)
    {
        oam[i].attr0 = GFX_OAM_ATTR0_Y(y) | GFX_OAM_ATTR0_PLTT256 | GFX_OAM_ATTR0_SHAPE_64_32;
        oam[i].attr1 = GFX_OAM_ATTR1_X(i * 64) | GFX_OAM_ATTR1_SIZE_64_32;
        oam[i].attr2 = (row * OVERLAY_ROW_SIZE + i * 64 * 32) / 128;
    }
}

void DsMenuProcess::VBlank()
{
    dma_ntrStopDirect(0);
    _inputProvider.Sample();
    _inputRepeater.Update();
    _oam.Apply(GFX_OAM_MAIN);

    int viewX = 0, viewY = 0;
    if (_shownPage == Page::Home)
    {
        viewX = (_viewX + 128) >> 8;
        viewY = (_viewY + 128) >> 8;
        // one value for each line, written while the line before it ends
        const u16* fadeTable = _fadeTables[_fadeTableToShow];
        REG_BLDALPHA = fadeTable[0];
        dma_ntrSetParams(0, &fadeTable[1], &REG_BLDALPHA,
            DMACNT_ENABLE | DMACNT_MODE_HBLANK | DMACNT_16BIT | DMACNT_REPEAT |
            DMACNT_SRC_MODE_INCREMENT | DMACNT_DST_MODE_FIXED | DMACNT_COUNT(1));
    }
    else
    {
        REG_BLDALPHA = 16;
    }
    REG_BG2X = viewX << 8;
    REG_BG2Y = viewY << 8;
    REG_BG0HOFS = viewX % 48;
    REG_BG0VOFS = ((viewY % 48) + 48) % 48;

    if (_exit)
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
    if (_overlayChanged)
    {
        _overlayChanged = false;
        UploadOverlay();
    }
    _topScreen.VBlank();
}

void DsMenuProcess::UploadOverlay()
{
    dma_ntrCopy32(3, sOverlayTiles, GFX_OBJ_MAIN, sizeof(sOverlayTiles));
    // dma can't read the stack
    static u16 sPalette[256] alignas(32);
    memcpy(sPalette, _overlay.GetPaletteData(), sizeof(sPalette));
    DC_FlushRange(sPalette, sizeof(sPalette));
    dma_ntrCopy32(3, sPalette, GFX_PLTT_OBJ_MAIN, sizeof(sPalette));
}

void DsMenuProcess::PlaySound(DsMenuSound sound)
{
    if (_settings.sounds)
        PlayDsMenuSound(sound);
}
