#include "common.h"
#include <algorithm>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "core/StringUtil.h"
#include "core/mini-printf.h"
#include "backlightIpc.h"
#include "romBrowser/FileType/Nds/NdsFileType.h"
#include "systemMenu/SystemGraphics.h"
#include "DsMenuProcess.h"

/// Dumps of the player's own, which the tiles start when they are there.
#define PICTOCHAT_PATH      "_pico/pictochat.nds"
#define DOWNLOAD_PLAY_PATH  "_pico/dlplay.nds"

/// Where the tiles are in their 48 pixel row.
#define TILE_X          33
#define TILE_Y          1
#define HALF_TILE_X     129

/// The settings aren't written for every press on the way, only after the last one.
#define SETTINGS_SAVE_FRAMES    60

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
    if (_settings.showFolders)
    {
        const char* path = _folder == GameLibrary::NO_ENTRY ? "" : library.GetPath(_folder);
        if (strcmp(path, _settings.folder) != 0)
        {
            // the launcher starts in it the next time
            _settings.folder = path;
            _settingsSaveFrames = SETTINGS_SAVE_FRAMES;
        }
    }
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
    return 1 + (_settings.showLastGame ? 1 : 0) + (_settings.appsPosition == DsMenuAppsPosition::Top ? 1 : 0);
}

int DsMenuProcess::GetRowCount() const
{
    int count = GetFirstItemRow() + std::max<int>(_itemCount, 1);
    if (_settings.appsPosition == DsMenuAppsPosition::Bottom)
        count++;
    return count;
}

