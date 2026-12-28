#include "common.h"
#include <algorithm>
#include <ctype.h>
#include <string.h>
#include "core/StringUtil.h"
#include "core/mini-printf.h"
#include "backlightIpc.h"
#include "romBrowser/FileType/Nds/NdsFileType.h"
#include "DsMenuProcess.h"

/// Dumps of the player's own, which the tiles start when they are there.
#define PICTOCHAT_PATH      "_pico/pictochat.nds"
#define DOWNLOAD_PLAY_PATH  "_pico/dlplay.nds"

/// Where the tiles are in their 48 pixel row.
#define TILE_X          33
#define TILE_Y          1
#define HALF_TILE_X     129
#define HALF_TILE_WIDTH 94
#define TILE_HEIGHT     45

/// The list of games of the current folder, or of the whole card.
void DsMenuProcess::BuildItems()
{
    _itemCount = 0;
    _lastGame = GameLibrary::NO_ENTRY;
    _items.reset();
    if (!_library)
        return;
    const GameLibrary& library = *_library;
    _items = std::make_unique<u16[]>(library.GetCount() + 1);
    for (u32 i = 0; i < library.GetCount(); i++)
    {
        const LibraryEntry& entry = library.GetEntry(i);
        if (_settings.showFolders ? entry.folder == _folder : !entry.isFolder)
            _items[_itemCount++] = i;
    }

    bool byDate = _settings.sort == DsMenuSort::Recent;
    IGameDataService& gameData = _gameDataService;
    std::sort(_items.get(), _items.get() + _itemCount, [&library, &gameData, byDate] (u16 a, u16 b)
    {
        // folders first, then by the last launch when asked, then by name
        if (library.GetEntry(a).isFolder != library.GetEntry(b).isFolder)
            return library.GetEntry(a).isFolder;
        if (byDate && !library.GetEntry(a).isFolder)
        {
            const GameDataEntry* dataA = gameData.GetEntry(library.GetName(a));
            const GameDataEntry* dataB = gameData.GetEntry(library.GetName(b));
            int order = strcmp(dataA ? dataA->lastPlayed.GetString() : "", dataB ? dataB->lastPlayed.GetString() : "");
            if (order != 0)
                return order > 0;
        }
        int order = GameLibrary::CompareNames(library.GetName(a), library.GetName(b));
        return order != 0 ? order < 0 : a < b;
    });
    FindLastGame();
    _row = std::clamp(_row, 0, GetRowCount() - 1);
    _column = 0;
}

void DsMenuProcess::FindLastGame()
{
    // the settings know it even when launches aren't kept in the game data
    const char* lastPath = _appSettingsService.GetAppSettings().lastUsedFilePath;
    if (lastPath[0])
        _lastGame = _library->Find(lastPath);
    if (_lastGame != GameLibrary::NO_ENTRY && !_library->GetEntry(_lastGame).isFolder)
        return;
    _lastGame = GameLibrary::NO_ENTRY;
    const char* latest = "";
    for (u32 i = 0; i < _library->GetCount(); i++)
    {
        if (_library->GetEntry(i).isFolder)
            continue;
        const GameDataEntry* data = _gameDataService.GetEntry(_library->GetName(i));
        if (data && strcmp(data->lastPlayed, latest) > 0)
        {
            latest = data->lastPlayed;
            _lastGame = i;
        }
    }
}

/// Selects a game or folder in the list, going to the folder it is in.
void DsMenuProcess::SelectPath(const char* path)
{
    u32 wanted = _library->Find(path);
    if (wanted == GameLibrary::NO_ENTRY)
        return;
    if (_settings.showFolders && _library->GetEntry(wanted).folder != _folder)
    {
        _folder = _library->GetEntry(wanted).folder;
        BuildItems();
    }
    for (u32 i = 0; i < _itemCount; i++)
    {
        if (_items[i] == wanted)
        {
            _row = GetFirstItemRow() + i;
            _column = 0;
        }
    }
}

int DsMenuProcess::GetFirstItemRow() const
{
    bool appsOnTop = _folder == GameLibrary::NO_ENTRY && _settings.appsPosition == DsMenuAppsPosition::Top;
    return appsOnTop ? 3 : 2;
}

int DsMenuProcess::GetRowCount() const
{
    int count = GetFirstItemRow() + std::max<int>(_itemCount, 1);
    if (_folder == GameLibrary::NO_ENTRY && _settings.appsPosition == DsMenuAppsPosition::Bottom)
        count++;
    return count;
}

DsMenuProcess::RowType DsMenuProcess::GetRow(int row, u32& entry) const
{
    entry = GameLibrary::NO_ENTRY;
    if (row == 0)
        return RowType::Buttons;
    if (row == 1)
    {
        if (_folder != GameLibrary::NO_ENTRY)
            return RowType::Parent;
        entry = _lastGame;
        return RowType::LastGame;
    }
    int item = row - GetFirstItemRow();
    if (item < 0)
        return RowType::Apps;
    if (item < (int)_itemCount)
    {
        entry = _items[item];
        return _library->GetEntry(entry).isFolder ? RowType::Folder : RowType::Game;
    }
    // without games there is one row that says so, before the apps at the bottom
    return _itemCount == 0 && item == 0 ? RowType::Message : RowType::Apps;
}

u32 DsMenuProcess::GetSelectedEntry() const
{
    u32 entry;
    GetRow(_row, entry);
    return entry;
}

int DsMenuProcess::GetMaxScroll() const
{
    return std::max(0, (GetRowCount() - 1 - 3) * ROW_HEIGHT);
}

/// Moves the page so that the selected row is one of the three whole ones.
void DsMenuProcess::ScrollToSelection()
{
    if (_savesOpen)
    {
        int y = _savesRow * ROW_HEIGHT;
        _savesScroll = std::clamp(_savesScroll, std::max(0, y - 2 * ROW_HEIGHT), y);
        return;
    }
    if (_row == 0)
    {
        if (!_settings.fixedButtons)
            _scroll = 0;
        return;
    }
    int y = (_row - 1) * ROW_HEIGHT;
    _scroll = std::clamp(_scroll, std::max(0, y - 2 * ROW_HEIGHT), y);
    _scroll = std::min(_scroll, GetMaxScroll());
}

void DsMenuProcess::InvalidateHome()
{
    _drawnRowCount[0] = 0;
    _drawnRowCount[1] = 0;
}

/// Puts everything where it is going, without the motion.
void DsMenuProcess::SnapView()
{
    _viewX = _savesOpen ? SAVES_X * 256 : 0;
    _viewY = (_savesOpen ? _savesTop + _savesScroll : _scroll) * 256;
    Rect rect = GetHomeSelection();
    _selector[0] = rect.x * 256;
    _selector[1] = rect.y * 256;
    _selector[2] = rect.width * 256;
    _selector[3] = rect.height * 256;
}

DsMenuProcess::Rect DsMenuProcess::GetHomeSelection() const
{
    if (_savesOpen)
        return { SAVES_X + 32, _savesTop + 24 + _savesRow * ROW_HEIGHT, 192, 47 };
    if (_row == 0)
    {
        static const Rect buttons[3] = { { 4, 0, 24, 23 }, { 115, 0, 25, 23 }, { 228, 0, 24, 23 } };
        return buttons[_column];
    }
    u32 entry;
    bool isHalf = GetRow(_row, entry) == RowType::Apps;
    return { isHalf && _column == 1 ? 128 : 32, GetRowTop(_row), isHalf ? 96 : 192, 47 };
}

/// The game whose saves are shown is on the top screen too, below the clock.
void DsMenuProcess::UpdatePreview()
{
    if (_savesOpen == _previewShown)
        return;
    const GameTile* tile = _savesOpen ? _tileCache.Get(*_library, _savesGame) : nullptr;
    // still being read, or the first frames of the slide, which have the saves to draw
    if (_savesOpen && (!tile || _viewX < 100 * 256))
        return;
    _previewShown = _savesOpen;
    const char* name = _savesOpen ? _library->GetName(_savesGame) : "";
    const GameDataEntry* data = _savesOpen ? _gameDataService.GetEntry(name) : nullptr;
    _topScreen.ShowPreview(tile, name, data && data->favorite, data && data->completed);
}

void DsMenuProcess::UpdateHome()
{
    UpdateCheatCounts();
    MoveTo(_viewX, _savesOpen ? SAVES_X * 256 : 0);
    MoveTo(_viewY, (_savesOpen ? _savesTop + _savesScroll : _scroll) * 256);
    if (_viewX == 0 && !_savesOpen && _savesGame != GameLibrary::NO_ENTRY)
    {
        // its left edge is in view next to the games
        _savesGame = GameLibrary::NO_ENTRY;
        _canvas.SetOrigin(0, 0);
        _canvas.Clear(248, 0, 264, 256);
    }

    _canvas.SetOrigin(0, 0);
    int viewY = (_viewY + 128) >> 8;
    // the saves have their title at the top, and the fixed buttons are over the rows
    int homeFade = _settings.fixedButtons ? 0 : std::clamp(viewY, 0, 24);
    int savesFade = _savesGame == GameLibrary::NO_ENTRY ? 0 : std::clamp(viewY - _savesTop, 0, 24);
    UpdateFade(homeFade + (savesFade - homeFade) * _viewX / (SAVES_X * 256));
    if (_viewX < SAVES_X * 256)
        UpdateRows(0, GetRowAt(viewY), GetRowAt(viewY + 191));
    if (_savesGame != GameLibrary::NO_ENTRY)
        UpdateRows(1, GetRowAt(std::max(0, viewY - _savesTop)), GetRowAt(std::max(0, viewY - _savesTop + 191)));

    if (_settings.fixedButtons && _viewX < SAVES_X * 128)
    {
        int level = std::max<int>(_appSettingsService.GetAppSettings().backlightLevel, 0);
        if (_fixedButtonsDrawn != level)
        {
            _fixedButtonsDrawn = level;
            _overlayChanged = true;
            _overlay.Fill(0, 0, 256, 23, 0xE3E6EE);
            _overlay.Fill(0, 23, 256, 1, 0x8D95A8);
            DrawButtons(_overlay, 0);
        }
        // sprites added later are over those added before: the selector goes on top
        AddOverlayRow(0, 0);
    }
    DrawSelector(GetHomeSelection(), !(_settings.fixedButtons && _row == 0 && !_savesOpen));
}