DsMenuProcess::RowType DsMenuProcess::GetRow(int row, u32& entry) const
{
    entry = GameLibrary::NO_ENTRY;
    if (row == 0)
        return RowType::Buttons;
    if (row == 1 && _settings.showLastGame)
    {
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
    _slide = 0;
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
        return { SAVES_X + 30, _savesTop + 22 + _savesRow * ROW_HEIGHT, 195, 51 };
    if (_row == 0)
    {
        static const Rect buttons[3] = { { 1, 0, 29, 24 }, { 113, 0, 29, 24 }, { 226, 0, 29, 24 } };
        return buttons[_column];
    }
    u32 entry;
    bool isHalf = GetRow(_row, entry) == RowType::Apps;
    return { isHalf && _column == 1 ? 126 : 30, GetRowTop(_row) - 2, isHalf ? 99 : 195, 51 };
}

/// The game that a page or the saves are about is on the top screen too, below the clock.
void DsMenuProcess::UpdatePreview()
{
    // while something starts or is changed, what is there stays
    if (_pageOpening || _page == Page::Starting || _page == Page::Working)
        return;
    u32 game = _page != Page::Home ? _target : _savesOpen ? _savesGame : GameLibrary::NO_ENTRY;
    bool isSettings = _page == Page::Settings || _page == Page::Info || _page == Page::UsbDrive ||
        (_page == Page::Keyboard && _operationToName == Operation::Nickname);
    if (isSettings || !_library ||
        (game != GameLibrary::NO_ENTRY && _library->GetEntry(game).isFolder))
    {
        game = GameLibrary::NO_ENTRY;
    }
    // the name is typed on the page with the keyboard
    int setting = _page == Page::Settings ? _item : _page == Page::Keyboard ? NICKNAME_ITEM : 0;
    if (game == _previewGame && isSettings == _settingsPreviewShown && !_previewOutdated &&
        (!isSettings || setting == _previewSetting))
    {
        return;
    }

    if (_page == Page::UsbDrive)
    {
        ShowUsbPreview();
    }
    else if (_page == Page::Info)
    {
        _topScreen.ShowSettingsPreview(GetDsText(DsText::Info), GetDsText(DsText::InfoPageTip1),
            GetDsText(DsText::InfoPageTip2));
    }
    else if (isSettings)
    {
        DsText tip = (DsText)((int)DsText::LastGameTip1 + setting * 2);
        _topScreen.ShowSettingsPreview(GetDsText(GetSettingName(setting)), GetDsText(tip),
            GetDsText((DsText)((int)tip + 1)));
    }
    else if (game == GameLibrary::NO_ENTRY)
    {
        _topScreen.HidePreview();
    }
    else
    {
        const GameTile* tile = _tileCache.Get(*_library, game);
        // still being read, or the first frames of the slide, which have the saves to draw
        if (!tile || (_page == Page::Home && _previewGame != game && _viewX < 100 * 256))
            return;
        const char* name = _library->GetName(game);
        const GameDataEntry* data = _gameDataService.GetEntry(name);
        _topScreen.ShowPreview(tile, name, data && data->favorite, data && data->completed);
    }
    _previewGame = game;
    _settingsPreviewShown = isSettings;
    _previewSetting = setting;
    _previewOutdated = false;
}

void DsMenuProcess::UpdateHome()
{
    UpdateCheatCounts();
    MoveTo(_viewX, _savesOpen ? SAVES_X * 256 : 0);
    MoveTo(_viewY, (_savesOpen ? _savesTop + _savesScroll : _scroll) * 256);
    bool wasSliding = _slide != 0;
    MoveTo(_slide, 0);
    if ((_viewX == 0 && !_savesOpen && _savesGame != GameLibrary::NO_ENTRY) || (wasSliding && _slide == 0))
        ClearOtherHalf();

    _canvas.SetOrigin(0, 0);
    int viewY = (_viewY + 128) >> 8;
    // the saves have their title at the top
    int homeFade = std::clamp(viewY, 0, 24);
    int savesFade = _savesGame == GameLibrary::NO_ENTRY ? 0 : std::clamp(viewY - _savesTop, 0, 24);
    if (_slide != 0)
        homeFade += (_slideFade - homeFade) * std::abs(_slide) / (256 * 256);
    UpdateFade(homeFade + (savesFade - homeFade) * _viewX / (SAVES_X * 256));
    if (_viewX < SAVES_X * 256)
        UpdateRows(0, GetRowAt(viewY), GetRowAt(viewY + 191));
    if (_savesGame != GameLibrary::NO_ENTRY)
        UpdateRows(1, GetRowAt(std::max(0, viewY - _savesTop)), GetRowAt(std::max(0, viewY - _savesTop + 191)));

    DrawSelector(GetHomeSelection(), true);
}

/// Once the saves or the folder before are out of view.
void DsMenuProcess::ClearOtherHalf()
{
    _savesGame = GameLibrary::NO_ENTRY;
    _canvas.SetOrigin(0, 0);
    _canvas.Clear(_homeX ^ 256, 0, 256, 256);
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

void DsMenuProcess::DrawButtons(int y)
{
    int level = _appSettingsService.GetAppSettings().backlightLevel;
    DsMenuArt::Brightness(_canvas, 16, y + 12, level < 0 ? 3 : level);
    DsMenuArt::DsButton(_canvas, 115, y);
    DsMenuArt::Gear(_canvas, 240, y + 12);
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
    int top = y + 22 - (count * 13 - 6) / 2;
    char text[GameTile::LINE_LENGTH];
    for (int i = 0; i < count; i++)
    {
        StringUtil::Copy(text, lines[i], sizeof(text));
        Canvas::FitText(text, sizeof(text), 134);
        u32 color = i != 0 && i == count - 1 ? DsMenuArt::INK_DIM : isDim ? DsMenuArt::INK_FAINT : DsMenuArt::INK;
        _canvas.Text(x + 117 - (Canvas::MeasureText(text) + 1) / 2, top + i * 13, text, color);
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
        _canvas.Icon(x + 7, y + 6, tile->icon, tile->palette, paletteSlot, game.isHidden);
    }
    else if (tile)
    {
        const char* extension = strrchr(_library->GetName(entry), '.');
        char text[5];
        StringUtil::Copy(text, extension ? extension + 1 : "", sizeof(text));
        for (char* letter = text; *letter; letter++)
            *letter = toupper(*letter);
        DsMenuArt::PlainFile(_canvas, x + 7, y + 6, text);
    }
    const GameDataEntry* data = _gameDataService.GetEntry(_library->GetName(entry));
    if (tile)
    {
        // the maker makes room for the save that A starts on, when that isn't the main one
        const char* lines[3] = { tile->lines[0], tile->lines[1], tile->lines[2] };
        char saveText[GameSaveInfo::kMaxNameBytes + 24];
        u32 slot = data ? data->saveSlot : 0;
        if (slot != 0 && (game.saveSlots & (1 << slot)))
        {
            const GameSaveInfo* info = _gameDataService.GetSaveInfo(_library->GetName(entry), slot);
            if (info && info->name.GetString()[0])
                mini_snprintf(saveText, sizeof(saveText), GetDsText(DsText::UsingNamedSave), info->name.GetString());
            else
                mini_snprintf(saveText, sizeof(saveText), GetDsText(DsText::UsingSave), slot);
            Canvas::FitText(saveText, sizeof(saveText), 132);
            lines[lines[2][0] ? 2 : 1] = saveText;
        }
        DrawTileText(x, y, lines[0], lines[1], lines[2], game.isHidden);
    }

    if (data && data->favorite)
        DsMenuArt::Heart(_canvas, x + 177, y + 5);
    if (data && data->completed)
        DsMenuArt::Check(_canvas, x + (data->favorite ? 168 : 177), y + 5, 0x0A8A3A);
    // more than the main save: there is something to the right
    if (showArrow && (game.saveSlots & ~1u))
        DsMenuArt::Arrow(_canvas, x + 195, y + 19, true, 0x888888);
    return tile != nullptr;
}

/// Returns false when it has to be drawn again later.
bool DsMenuProcess::DrawHomeRow(int row)
{
    // the icons of the folder that slides out keep their colors
    int paletteSlot = row % MAX_DRAWN_ROWS + (_homeX ? MAX_DRAWN_ROWS : 0);
    _canvas.SetOrigin(_homeX, _homeTop + GetRowTop(row));
    _canvas.Clear(0, 0, 256, ROW_HEIGHT);
    bool isComplete = true;
    if (row < GetRowCount())
    {
        u32 entry;
        switch (GetRow(row, entry))
        {
            case RowType::Buttons:
                DrawButtons(24);
                break;
            case RowType::LastGame:
            {
                if (entry != GameLibrary::NO_ENTRY)
                {
                    isComplete = DrawGameTile(TILE_X, TILE_Y, entry, paletteSlot, true);
                    break;
                }
                DsMenuArt::WideTile(_canvas, TILE_X, TILE_Y, true);
                DsMenuArt::EmptyCard(_canvas, TILE_X + 7, TILE_Y + 6);
                DrawTileText(TILE_X, TILE_Y, _library ? GetDsText(DsText::NoGamePlayed) : "", nullptr, nullptr, true);
                break;
            }
            case RowType::Apps:
            {
                DsMenuArt::PictoChatTile(_canvas, TILE_X, TILE_Y);
                DsMenuArt::DownloadPlayTile(_canvas, HALF_TILE_X, TILE_Y, GetDsText(DsText::DownloadPlay));
                break;
            }
            case RowType::Folder:
            {
                DsMenuArt::WideTile(_canvas, TILE_X, TILE_Y);
                DsMenuArt::FolderIcon(_canvas, TILE_X + 7, TILE_Y + 6);
                u32 games = _library->CountGamesIn(entry);
                char text[32];
                mini_snprintf(text, sizeof(text), GetDsText(games == 1 ? DsText::GameCount1 : DsText::GameCount), games);
                DrawTileText(TILE_X, TILE_Y, _library->GetName(entry), text, nullptr, _library->GetEntry(entry).isHidden);
                DsMenuArt::Arrow(_canvas, TILE_X + 195, TILE_Y + 19, true, 0x888888);
                break;
            }
            case RowType::Game:
            {
                isComplete = DrawGameTile(TILE_X, TILE_Y, entry, paletteSlot, true);
                break;
            }
            case RowType::Message:
            {
                _canvas.TextCentered(128, TILE_Y + 19, GetDsText(!_library ? DsText::Reading :
                    _folder != GameLibrary::NO_ENTRY ? DsText::EmptyFolder : DsText::NoGames),
                    DsMenuArt::INK_DIM);
                break;
            }
        }
        // left goes up from here
        if (row >= GetFirstItemRow() && row < GetFirstItemRow() + std::max<int>(_itemCount, 1) &&
            _folder != GameLibrary::NO_ENTRY)
        {
            DsMenuArt::Arrow(_canvas, TILE_X - 10, TILE_Y + 19, false, 0x888888);
        }
    }
    _canvas.SetOrigin(0, 0);
    return isComplete;
}

bool DsMenuProcess::DrawSaveRow(int row)
{
    bool isComplete = true;
    _canvas.SetOrigin(_homeX ^ 256, _homeTop + _savesTop + GetRowTop(row));
    _canvas.Clear(0, 0, 256, ROW_HEIGHT);
    const char* gameName = _library->GetName(_savesGame);
    if (row == 0)
    {
        for (int i = 0; i < 5; i++)
            _canvas.Fill(17 + i, 24 + 11 - i, 1, i * 2 + 1, 0x484848);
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
            DsMenuArt::SaveCard(_canvas, TILE_X + 7, TILE_Y + 6, "+");
            DrawTileText(TILE_X, TILE_Y, GetDsText(DsText::NewSave), GetDsText(DsText::NewSaveInfo), cheats, false);
        }
        else
        {
            const GameDataEntry* data = _gameDataService.GetEntry(gameName);
            const GameSaveInfo* info = _gameDataService.GetSaveInfo(gameName, slot);
            // the game's own marks are those of its main save
            bool isFavorite = slot == 0 ? data && data->favorite : info && info->favorite;
            bool isCompleted = slot == 0 ? data && data->completed : info && info->completed;
            char name[GameSaveInfo::kMaxNameBytes + 24];
            GetSaveName(_savesGame, slot, name, sizeof(name));
            char dateText[64];
            bool isLastUsed = GetSaveDate(_savesGame, slot, dateText);
            char number[4] = "★";
            if (slot != 0)
                mini_snprintf(number, sizeof(number), "%u", slot);
            DsMenuArt::SaveCard(_canvas, TILE_X + 7, TILE_Y + 6, number);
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
            if (isFavorite)
                DsMenuArt::Heart(_canvas, TILE_X + 177, TILE_Y + 5);
            if (isCompleted)
                DsMenuArt::Check(_canvas, TILE_X + (isFavorite ? 168 : 177), TILE_Y + 5, 0x0A8A3A);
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
    else if (_inputRepeater.Triggered(InputKey::DpadLeft) && _row > 0 && _folder != GameLibrary::NO_ENTRY)
    {
        LeaveFolder();
        return;
    }
    else if (_inputRepeater.Triggered(InputKey::DpadRight))
    {
        if (type == RowType::Game || (type == RowType::LastGame && entry != GameLibrary::NO_ENTRY))
            OpenSaves(entry);
        else if (type == RowType::Folder)
        {
            OpenFolder(entry);
            return;
        }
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
            LeaveFolder();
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
            OpenFileMenu(entry, -1);
        return;
    }
    else if (_inputRepeater.Triggered(InputKey::Start))
    {
        PlaySound(DsMenuSound::Open);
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
    {
        // there is nothing to change about a save that isn't there yet
        if (_saveSlots[_savesRow] == _newSaveSlot)
            PlaySound(DsMenuSound::Refuse);
        else
            OpenFileMenu(_savesGame, _saveSlots[_savesRow]);
    }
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
                else if (type == RowType::Folder)
                {
                    OpenFolder(entry);
                }
            }
            else if (!_savesOpen && dx > 0 && _folder != GameLibrary::NO_ENTRY)
            {
                LeaveFolder();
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

    int row = GetRowAt(point.y + _scroll);
    if (row == 0)
    {
        _row = 0;
        _column = point.x < 60 ? 0 : point.x < 190 ? 1 : 2;
        ScrollToSelection();
        ActivateRow();
        return;
    }
    // the little arrow on the left
    if (point.x < 32 && row >= GetFirstItemRow() && _folder != GameLibrary::NO_ENTRY)
    {
        LeaveFolder();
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
        if (type == RowType::Folder)
            OpenFolder(entry);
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
            PlaySound(_column == 0 ? DsMenuSound::Select : DsMenuSound::Open);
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
    // the picture of the console's menu is the same for every level
    if (!SystemGraphics::IsLoaded())
        InvalidateHome();
    _settingsSaveFrames = SETTINGS_SAVE_FRAMES;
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
        mini_snprintf(name, size, GetDsText(DsText::SaveNumber), slot);
}

/// Writes when the game was last started on a save, or why there is no date.
/// Returns whether it was the last one used.
bool DsMenuProcess::GetSaveDate(u32 game, u32 slot, char* text) const
{
    const GameDataEntry* data = _gameDataService.GetEntry(_library->GetName(game));
    const GameSaveInfo* info = _gameDataService.GetSaveInfo(_library->GetName(game), slot);
    bool exists = _library->GetEntry(game).saveSlots & (1 << slot);
    bool isLastUsed = exists && data && data->saveSlot == slot && data->lastPlayed.GetString()[0];
    const char* date = info ? info->lastPlayed.GetString() : "";
    if (!date[0] && isLastUsed)
        date = data->lastPlayed;
    text[0] = 0;
    if (strlen(date) == 16)
    {
        // it is kept as "YYYY-MM-DD HH:MM"
        FormatDsDate(text, 11, atoi(date), atoi(date + 5), atoi(date + 8));
        strcat(text, date + 10);
    }
    else if (!exists)
    {
        strcpy(text, GetDsText(data && data->launchCount > 0 ? DsText::NotSavedYet : DsText::NeverPlayed));
    }
    return isLastUsed;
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

    if (_slide != 0)
    {
        _slide = 0;
        ClearOtherHalf();
    }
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

/// Shows what is in a folder, below the same tiles as always.
void DsMenuProcess::OpenFolder(u32 folder)
{
    PlaySound(DsMenuSound::Select);
    _folder = folder;
    BuildItems();
    _row = GetFirstItemRow();
    Say(_library->GetName(folder));
    StartSlide(1);
}

/// Goes up, to the folder that was open.
void DsMenuProcess::LeaveFolder()
{
    PlaySound(DsMenuSound::Back);
    u32 oldFolder = _folder;
    _folder = _library->GetEntry(oldFolder).folder;
    BuildItems();
    SelectPath(_library->GetPath(oldFolder));
    Say(_folder == GameLibrary::NO_ENTRY ? GetDsText(DsText::SdCard) : _library->GetName(_folder));
    StartSlide(-1);
}

/// Slides to the list of another folder, which is drawn in the other half of the bitmap.
/// \param direction 1 when it comes from the right, -1 from the left.
void DsMenuProcess::StartSlide(int direction)
{
    int oldViewY = _viewY;
    _slideFade = std::clamp((_viewY + 128) >> 8, 0, 24);
    // with the selected game or folder right at the top
    _scroll = GetMaxScroll();
    ScrollToSelection();
    // the new rows go next to the old ones, so that the page only slides sideways
    int rows = (oldViewY - _scroll * 256) / 256;
    rows = (rows + (rows < 0 ? -ROW_HEIGHT / 2 : ROW_HEIGHT / 2)) / ROW_HEIGHT;
    _homeTop += rows * ROW_HEIGHT;
    _viewY -= rows * ROW_HEIGHT * 256;
    _selector[1] += _viewY - oldViewY;
    _viewX = 0;
    _homeX ^= 256;
    _slide = -direction * 256 * 256;
    InvalidateHome();
    // what is there can be from a slide that wasn't over yet
    _canvas.SetOrigin(0, 0);
    _canvas.Clear(_homeX, 0, 256, 256);
    _savesGame = GameLibrary::NO_ENTRY;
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
    PlaySound(DsMenuSound::Open);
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
    PlaySound(DsMenuSound::Open);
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
        // the menu and its apps begin on white screens
        _fadeToWhite = true;
        if (_screenFade < 16)
            return;
        FinishSaving();
        _systemMenu->Start();
    }
    _systemMenu.reset();
    _systemMenuUnpacking = false;
    OpenQuestion(Question::PowerOff);
}