/// Draws the rows that came into view, over the ones that left it.
/// \param half 0 for the games, 1 for the saves.
void DsMenuProcess::UpdateRows(int half, int firstRow, int lastRow)
{
    DrawnRow* drawnRows = _drawnRows[half];
    int& count = _drawnRowCount[half];
    for (int row = firstRow; row <= lastRow; row++)
    {
        int index = 0;
        while (index < count && drawnRows[index].row != row)
            index++;
        if (index < count)
        {
            // only when there is something new to show
            u32 entry = _savesGame;
            if (half == 0 && drawnRows[index].isWaiting)
                GetRow(row, entry);
            if (drawnRows[index].isWaiting && _tileCache.Get(*_library, entry))
                drawnRows[index].isWaiting = !(half ? DrawSaveRow(row) : DrawHomeRow(row));
            continue;
        }
        // rows five apart share lines of the bitmap, so the older one is gone now
        int kept = 0;
        for (int i = 0; i < count; i++)
        {
            if (std::abs(drawnRows[i].row - row) < MAX_DRAWN_ROWS)
                drawnRows[kept++] = drawnRows[i];
        }
        count = kept;
        drawnRows[count].row = row;
        drawnRows[count].isWaiting = !(half ? DrawSaveRow(row) : DrawHomeRow(row));
        count++;
    }
    // the next ones, so that their icons are there when they come into view
    for (int row = lastRow + 1; half == 0 && row <= lastRow + 3 && row < GetRowCount(); row++)
    {
        u32 entry;
        if (GetRow(row, entry) == RowType::Game)
            _tileCache.Get(*_library, entry);
    }
}

void DsMenuProcess::DrawButtons(Canvas& canvas, int y)
{
    int level = _appSettingsService.GetAppSettings().backlightLevel;
    DsMenuArt::Brightness(canvas, 16, y + 12, level < 0 ? 3 : level);
    canvas.Fill(117, y + 1, 21, 21, 0x4A5468);
    canvas.Fill(118, y + 2, 19, 19, 0xDFE3EC);
    DsMenuArt::Console(canvas, 119, y + 3, true);
    DsMenuArt::Gear(canvas, 240, y + 12);
}

void DsMenuProcess::DrawTileText(int x, int y, const char* line1, const char* line2, const char* line3, bool isDim)
{
    const char* lines[3] = { line1, line2, line3 };
    int count = 0;
    for (const char* line : lines)
    {
        if (line && line[0])
            lines[count++] = line;
    }
    int top = y + 22 - (count * 12 - 5) / 2;
    char text[GameTile::LINE_LENGTH];
    for (int i = 0; i < count; i++)
    {
        StringUtil::Copy(text, lines[i], sizeof(text));
        Canvas::FitText(text, sizeof(text), 134);
        u32 color = i != 0 && i == count - 1 ? DsMenuArt::INK_DIM : isDim ? DsMenuArt::INK_FAINT : DsMenuArt::INK;
        _canvas.TextCentered(x + 118, top + i * 12, text, color);
    }
}

/// Returns false while the icon and title are still on their way.
bool DsMenuProcess::DrawGameTile(int x, int y, u32 entry, u32 paletteSlot, bool showArrow)
{
    const LibraryEntry& game = _library->GetEntry(entry);
    DsMenuArt::WideTile(_canvas, x, y);
    const GameTile* tile = _tileCache.Get(*_library, entry);
    if (tile && tile->hasIcon)
    {
        // color 0 of a banner is see-through, over the icon cell
        _canvas.Icon(x + 8, y + 7, tile->icon, tile->palette, paletteSlot, game.isHidden);
    }
    else if (tile)
    {
        const char* extension = strrchr(_library->GetName(entry), '.');
        char text[5];
        StringUtil::Copy(text, extension ? extension + 1 : "", sizeof(text));
        for (char* letter = text; *letter; letter++)
            *letter = toupper(*letter);
        DsMenuArt::PlainFile(_canvas, x + 8, y + 7, text);
    }
    if (tile)
        DrawTileText(x, y, tile->lines[0], tile->lines[1], tile->lines[2], game.isHidden);

    const GameDataEntry* data = _gameDataService.GetEntry(_library->GetName(entry));
    if (data && data->favorite)
        DsMenuArt::Heart(_canvas, x + 180, y + 5);
    if (data && data->completed)
        DsMenuArt::Check(_canvas, x + (data->favorite ? 171 : 180), y + 5, 0x0A8A3A);
    // more than the main save: there is something to the right
    if (showArrow && (game.saveSlots & ~1u))
        DsMenuArt::Arrow(_canvas, x + 195, y + 19, true, 0x8D95A8);
    return tile != nullptr;
}

/// Returns false when it has to be drawn again later.
bool DsMenuProcess::DrawHomeRow(int row)
{
    _canvas.SetOrigin(0, GetRowTop(row));
    _canvas.Clear(0, 0, 248, ROW_HEIGHT);
    bool isComplete = true;
    if (row < GetRowCount())
    {
        u32 entry;
        switch (GetRow(row, entry))
        {
            case RowType::Buttons:
            {
                if (!_settings.fixedButtons)
                    DrawButtons(_canvas, 24);
                break;
            }
            case RowType::LastGame:
            {
                if (entry != GameLibrary::NO_ENTRY)
                {
                    isComplete = DrawGameTile(TILE_X, TILE_Y, entry, row % MAX_DRAWN_ROWS, true);
                    break;
                }
                DsMenuArt::WideTile(_canvas, TILE_X, TILE_Y);
                DsMenuArt::EmptyCard(_canvas, TILE_X + 8, TILE_Y + 7);
                DrawTileText(TILE_X, TILE_Y, _library ? GetDsText(DsText::NoGamePlayed) : "", nullptr, nullptr, false);
                break;
            }
            case RowType::Parent:
            {
                DsMenuArt::WideTile(_canvas, TILE_X, TILE_Y);
                DsMenuArt::FolderIcon(_canvas, TILE_X + 8, TILE_Y + 7, true);
                DrawTileText(TILE_X, TILE_Y, GetDsText(DsText::ParentFolder), _library->GetName(_folder), nullptr, false);
                break;
            }
            case RowType::Apps:
            {
                DsMenuArt::Frame(_canvas, TILE_X, TILE_Y, HALF_TILE_WIDTH, TILE_HEIGHT);
                DsMenuArt::PictoChatLogo(_canvas, TILE_X + 8, TILE_Y + 14);
                DsMenuArt::Wireless(_canvas, TILE_X + 77, TILE_Y + 28);

                const int x = HALF_TILE_X, y = TILE_Y;
                DsMenuArt::Frame(_canvas, x, y, HALF_TILE_WIDTH, TILE_HEIGHT);
                _canvas.Fill(x + 2, y + 2, 90, 14, 0xF4F5F9);
                _canvas.Box(x + 2, y + 2, 90, 14, DsMenuArt::LINE);
                _canvas.TextCentered(x + 47, y + 6, GetDsText(DsText::DownloadPlay), DsMenuArt::INK);
                DsMenuArt::Console(_canvas, x + 17, y + 20, true);
                for (int i = 0; i < 4; i++)
                    _canvas.Fill(x + 37 + i * 3, y + 28 - i * 2, 1, 1 + i * 4, DsMenuArt::INK);
                DsMenuArt::Console(_canvas, x + 50, y + 20, false);
                DsMenuArt::Wireless(_canvas, x + 77, y + 28);
                break;
            }
            case RowType::Folder:
            {
                DsMenuArt::WideTile(_canvas, TILE_X, TILE_Y);
                DsMenuArt::FolderIcon(_canvas, TILE_X + 8, TILE_Y + 7, false);
                u32 games = _library->CountGamesIn(entry);
                char text[32];
                mini_snprintf(text, sizeof(text), "%u %s", games, GetDsText(games == 1 ? DsText::Game : DsText::Games));
                DrawTileText(TILE_X, TILE_Y, _library->GetName(entry), text, nullptr, _library->GetEntry(entry).isHidden);
                break;
            }
            case RowType::Game:
            {
                isComplete = DrawGameTile(TILE_X, TILE_Y, entry, row % MAX_DRAWN_ROWS, true);
                break;
            }
            case RowType::Message:
            {
                _canvas.TextCentered(128, TILE_Y + 19, GetDsText(_library ? DsText::NoGames : DsText::Reading),
                    DsMenuArt::INK_DIM);
                break;
            }
        }
    }
    _canvas.SetOrigin(0, 0);
    return isComplete;
}

bool DsMenuProcess::DrawSaveRow(int row)
{
    bool isComplete = true;
    _canvas.SetOrigin(SAVES_X, _savesTop + GetRowTop(row));
    _canvas.Clear(8, 0, 256, ROW_HEIGHT);
    const char* gameName = _library->GetName(_savesGame);
    if (row == 0)
    {
        for (int i = 0; i < 5; i++)
            _canvas.Fill(17 + i, 24 + 11 - i, 1, i * 2 + 1, 0x3B4254);
        const GameTile* tile = _tileCache.Get(*_library, _savesGame);
        char title[GameTile::LINE_LENGTH * 2];
        title[0] = 0;
        if (tile)
        {
            strcpy(title, tile->lines[0]);
            // the last line is the maker
            if (tile->lines[2][0])
            {
                strcat(title, " ");
                strcat(title, tile->lines[1]);
            }
        }
        Canvas::FitText(title, sizeof(title), 180);
        _canvas.TextCentered(128, 24 + 9, title, DsMenuArt::INK);
        isComplete = tile != nullptr;
    }
    else if (row - 1 < _saveCount)
    {
        u32 slot = _saveSlots[row - 1];
        char cheats[32] = "";
        u32 cheatCount = _countedGame == _savesGame && !_countRunning ? _cheatCounts[slot] : 0;
        if (cheatCount != 0)
            mini_snprintf(cheats, sizeof(cheats), GetDsText(cheatCount == 1 ? DsText::CheatsOn1 : DsText::CheatsOn), cheatCount);
        DsMenuArt::WideTile(_canvas, TILE_X, TILE_Y);
        if (slot == (u32)_newSaveSlot)
        {
            DsMenuArt::SaveCard(_canvas, TILE_X + 8, TILE_Y + 7, "+");
            DrawTileText(TILE_X, TILE_Y, GetDsText(DsText::NewSave), GetDsText(DsText::NewSaveInfo), cheats, false);
        }
        else
        {
            const GameDataEntry* data = _gameDataService.GetEntry(gameName);
            const GameSaveInfo* info = _gameDataService.GetSaveInfo(gameName, slot);
            bool isLastUsed = data && data->saveSlot == slot && data->lastPlayed.GetString()[0];
            char name[GameSaveInfo::kMaxNameBytes + 24];
            GetSaveName(_savesGame, slot, name, sizeof(name));
            // "YYYY-MM-DD HH:MM" as "DD/MM/YYYY HH:MM"
            const char* date = info ? info->lastPlayed.GetString() : "";
            if (!date[0] && isLastUsed)
                date = data->lastPlayed;
            char dateText[32] = "";
            if (strlen(date) == 16)
            {
                memcpy(dateText, date + 8, 2);
                dateText[2] = '/';
                memcpy(dateText + 3, date + 5, 2);
                dateText[5] = '/';
                memcpy(dateText + 6, date, 4);
                strcpy(dateText + 10, date + 10);
            }
            else if (!(_library->GetEntry(_savesGame).saveSlots & (1 << slot)))
            {
                strcpy(dateText, GetDsText(DsText::NeverPlayed));
            }
            char number[4] = "★";
            if (slot != 0)
                mini_snprintf(number, sizeof(number), "%u", slot);
            DsMenuArt::SaveCard(_canvas, TILE_X + 8, TILE_Y + 7, number);
            if (cheats[0] && isLastUsed)
            {
                // both have to fit in the two lines, so the time makes room
                char text[48];
                dateText[10] = 0;
                mini_snprintf(text, sizeof(text), "%s %s", GetDsText(DsText::LastUsed), dateText);
                DrawTileText(TILE_X, TILE_Y, name, text, cheats, false);
            }
            else
            {
                DrawTileText(TILE_X, TILE_Y, name, dateText,
                    cheats[0] ? cheats : isLastUsed ? GetDsText(DsText::LastUsed) : nullptr, false);
            }
        }
    }
    _canvas.SetOrigin(0, 0);
    return isComplete;
}

void DsMenuProcess::HandleHomeKeys()
{
    if (_touching)
        return;
    if (_savesOpen)
    {
        HandleSavesKeys();
        return;
    }
    int oldRow = _row, oldColumn = _column;
    u32 entry;
    RowType type = GetRow(_row, entry);
    if (_inputRepeater.Triggered(InputKey::DpadUp) && _row > 0)
    {
        _row--;
        // the DS button is the middle one
        _column = _row == 0 ? 1 : 0;
    }
    else if (_inputRepeater.Triggered(InputKey::DpadDown) && _row < GetRowCount() - 1)
    {
        _row++;
        _column = 0;
    }
    else if (_inputRepeater.Triggered(InputKey::DpadLeft) && _column > 0)
    {
        _column--;
    }
    else if (_inputRepeater.Triggered(InputKey::DpadRight))
    {
        if (type == RowType::Game || (type == RowType::LastGame && entry != GameLibrary::NO_ENTRY))
            OpenSaves(entry);
        else if ((type == RowType::Buttons && _column < 2) || (type == RowType::Apps && _column < 1))
            _column++;
    }
    else if (_inputRepeater.Triggered(InputKey::L))
    {
        JumpToLetter(-1);
    }
    else if (_inputRepeater.Triggered(InputKey::R))
    {
        JumpToLetter(1);
    }
    else if (_inputRepeater.Triggered(InputKey::A))
    {
        ActivateRow();
        return;
    }
    else if (_inputRepeater.Triggered(InputKey::B))
    {
        if (_folder != GameLibrary::NO_ENTRY)
        {
            OpenFolder(_library->GetEntry(_folder).folder);
            return;
        }
        _row = 1;
        _column = 0;
    }
    else if (_inputRepeater.Triggered(InputKey::X))
    {
        if (entry != GameLibrary::NO_ENTRY && !_library->GetEntry(entry).isFolder)
            OpenCheats(entry, GetLastSlot(entry));
        return;
    }
    else if (_inputRepeater.Triggered(InputKey::Y))
    {
        if (_library)
            OpenFileMenu(entry);
        return;
    }
    else if (_inputRepeater.Triggered(InputKey::Start))
    {
        PlaySound(DsMenuSound::Select);
        OpenPage(Page::Settings);
        return;
    }
    if (_row != oldRow || _column != oldColumn)
    {
        PlaySound(DsMenuSound::Move);
        ScrollToSelection();
    }
}

void DsMenuProcess::HandleSavesKeys()
{
    int oldRow = _savesRow;
    if (_inputRepeater.Triggered(InputKey::DpadUp) && _savesRow > 0)
        _savesRow--;
    else if (_inputRepeater.Triggered(InputKey::DpadDown) && _savesRow < _saveCount - 1)
        _savesRow++;
    else if (_inputRepeater.Triggered(InputKey::DpadLeft | InputKey::B))
        CloseSaves();
    else if (_inputRepeater.Triggered(InputKey::A))
        LaunchGame(_savesGame, _saveSlots[_savesRow]);
    else if (_inputRepeater.Triggered(InputKey::X))
        OpenCheats(_savesGame, _saveSlots[_savesRow]);
    else if (_inputRepeater.Triggered(InputKey::Y))
        OpenFileMenu(_savesGame);
    if (_page == Page::Home && _savesOpen && _savesRow != oldRow)
    {
        PlaySound(DsMenuSound::Move);
        ScrollToSelection();
    }
}

void DsMenuProcess::HandleDrag()
{
    int dx = _touchPoint.x - _touchStart.x, dy = _touchPoint.y - _touchStart.y;
    if (!_dragged && !_swiped)
    {
        if (std::abs(dy) > 6 && std::abs(dy) >= std::abs(dx))
        {
            _dragged = true;
        }
        else if (std::abs(dx) > 40)
        {
            _swiped = true;
            int row = GetRowAt(_touchStart.y + _scroll);
            u32 entry;
            if (_savesOpen && dx > 0)
            {
                CloseSaves();
            }
            else if (!_savesOpen && dx < 0 && row < GetRowCount())
            {
                RowType type = GetRow(row, entry);
                if (entry != GameLibrary::NO_ENTRY && type != RowType::Folder)
                {
                    _row = row;
                    _column = 0;
                    ScrollToSelection();
                    OpenSaves(entry);
                }
            }
        }
    }
    if (_dragged && _savesOpen)
    {
        _savesScroll = std::clamp(_touchScroll - dy, 0, std::max(0, (_saveCount - 3) * ROW_HEIGHT));
        _viewY = (_savesTop + _savesScroll) * 256;
    }
    else if (_dragged)
    {
        _scroll = std::clamp(_touchScroll - dy, 0, GetMaxScroll());
        _viewY = _scroll * 256;
    }
}

/// The first tap selects, the second one opens.
void DsMenuProcess::HandleHomeTap(const Point& point)
{
    if (_savesOpen)
    {
        int row = GetRowAt(point.y + _savesScroll);
        if (row == 0)
        {
            if (point.x < 30)
                CloseSaves();
            return;
        }
        if (point.x < 32 || point.x >= 224 || row - 1 >= _saveCount)
            return;
        if (row - 1 == _savesRow)
        {
            LaunchGame(_savesGame, _saveSlots[_savesRow]);
            return;
        }
        _savesRow = row - 1;
        PlaySound(DsMenuSound::Move);
        ScrollToSelection();
        return;
    }

    int row = _settings.fixedButtons && point.y < 24 ? 0 : GetRowAt(point.y + _scroll);
    if (row == 0)
    {
        _row = 0;
        _column = point.x < 60 ? 0 : point.x < 190 ? 1 : 2;
        ScrollToSelection();
        ActivateRow();
        return;
    }
    if (row >= GetRowCount() || point.x < 32 || point.x >= 248)
        return;
    u32 entry;
    RowType type = GetRow(row, entry);
    int column = type == RowType::Apps && point.x >= 128 ? 1 : 0;
    if (point.x >= 226)
    {
        // the little arrow
        if (entry == GameLibrary::NO_ENTRY || type == RowType::Folder)
            return;
        _row = row;
        _column = 0;
        ScrollToSelection();
        OpenSaves(entry);
        return;
    }
    if (row == _row && column == _column)
    {
        ActivateRow();
        return;
    }
    _row = row;
    _column = column;
    PlaySound(DsMenuSound::Move);
    ScrollToSelection();
}

void DsMenuProcess::ActivateRow()
{
    u32 entry;
    switch (GetRow(_row, entry))
    {
        case RowType::Buttons:
        {
            PlaySound(DsMenuSound::Select);
            if (_column == 0)
                ChangeBrightness();
            else if (_column == 1)
                OpenQuestion(Question::Restart);
            else
                OpenPage(Page::Settings);
            break;
        }
        case RowType::LastGame:
        case RowType::Game:
        {
            if (entry == GameLibrary::NO_ENTRY)
                break;
            LaunchGame(entry, GetLastSlot(entry));
            break;
        }
        case RowType::Parent:
        {
            OpenFolder(_library->GetEntry(_folder).folder);
            break;
        }
        case RowType::Folder:
        {
            OpenFolder(entry);
            break;
        }
        case RowType::Apps:
        {
            OpenApp(_column == 0);
            break;
        }
        case RowType::Message:
            break;
    }
}

void DsMenuProcess::ChangeBrightness()
{
    if (!backlight_hasLevels())
        return;
    AppSettings& settings = _appSettingsService.GetAppSettings();
    // from full brightness, which is what an unset level is taken for, to the lowest
    settings.backlightLevel = settings.backlightLevel < 0 ? 0 : (settings.backlightLevel + 1) % 4;
    backlight_setLevel(settings.backlightLevel);
    InvalidateHome();
    SaveSettings();
}

/// The save the game was last started on.
u32 DsMenuProcess::GetLastSlot(u32 game) const
{
    const GameDataEntry* data = _gameDataService.GetEntry(_library->GetName(game));
    u32 slot = data ? data->saveSlot : 0;
    if (_libraryIsScanned && !(_library->GetEntry(game).saveSlots & (1 << slot)))
        slot = 0;
    return slot;
}

/// Whether a start on this save makes a new one, for which no cheats were picked yet.
bool DsMenuProcess::IsNewSave(u32 game, u32 slot) const
{
    return slot != 0 && _libraryIsScanned && !(_library->GetEntry(game).saveSlots & (1 << slot)) &&
        !(slot == _newCheatsSlot && strcmp(_library->GetPath(game), _newCheatsPath) == 0);
}

void DsMenuProcess::GetSaveName(u32 game, u32 slot, char* name, u32 size) const
{
    const GameSaveInfo* info = _gameDataService.GetSaveInfo(_library->GetName(game), slot);
    if (slot != 0 && _libraryIsScanned && !(_library->GetEntry(game).saveSlots & (1 << slot)))
        StringUtil::Copy(name, GetDsText(DsText::NewSave), size);
    else if (info && info->name.GetString()[0])
        StringUtil::Copy(name, info->name, size);
    else if (slot == 0)
        StringUtil::Copy(name, GetDsText(DsText::MainSave), size);
    else
        mini_snprintf(name, size, "%s %u", GetDsText(DsText::Save), slot);
}

/// Counts the cheats of the saves that are shown, which reads the cheat file.
void DsMenuProcess::UpdateCheatCounts()
{
    if (_cheatsFailed)
    {
        _cheatsFailed = false;
        Say(DsText::ErrorCard);
    }
    if (_countRunning)
    {
        if (!_countDone)
            return;
        _countRunning = false;
        // for a choice that changed meanwhile it counts again
        if (_countedGame == _savesGame)
            _drawnRowCount[1] = 0;
    }
    if (!_savesOpen || _countedGame == _savesGame)
        return;
    _countedGame = _savesGame;
    _countRunning = true;
    _countDone = false;
    strcpy(_countPath, _library->GetPath(_savesGame));
    _countNewSlot = _newSaveSlot >= 0 && IsNewSave(_savesGame, _newSaveSlot) ? _newSaveSlot : -1;
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        memset(_cheatCounts, 0, sizeof(_cheatCounts));
        FastFileRef fileRef;
        std::unique_ptr<GameCheats> cheats;
        if (_fileTypes.GetFileType(_countPath) == &NdsFileType::sInstance && TileCache::FindFile(_countPath, fileRef))
            cheats = _launcher.GetCheatRepository().GetCheatsForGame(fileRef);
        if (cheats)
        {
            const auto saveCheats = std::make_unique<SaveCheats>();
            saveCheats->Load(_countPath);
            if (_countNewSlot >= 0)
                saveCheats->Clear(_countNewSlot);
            for (u32 slot = 0; slot < SaveCheats::SLOT_COUNT; slot++)
                _cheatCounts[slot] = saveCheats->Count(slot, cheats.get());
        }
        _countDone = true;
        return TaskResult<void>::Completed();
    });
}

/// Shows the saves of a game, which slide in from the right.
void DsMenuProcess::OpenSaves(u32 game)
{
    const LibraryEntry& entry = _library->GetEntry(game);
    if (!_fileTypes.GetFileType(_library->GetName(game))->UsesLoaderSave())
        return;
    const GameDataEntry* data = _gameDataService.GetEntry(_library->GetName(game));
    _saveCount = 0;
    _newSaveSlot = -1;
    int savesRow = 0;
    for (u32 slot = 0; slot <= IGameDataService::kMaxSaveSlot; slot++)
    {
        // the main save is always there to start on
        if (slot != 0 && !(entry.saveSlots & (1 << slot)))
        {
            if (_newSaveSlot < 0)
                _newSaveSlot = slot;
            continue;
        }
        if (data && data->saveSlot == slot)
            savesRow = _saveCount;
        _saveSlots[_saveCount++] = slot;
    }
    if (_newSaveSlot >= 0)
        _saveSlots[_saveCount++] = _newSaveSlot;

    if (_savesGame != game || !_savesOpen)
    {
        PlaySound(DsMenuSound::Move);
        _savesRow = savesRow;
        _savesScroll = 0;
    }
    _savesRow = std::min(_savesRow, _saveCount - 1);
    _savesGame = game;
    _savesOpen = true;
    // level with the games, so that the page only slides sideways
    _savesTop = _scroll;
    _drawnRowCount[1] = 0;
    ScrollToSelection();
}

void DsMenuProcess::CloseSaves()
{
    PlaySound(DsMenuSound::Back);
    _savesOpen = false;
}

void DsMenuProcess::OpenFolder(u32 folder)
{
    u32 oldFolder = _folder;
    _folder = folder;
    _row = 1;
    BuildItems();
    _scroll = 0;
    // going up ends on the folder that was open
    if (oldFolder != GameLibrary::NO_ENTRY && _library->GetEntry(oldFolder).folder == folder)
        SelectPath(_library->GetPath(oldFolder));
    PlaySound(DsMenuSound::Select);
    OpenPage(Page::Home);
}

/// To the next or previous first letter in the list.
void DsMenuProcess::JumpToLetter(int direction)
{
    int first = GetFirstItemRow(), last = first + (int)_itemCount - 1;
    if (last < first)
        return;
    int row = _row;
    if (row < first)
    {
        if (direction < 0)
            return;
        row = first;
    }
    else
    {
        row = std::min(row, last);
        int letter = GameLibrary::GetFirstLetter(_library->GetName(_items[row - first]));
        if (direction > 0)
        {
            while (row < last && GameLibrary::GetFirstLetter(_library->GetName(_items[row - first])) == letter)
                row++;
        }
        else
        {
            // to the start of this letter, or of the one before when it is there already
            row = std::max(row - 1, first);
            letter = GameLibrary::GetFirstLetter(_library->GetName(_items[row - first]));
            while (row > first && GameLibrary::GetFirstLetter(_library->GetName(_items[row - 1 - first])) == letter)
                row--;
        }
    }
    _row = row;
    _column = 0;
    char text[2] = { (char)toupper(GameLibrary::GetFirstLetter(_library->GetName(_items[row - first]))), 0 };
    if ((u8)text[0] < 0x80)
        Say(text);
}

void DsMenuProcess::LaunchGame(u32 game, int saveSlot)
{
    PlaySound(DsMenuSound::Select);
    _target = game;
    _launchIsApp = false;
    _launcher.Start(_library->GetPath(game), saveSlot, _library->GetEntry(game).saveSlots, true,
        IsNewSave(game, saveSlot));
    OpenPage(Page::Starting);
}

/// Starts the player's dump of PictoChat or DS Download Play, or explains where it is.
void DsMenuProcess::OpenApp(bool pictoChat)
{
    // the folder of the card is known after the first list
    if (!_library)
        return;
    PlaySound(DsMenuSound::Select);
    _appIsPictoChat = pictoChat;
    char path[sizeof(_root) + 32];
    mini_snprintf(path, sizeof(path), "%s%s", _root, pictoChat ? PICTOCHAT_PATH : DOWNLOAD_PLAY_PATH);
    _target = GameLibrary::NO_ENTRY;
    _launchIsApp = true;
    _launcher.Start(path, 0, 0, false, false);
    OpenPage(Page::Starting);
}

/// Goes to the console's own menu, or an app in it.
void DsMenuProcess::StartSystemMenu(SystemMenu::App app)
{
    _systemMenu = std::make_unique<SystemMenu>();
    _systemMenuApp = app;
    if (!_systemMenu->StartReading())
    {
        _systemMenu.reset();
        OpenQuestion(Question::PowerOff);
    }
}

/// Starts it once its code is read and unpacked.
void DsMenuProcess::UpdateSystemMenu()
{
    if (!_systemMenuUnpacking)
    {
        if (!_systemMenu->IsRead())
            return;
        _systemMenuUnpacking = true;
        _systemMenuDone = false;
        _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
        {
            _systemMenuWorks = _systemMenu->Unpack(_systemMenuApp);
            _systemMenuDone = true;
            return TaskResult<void>::Completed();
        });
    }
    if (!_systemMenuDone || _pageOpening || _pageFade != 0)
        return;
    if (_systemMenuWorks)
    {
        // nothing may still be on its way to the card
        _gameDataService.SavePendingAsync(&_ioTaskQueue);
        _ioTaskQueue.WaitForQueued();
        _systemMenu->Start();
    }
    _systemMenu.reset();
    _systemMenuUnpacking = false;
    OpenQuestion(Question::PowerOff);
}
