#include "common.h"
#include <algorithm>
#include <string.h>
#include "core/StringUtil.h"
#include "core/mini-printf.h"
#include "romBrowser/FileType/Nds/NdsFileType.h"
#include "backlightIpc.h"
#include "picoLoaderBootstrap.h"
#include "DsMenuProcess.h"

#define SETTING_COUNT   7
#define FILE_MENU_COUNT 6
#define FOOTER_Y        172

/// The files of a folder that moves get longer paths than the games in it: "saves/" and
/// one more letter for the extension.
#define MAX_MOVED_PATH  (255 - 7)

static const char* const sKeys[2][4] =
{
    { "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm-_." },
    { "éèêëàâäáãå", "îïíôöóõœøæ", "ùûüúçñÿß&+", "()[]{}!,;=" }
};

/// The keys below those: shift, space, backspace, OK.
struct WideKey
{
    int x;
    int width;
    /// The column above it, and the last column that leads to it.
    int column;
    int lastColumn;
};
static const WideKey sWideKeys[4] = { { 16, 44, 0, 1 }, { 62, 88, 3, 5 }, { 152, 43, 7, 7 }, { 197, 43, 8, 9 } };

/// Copies the letter at a place in UTF-8 text.
static void getLetter(const char* text, int index, char* letter)
{
    while (index > 0)
    {
        text++;
        if ((*text & 0xC0) != 0x80)
            index--;
    }
    int length = 0;
    do
        letter[length++] = *text++;
    while ((*text & 0xC0) == 0x80 && length < 4);
    letter[length] = 0;
}

static void makeUpper(char* letter)
{
    if (letter[0] >= 'a' && letter[0] <= 'z')
        letter[0] -= 'a' - 'A';
    else if (letter[0] == 0xC3 && letter[1] == 0xBF)
        strcpy(letter, "Ÿ");
    else if (letter[0] == 0xC3 && letter[1] >= 0xA0)
        letter[1] -= 0x20;
    else if (strcmp(letter, "œ") == 0)
        strcpy(letter, "Œ");
}

void DsMenuProcess::BackToHome()
{
    OpenPage(Page::Home);
}

void DsMenuProcess::UpdatePage()
{
    if (_page == Page::Cheats && !_cheatsShown && _cheatsReady)
    {
        _cheatsShown = true;
        _cheatLevel = 0;
        _cheatCategories[0] = _cheats.get();
        _pageChanged = true;
    }
    if (_pageChanged)
    {
        _pageChanged = false;
        _inputChanged = false;
        DrawPage();
    }
    else if (_inputChanged)
    {
        _inputChanged = false;
        DrawInput();
    }
    if (_page != Page::Working && _page != Page::Starting && !(_page == Page::Cheats && GetCheatCount() == 0))
    {
        Rect rect = GetPageSelection();
        if (_pageFade == 16)
        {
            _selector[0] = rect.x * 256;
            _selector[1] = rect.y * 256;
            _selector[2] = rect.width * 256;
            _selector[3] = rect.height * 256;
        }
        DrawSelector(rect, false);
    }
}

void DsMenuProcess::DrawPage()
{
    _canvas.ResetColors();
    _canvas.SetOrigin(0, 0);
    _canvas.Clear(0, 0, 256, 192);
    switch (_page)
    {
        case Page::Settings: DrawSettings(); break;
        case Page::File: DrawFileMenu(); break;
        case Page::Move: DrawMove(); break;
        case Page::Keyboard: DrawKeyboard(); break;
        case Page::Cheats: DrawCheats(); break;
        case Page::Question: DrawQuestion(); break;
        case Page::Starting: DrawStarting(); break;
        default:
        {
            _canvas.Fill(0, 0, 256, 192, 0xFFFFFF);
            _canvas.TextCentered(128, 90, GetDsText(DsText::Working), DsMenuArt::INK);
            break;
        }
    }
}

void DsMenuProcess::DrawTitle(const char* title, const char* hint1, const char* hint2)
{
    char text[256];
    StringUtil::Copy(text, title, sizeof(text));
    Canvas::FitText(text, sizeof(text), 240);
    _canvas.Gradient(0, 0, 256, 20, _colors.light, _colors.dark);
    _canvas.Fill(0, 20, 256, 1, DsMenuArt::LINE);
    _canvas.TextCentered(128, 7, text, 0xFFFFFF);
    _canvas.Fill(0, FOOTER_Y, 256, 1, 0x8D95A8);
    _canvas.Fill(0, FOOTER_Y + 1, 256, 19, 0xDFE3EC);
    _canvas.Text(8, 179, hint1, 0x3B4254);
    _canvas.TextRight(248, 179, hint2, 0x3B4254);
}

/// Draws the box of an item in a list, false when it isn't in view.
bool DsMenuProcess::DrawListRow(int item, int& y)
{
    if (item < _itemScroll || item >= _itemScroll + LIST_ROWS)
        return false;
    y = 25 + (item - _itemScroll) * 24;
    _canvas.Box(16, y, 224, 22, 0x8D95A8);
    _canvas.Gradient(17, y + 1, 222, 20, 0xFDFDFE, 0xDCE0EA);
    return true;
}

void DsMenuProcess::DrawListBar(int count)
{
    if (count <= LIST_ROWS)
        return;
    int height = std::max(142 * LIST_ROWS / count, 4);
    _canvas.Fill(246, 25, 4, 142, 0xD3D8E3);
    _canvas.Fill(246, 25 + (142 - height) * _itemScroll / (count - LIST_ROWS), 4, height, 0x59627A);
}

/// Up and down in a list, from one end to the other.
void DsMenuProcess::MoveInList(int count)
{
    int oldItem = _item;
    if (count == 0)
        return;
    if (_inputRepeater.Triggered(InputKey::DpadUp))
        _item = (_item + count - 1) % count;
    else if (_inputRepeater.Triggered(InputKey::DpadDown))
        _item = (_item + 1) % count;
    if (_item == oldItem)
        return;
    PlaySound(DsMenuSound::Move);
    ShowItem();
}

void DsMenuProcess::ShowItem()
{
    int scroll = std::clamp(_itemScroll, std::max(0, _item - LIST_ROWS + 1), _item);
    if (scroll != _itemScroll)
        _pageChanged = true;
    _itemScroll = scroll;
}

DsMenuProcess::Rect DsMenuProcess::GetPageSelection() const
{
    switch (_page)
    {
        case Page::File:
            return { 14 + _item / 3 * 114, 78 + _item % 3 * 30, 114, 26 };
        case Page::Question:
            return { 39 + _item * 96, 121, 82, 32 };
        case Page::Keyboard:
        {
            if (_keyRow < 4)
                return { 15 + _item * 112 / 5, 51 + _keyRow * 23, 23, 23 };
            return { sWideKeys[_item].x - 1, 143, sWideKeys[_item].width + 2, 26 };
        }
        default:
            return { 14, 23 + (_item - _itemScroll) * 24, 228, 26 };
    }
}

void DsMenuProcess::HandlePageKeys()
{
    if (_touching)
        return;
    switch (_page)
    {
        case Page::Settings:
        {
            MoveInList(SETTING_COUNT);
            if (_inputRepeater.Triggered(InputKey::DpadLeft))
                ChangeSetting(-1);
            else if (_inputRepeater.Triggered(InputKey::DpadRight | InputKey::A))
                ChangeSetting(1);
            else if (_inputRepeater.Triggered(InputKey::B | InputKey::Start))
                CloseSettings();
            break;
        }
        case Page::File:
        {
            int oldItem = _item;
            if (_inputRepeater.Triggered(InputKey::DpadUp))
                _item = _item / 3 * 3 + (_item + 2) % 3;
            else if (_inputRepeater.Triggered(InputKey::DpadDown))
                _item = _item / 3 * 3 + (_item + 1) % 3;
            else if (_inputRepeater.Triggered(InputKey::DpadLeft | InputKey::DpadRight))
                _item = (_item + 3) % FILE_MENU_COUNT;
            else if (_inputRepeater.Triggered(InputKey::A))
                ActivateFileMenu();
            else if (_inputRepeater.Triggered(InputKey::B | InputKey::Y))
                GoBack();
            if (_page == Page::File && _item != oldItem)
                PlaySound(DsMenuSound::Move);
            break;
        }
        case Page::Move:
        {
            MoveInList(_folderCount);
            if (_inputRepeater.Triggered(InputKey::A | InputKey::Start))
                MoveToFolder();
            else if (_inputRepeater.Triggered(InputKey::B))
                GoBack();
            break;
        }
        case Page::Keyboard:
        {
            HandleKeyboardKeys();
            break;
        }
        case Page::Cheats:
        {
            // waits for the card
            if (!_cheatsShown)
                break;
            MoveInList(GetCheatCount());
            if (_inputRepeater.Triggered(InputKey::A))
                ActivateCheat();
            else if (_inputRepeater.Triggered(InputKey::X))
                TurnCheatsOff();
            else if (_inputRepeater.Triggered(InputKey::B))
                GoBack();
            break;
        }
        case Page::Question:
        {
            if (_inputRepeater.Triggered(InputKey::DpadLeft | InputKey::DpadRight))
            {
                _item ^= 1;
                PlaySound(DsMenuSound::Move);
            }
            else if (_inputRepeater.Triggered(InputKey::A))
            {
                AnswerQuestion();
            }
            else if (_inputRepeater.Triggered(InputKey::B))
            {
                GoBack();
            }
            break;
        }
        default:
            break;
    }
}

/// What B does.
void DsMenuProcess::GoBack()
{
    PlaySound(DsMenuSound::Back);
    if (_page == Page::Settings)
    {
        CloseSettings();
    }
    else if (_page == Page::Move || _page == Page::Keyboard ||
        (_page == Page::Question && _question == Question::Delete))
    {
        OpenPage(Page::File);
    }
    else if (_page == Page::Cheats)
    {
        if (_cheatsShown && _cheatLevel > 0)
        {
            _cheatLevel--;
            _item = _cheatItems[_cheatLevel];
            ShowItem();
            _pageChanged = true;
        }
        else if (_cheatsShown)
        {
            CloseCheats();
        }
    }
    else
    {
        BackToHome();
    }
}

static bool isIn(int x, int y, int left, int top, int width, int height)
{
    return x >= left && x < left + width && y >= top && y < top + height;
}

void DsMenuProcess::HandlePageTap(const Point& point)
{
    int x = point.x, y = point.y;
    if (_page == Page::Starting || _page == Page::Working || (_page == Page::Cheats && !_cheatsShown))
        return;
    if (y > FOOTER_Y)
    {
        // the two hints are buttons
        if (x < 128)
            GoBack();
        else if (_page == Page::Settings)
            ChangeSetting(1);
        else if (_page == Page::File)
            ActivateFileMenu();
        else if (_page == Page::Move)
            MoveToFolder();
        else if (_page == Page::Keyboard)
            FinishKeyboard();
        else if (_page == Page::Cheats)
            TurnCheatsOff();
        else if (_page == Page::Question)
            AnswerQuestion();
        return;
    }
    switch (_page)
    {
        case Page::Settings:
        case Page::Move:
        case Page::Cheats:
        {
            int count = _page == Page::Settings ? SETTING_COUNT : _page == Page::Move ? _folderCount : GetCheatCount();
            int item = _itemScroll + (y - 24) / 24;
            if (y < 24 || y >= 24 + LIST_ROWS * 24 || item >= count)
                return;
            if (x >= 242)
                return;
            bool wasSelected = item == _item;
            _item = item;
            if (_page == Page::Settings)
                ChangeSetting(x >= 140 && x < 170 ? -1 : 1);
            else if (_page == Page::Cheats)
                ActivateCheat();
            else if (wasSelected)
                MoveToFolder();
            break;
        }
        case Page::File:
        {
            for (int i = 0; i < FILE_MENU_COUNT; i++)
            {
                if (isIn(x, y, 14 + i / 3 * 114, 78 + i % 3 * 30, 114, 26))
                {
                    _item = i;
                    ActivateFileMenu();
                    return;
                }
            }
            break;
        }
        case Page::Question:
        {
            for (int i = 0; i < 2; i++)
            {
                if (isIn(x, y, 39 + i * 96, 121, 82, 32))
                {
                    _item = i;
                    AnswerQuestion();
                    return;
                }
            }
            break;
        }
        case Page::Keyboard:
        {
            if (y >= 143 && y < 169)
            {
                for (int i = 0; i < 4; i++)
                {
                    if (isIn(x, y, sWideKeys[i].x, 143, sWideKeys[i].width + 2, 26))
                    {
                        _keyRow = 4;
                        _item = i;
                        TypeKey();
                        return;
                    }
                }
            }
            else if (y >= 51 && y < 143 && x >= 15 && x < 240)
            {
                _keyRow = (y - 51) / 23;
                _item = std::min((x - 15) * 5 / 112, 9);
                TypeKey();
            }
            break;
        }
        default:
            break;
    }
}

// ---------------- settings ----------------

void DsMenuProcess::DrawSettings()
{
    static const DsText names[SETTING_COUNT] =
    {
        DsText::AppsPosition, DsText::Folders, DsText::HiddenFiles, DsText::SortBy, DsText::TopButtons,
        DsText::TopScreen, DsText::Sounds
    };
    static const DsText positions[] = { DsText::Top, DsText::Bottom, DsText::Hidden };
    const DsText values[SETTING_COUNT] =
    {
        positions[(u32)_settings.appsPosition],
        _settings.showFolders ? DsText::Browse : DsText::OneList,
        _settings.showHiddenFiles ? DsText::Shown : DsText::Hidden,
        _settings.sort == DsMenuSort::Recent ? DsText::Recent : DsText::Name,
        _settings.fixedButtons ? DsText::Fixed : DsText::Scroll,
        _settings.showCover ? DsText::Cover : DsText::Clock,
        _settings.sounds ? DsText::On : DsText::Off
    };
    DrawTitle(GetDsText(DsText::Settings), GetDsText(DsText::BackHint), GetDsText(DsText::ChangeHint));
    for (int i = 0; i < SETTING_COUNT; i++)
    {
        int y;
        if (!DrawListRow(i, y))
            continue;
        _canvas.Text(24, y + 8, GetDsText(names[i]), DsMenuArt::INK);
        DsMenuArt::Arrow(_canvas, 149, y + 7, false, 0x8D95A8);
        _canvas.TextCentered(192, y + 8, GetDsText(values[i]), _colors.dark);
        DsMenuArt::Arrow(_canvas, 230, y + 7, true, 0x8D95A8);
    }
    DrawListBar(SETTING_COUNT);
}

void DsMenuProcess::ChangeSetting(int direction)
{
    switch (_item)
    {
        case 0:
        {
            const int count = (int)DsMenuAppsPosition::Count;
            _settings.appsPosition = (DsMenuAppsPosition)(((int)_settings.appsPosition + count + direction) % count);
            break;
        }
        case 1:
            _settings.showFolders = !_settings.showFolders;
            break;
        case 2:
            _settings.showHiddenFiles = !_settings.showHiddenFiles;
            _hiddenFilesChanged = !_hiddenFilesChanged;
            break;
        case 3:
            _settings.sort = _settings.sort == DsMenuSort::Name ? DsMenuSort::Recent : DsMenuSort::Name;
            break;
        case 4:
            _settings.fixedButtons = !_settings.fixedButtons;
            break;
        case 5:
            _settings.showCover = !_settings.showCover;
            break;
        case 6:
            _settings.sounds = !_settings.sounds;
            break;
    }
    _settingsChanged = true;
    _pageChanged = true;
    PlaySound(DsMenuSound::Move);
}

void DsMenuProcess::CloseSettings()
{
    if (_settingsChanged)
        SaveSettings();
    if (_settingsChanged)
    {
        _settingsChanged = false;
        _savesOpen = false;
        _savesGame = GameLibrary::NO_ENTRY;
        _folder = GameLibrary::NO_ENTRY;
        _row = 1;
        _scroll = 0;
        BuildItems();
        if (_hiddenFilesChanged)
        {
            _hiddenFilesChanged = false;
            StartScan(false);
        }
    }
    BackToHome();
}

// ---------------- file menu ----------------

void DsMenuProcess::OpenFileMenu(u32 entry)
{
    if (_scanRunning)
    {
        // the files can only be changed when it is known where they are
        PlaySound(DsMenuSound::Refuse);
        Say(DsText::Reading);
        return;
    }
    PlaySound(DsMenuSound::Select);
    _target = entry;
    OpenPage(Page::File);
}

void DsMenuProcess::DrawFileMenu()
{
    DrawTitle(GetDsText(DsText::File), GetDsText(DsText::BackHint), GetDsText(DsText::SelectHint));
    _canvas.Fill(16, 25, 224, 48, 0xFFFFFF);
    _canvas.Box(16, 25, 224, 48, 0x8D95A8);

    bool isGame = false;
    const GameDataEntry* data = nullptr;
    char text[256];
    if (_target == GameLibrary::NO_ENTRY)
    {
        _canvas.Text(24, 32, _folder == GameLibrary::NO_ENTRY ? GetDsText(DsText::SdCard) : _library->GetName(_folder),
            DsMenuArt::INK);
        _canvas.Text(24, 45, GetDsText(DsText::Folder), DsMenuArt::INK_DIM);
    }
    else
    {
        const LibraryEntry& entry = _library->GetEntry(_target);
        isGame = !entry.isFolder;
        StringUtil::Copy(text, _library->GetName(_target), sizeof(text));
        Canvas::FitText(text, sizeof(text), 208);
        _canvas.Text(24, 32, text, DsMenuArt::INK);

        const char* folder = entry.folder == GameLibrary::NO_ENTRY ? GetDsText(DsText::SdCard) :
            _library->GetPath(entry.folder) + strlen(_root);
        StringUtil::Copy(text, isGame ? folder : GetDsText(DsText::Folder), sizeof(text));
        Canvas::FitText(text, sizeof(text), 140);
        _canvas.Text(24, 45, text, DsMenuArt::INK_DIM);
        int count = isGame ? __builtin_popcount(entry.saveSlots) : _library->CountGamesIn(_target);
        if (isGame)
            mini_snprintf(text, sizeof(text), count == 1 ? "%d %s" : "%d %ss", count, GetDsText(DsText::Save));
        else
            mini_snprintf(text, sizeof(text), "%d %s", count, GetDsText(count == 1 ? DsText::Game : DsText::Games));
        _canvas.TextRight(232, 45, text, DsMenuArt::INK_DIM);

        data = isGame ? _gameDataService.GetEntry(_library->GetName(_target)) : nullptr;
        if (data && data->launchCount > 0)
        {
            mini_snprintf(text, sizeof(text), GetDsText(data->launchCount == 1 ? DsText::PlayedOnce : DsText::PlayedTimes),
                data->launchCount);
            _canvas.Text(24, 58, text, DsMenuArt::INK_DIM);
            if (data->playMinutes > 0)
            {
                mini_snprintf(text, sizeof(text), "%d h %02d", data->playMinutes / 60, data->playMinutes % 60);
                _canvas.TextRight(232, 58, text, DsMenuArt::INK_DIM);
            }
        }
    }

    const DsText names[FILE_MENU_COUNT] =
    {
        DsText::Rename, DsText::Move, DsText::NewFolder,
        data && data->favorite ? DsText::NotFavorite : DsText::Favorite,
        data && data->completed ? DsText::NotCompleted : DsText::Completed,
        DsText::Delete
    };
    for (int i = 0; i < FILE_MENU_COUNT; i++)
    {
        int x = 16 + i / 3 * 114, y = 80 + i % 3 * 30;
        bool canUse = i == 2 || (_target != GameLibrary::NO_ENTRY && (isGame || i < 2 || i == 5));
        _canvas.Box(x, y, 110, 22, 0x59627A);
        _canvas.Gradient(x + 1, y + 1, 108, 20, 0xFDFDFE, 0xCDD3E0);
        _canvas.TextCentered(x + 55, y + 8, GetDsText(names[i]),
            !canUse ? 0x9AA1AE : i == 5 ? 0xA81420 : DsMenuArt::INK);
    }
}

/// Whether the launcher itself is in the way of a change.
bool DsMenuProcess::IsProtected(u32 entry) const
{
    const char* path = _library->GetPath(entry);
    const char* pathInRoot = path + strlen(_root);
    u32 length = strlen(path);
    const char* launcherPath = pload_getLauncherPath();
    if (launcherPath && strncasecmp(launcherPath, path, length) == 0 &&
        (launcherPath[length] == 0 || launcherPath[length] == '/'))
    {
        return true;
    }
    return strcasecmp(pathInRoot, "_picoboot.nds") == 0 || strcasecmp(pathInRoot, "_pico") == 0 ||
        strncasecmp(pathInRoot, "_pico/", 6) == 0;
}

bool DsMenuProcess::IsSaveDeleted(u32 game) const
{
    const char* name = _library->GetName(game);
    const char* extension = strrchr(name, '.');
    return _fileTypes.GetFileType(name)->UsesLoaderSave() || (extension && strcasecmp(extension, ".gba") == 0);
}

void DsMenuProcess::ActivateFileMenu()
{
    bool isGame = _target != GameLibrary::NO_ENTRY && !_library->GetEntry(_target).isFolder;
    if ((_target == GameLibrary::NO_ENTRY && _item != 2) || (!isGame && (_item == 3 || _item == 4)))
    {
        PlaySound(DsMenuSound::Refuse);
        return;
    }
    if ((_item < 2 || _item == 5) && IsProtected(_target))
    {
        PlaySound(DsMenuSound::Refuse);
        Say(DsText::ErrorProtected);
        return;
    }
    PlaySound(DsMenuSound::Select);
    switch (_item)
    {
        case 0:
            OpenKeyboard(Operation::Rename);
            break;
        case 1:
            OpenMove();
            break;
        case 2:
            OpenKeyboard(Operation::NewFolder);
            break;
        case 3:
        case 4:
        {
            const char* gameCode = nullptr;
            const GameTile* tile = _tileCache.Get(*_library, _target);
            if (tile && tile->gameCode[0])
                gameCode = tile->gameCode;
            if (_item == 3)
                _gameDataService.ToggleFavorite(_library->GetName(_target), gameCode, _library->GetPath(_target));
            else
                _gameDataService.ToggleCompleted(_library->GetName(_target), gameCode, _library->GetPath(_target));
            _gameDataService.SaveAsync(&_ioTaskQueue);
            _pageChanged = true;
            // the preview on the top screen has the marks too, so draw it again
            if (_savesOpen)
                _previewShown = false;
            break;
        }
        case 5:
            OpenQuestion(Question::Delete);
            break;
    }
}

// ---------------- moving ----------------

/// Lists the folders to move to, the root of the card first.
void DsMenuProcess::OpenMove()
{
    const GameLibrary& library = *_library;
    _folders = std::make_unique<u16[]>(library.GetCount() + 1);
    _folderCount = 0;
    _folders[_folderCount++] = GameLibrary::NO_ENTRY;
    for (u32 i = 0; i < library.GetCount(); i++)
    {
        if (library.GetEntry(i).isFolder)
            _folders[_folderCount++] = i;
    }
    std::sort(_folders.get() + 1, _folders.get() + _folderCount, [&library] (u16 a, u16 b)
    {
        int order = GameLibrary::CompareNames(library.GetPath(a), library.GetPath(b));
        return order != 0 ? order < 0 : a < b;
    });
    OpenPage(Page::Move);
    for (int i = 0; i < _folderCount; i++)
    {
        if (_folders[i] == library.GetEntry(_target).folder)
            _item = i;
    }
    ShowItem();
}

void DsMenuProcess::DrawMove()
{
    DrawTitle(GetDsText(DsText::MoveTo), GetDsText(DsText::BackHint), GetDsText(DsText::MoveHereHint));
    for (int i = _itemScroll; i < _folderCount; i++)
    {
        int y;
        if (!DrawListRow(i, y))
            break;
        DsMenuArt::SmallFolder(_canvas, 24, y + 5);
        char text[256];
        StringUtil::Copy(text, _folders[i] == GameLibrary::NO_ENTRY ? GetDsText(DsText::SdCard) :
            _library->GetPath(_folders[i]) + strlen(_root), sizeof(text));
        Canvas::FitText(text, sizeof(text), 172);
        _canvas.Text(48, y + 8, text, DsMenuArt::INK);
        // where it is now
        if (_folders[i] == _library->GetEntry(_target).folder)
            _canvas.Fill(226, y + 9, 5, 5, _colors.dark);
    }
    DrawListBar(_folderCount);
}

void DsMenuProcess::MoveToFolder()
{
    u32 folder = _folders[_item];
    if (folder == _library->GetEntry(_target).folder)
    {
        GoBack();
        return;
    }
    // not a folder into itself, or into one that is in it
    for (u32 i = folder; i != GameLibrary::NO_ENTRY; i = _library->GetEntry(i).folder)
    {
        if (i == _target)
        {
            PlaySound(DsMenuSound::Refuse);
            Say(DsText::ErrorIntoItself);
            return;
        }
    }
    StartRename(Operation::Move, folder, _library->GetName(_target));
}

// ---------------- keyboard ----------------

void DsMenuProcess::OpenKeyboard(Operation operation)
{
    _operationToName = operation;
    _input[0] = 0;
    if (operation == Operation::Rename)
    {
        StringUtil::Copy(_input, _library->GetName(_target), sizeof(_input));
        char* extension = _library->GetEntry(_target).isFolder ? nullptr : strrchr(_input, '.');
        if (extension)
            *extension = 0;
    }
    _shift = false;
    _accents = false;
    OpenPage(Page::Keyboard);
    _keyRow = 1;
}

/// The part of the name that stays, "" for a folder.
const char* DsMenuProcess::GetInputExtension() const
{
    if (_operationToName != Operation::Rename || _library->GetEntry(_target).isFolder)
        return "";
    const char* extension = strrchr(_library->GetName(_target), '.');
    return extension ? extension : "";
}

void DsMenuProcess::DrawInput()
{
    _canvas.Fill(16, 26, 224, 20, 0xFFFFFF);
    _canvas.Box(16, 26, 224, 20, DsMenuArt::LINE);
    // the end of the name is what is typed at
    const char* text = _input;
    const char* extension = GetInputExtension();
    int extensionWidth = Canvas::MeasureText(extension);
    while (Canvas::MeasureText(text) + extensionWidth > 206)
    {
        text++;
        while ((*text & 0xC0) == 0x80)
            text++;
    }
    int width = Canvas::MeasureText(text);
    _canvas.Text(22, 33, text, DsMenuArt::INK);
    _canvas.Fill(22 + width, 30, 1, 12, _colors.dark);
    _canvas.Text(24 + width, 33, extension, DsMenuArt::INK_FAINT);
}

void DsMenuProcess::DrawKeyboard()
{
    DrawTitle(GetDsText(_operationToName == Operation::Rename ? DsText::Rename : DsText::NewFolder),
        GetDsText(DsText::BackHint), GetDsText(DsText::OkHint));
    DrawInput();

    const char* const* keys = sKeys[_accents ? 1 : 0];
    for (int row = 0; row < 4; row++)
    {
        for (int column = 0; column < 10; column++)
        {
            int x = 16 + column * 112 / 5, y = 52 + row * 23;
            _canvas.Box(x, y, 21, 21, 0x8D95A8);
            _canvas.Gradient(x + 1, y + 1, 19, 19, 0xFDFDFE, 0xCDD3E0);
            char letter[8];
            getLetter(keys[row], column, letter);
            if (_shift)
                makeUpper(letter);
            _canvas.TextCentered(x + 11, y + 7, letter, DsMenuArt::INK);
        }
    }
    const char* names[4] = { GetDsText(DsText::Shift), GetDsText(DsText::Space), nullptr, "OK" };
    for (int i = 0; i < 4; i++)
    {
        const WideKey& key = sWideKeys[i];
        _canvas.Box(key.x, 144, key.width, 24, 0x59627A);
        _canvas.Gradient(key.x + 1, 145, key.width - 2, 22, 0xEEF0F5, 0xB9C0D0);
        if (names[i])
            _canvas.TextCentered(key.x + key.width / 2, 153, names[i], i == 0 && _shift ? _colors.dark : DsMenuArt::INK);
        else
            DsMenuArt::Backspace(_canvas, key.x + 14, 152);
    }
}

void DsMenuProcess::HandleKeyboardKeys()
{
    int oldRow = _keyRow, oldItem = _item;
    int count = _keyRow < 4 ? 10 : 4;
    if (_inputRepeater.Triggered(InputKey::DpadLeft))
        _item = (_item + count - 1) % count;
    else if (_inputRepeater.Triggered(InputKey::DpadRight))
        _item = (_item + 1) % count;
    else if (_inputRepeater.Triggered(InputKey::DpadUp))
        _keyRow = (_keyRow + 4) % 5;
    else if (_inputRepeater.Triggered(InputKey::DpadDown))
        _keyRow = (_keyRow + 1) % 5;
    else if (_inputRepeater.Triggered(InputKey::A))
        TypeKey();
    else if (_inputRepeater.Triggered(InputKey::X))
        EraseLetter();
    else if (_inputRepeater.Triggered(InputKey::Y))
    {
        _shift = !_shift;
        _pageChanged = true;
    }
    else if (_inputRepeater.Triggered(InputKey::Select))
    {
        _accents = !_accents;
        _pageChanged = true;
    }
    else if (_inputRepeater.Triggered(InputKey::Start))
        FinishKeyboard();
    else if (_inputRepeater.Triggered(InputKey::B))
        GoBack();
    if (_page != Page::Keyboard)
        return;

    if (oldRow < 4 && _keyRow == 4)
    {
        // the wide key below this one
        int item = 0;
        while (item < 3 && sWideKeys[item].lastColumn < _item && !(item == 1 && _item == 6))
            item++;
        _item = item;
    }
    else if (oldRow == 4 && _keyRow < 4)
    {
        _item = sWideKeys[_item].column;
    }
    if (_keyRow != oldRow || _item != oldItem)
        PlaySound(DsMenuSound::Move);
}

void DsMenuProcess::TypeKey()
{
    if (_keyRow < 4)
    {
        char letter[8];
        getLetter(sKeys[_accents ? 1 : 0][_keyRow], _item, letter);
        if (_shift)
            makeUpper(letter);
        Type(letter);
        // the letters on the keys change with it
        _pageChanged |= _shift;
        _shift = false;
    }
    else if (_item == 0)
    {
        _shift = !_shift;
        _pageChanged = true;
    }
    else if (_item == 1)
    {
        Type(" ");
    }
    else if (_item == 2)
    {
        EraseLetter();
    }
    else
    {
        FinishKeyboard();
    }
}

void DsMenuProcess::Type(const char* letter)
{
    _inputChanged = true;
    if (strlen(_input) + strlen(letter) + strlen(GetInputExtension()) >= sizeof(_input))
    {
        PlaySound(DsMenuSound::Refuse);
        return;
    }
    strcat(_input, letter);
    PlaySound(DsMenuSound::Move);
}

void DsMenuProcess::EraseLetter()
{
    int length = strlen(_input);
    if (length == 0)
        return;
    length--;
    while (length > 0 && (_input[length] & 0xC0) == 0x80)
        length--;
    _input[length] = 0;
    _inputChanged = true;
    PlaySound(DsMenuSound::Back);
}

void DsMenuProcess::FinishKeyboard()
{
    // spaces around a name are never meant
    int length = strlen(_input);
    while (length > 0 && _input[length - 1] == ' ')
        _input[--length] = 0;
    int spaces = strspn(_input, " ");
    memmove(_input, _input + spaces, length - spaces + 1);
    _pageChanged = true;
    if (_input[0] == 0)
    {
        PlaySound(DsMenuSound::Refuse);
        return;
    }

    char name[INPUT_LENGTH];
    strcpy(name, _input);
    strcat(name, GetInputExtension());
    bool isFolder = _operationToName == Operation::NewFolder || _library->GetEntry(_target).isFolder;
    DsText error;
    if (!FileOperations::IsAllowedName(name, isFolder, error))
    {
        PlaySound(DsMenuSound::Refuse);
        Say(error);
        return;
    }
    if (_operationToName == Operation::Rename && strcmp(name, _library->GetName(_target)) == 0)
    {
        BackToHome();
        return;
    }
    u32 folder = _target != GameLibrary::NO_ENTRY ? _library->GetEntry(_target).folder : _folder;
    StartRename(_operationToName, folder, name);
}

// ---------------- changing files ----------------

/// Checks a new path and starts the change that gives it: a rename, a move or a new folder.
void DsMenuProcess::StartRename(Operation operation, u32 folder, const char* name)
{
    const char* folderPath = folder == GameLibrary::NO_ENTRY ? _root : _library->GetPath(folder);
    bool needsSlash = folder != GameLibrary::NO_ENTRY;
    u32 newLength = strlen(folderPath) + needsSlash + strlen(name);
    bool fits = newLength < sizeof(_newPath);
    if (fits && operation != Operation::NewFolder && _library->GetEntry(_target).isFolder)
    {
        // everything in it gets a new path too
        u32 oldLength = strlen(_library->GetPath(_target));
        for (u32 i = 0; i < _library->GetCount(); i++)
        {
            const char* path = _library->GetPath(i);
            if (strncmp(path, _library->GetPath(_target), oldLength) == 0 && path[oldLength] == '/' &&
                strlen(path) - oldLength + newLength > MAX_MOVED_PATH)
            {
                fits = false;
            }
        }
    }
    if (!fits)
    {
        PlaySound(DsMenuSound::Refuse);
        Say(DsText::ErrorNameTooLong);
        return;
    }
    strcpy(_newPath, folderPath);
    if (needsSlash)
        strcat(_newPath, "/");
    strcat(_newPath, name);
    StartOperation(operation);
}

void DsMenuProcess::StartOperation(Operation operation)
{
    _oldPath[0] = 0;
    if (operation != Operation::NewFolder)
    {
        const LibraryEntry& entry = _library->GetEntry(_target);
        const char* name = _library->GetName(_target);
        const char* extension = strrchr(name, '.');
        u32 baseLength = extension ? extension - name : strlen(name);
        bool usesLoaderSave = !entry.isFolder && _fileTypes.GetFileType(name)->UsesLoaderSave();

        // a save belongs to a file by its name alone, so two games that only differ in
        // their extension share it. It stays with the one the loader uses it for.
        bool hasSameNameInFolder = false, hasSameLoaderNameInFolder = false;
        _sameNameElsewhere = false;
        for (u32 i = 0; i < _library->GetCount(); i++)
        {
            if (i == _target || _library->GetEntry(i).isFolder)
                continue;
            const char* otherName = _library->GetName(i);
            if (strcasecmp(otherName, name) == 0)
                _sameNameElsewhere = true;
            if (_library->GetEntry(i).folder == entry.folder && strncasecmp(otherName, name, baseLength) == 0 &&
                strrchr(otherName, '.') == otherName + baseLength)
            {
                hasSameNameInFolder = true;
                hasSameLoaderNameInFolder |= _fileTypes.GetFileType(otherName)->UsesLoaderSave();
            }
        }

        strcpy(_oldPath, _library->GetPath(_target));
        _operationItem.path = _oldPath;
        _operationItem.dirSector = entry.fileRef.GetDirSector();
        _operationItem.dirSectorOffset = entry.fileRef.GetDirSectorOffset();
        _operationItem.isFolder = entry.isFolder;
        _operationItem.hasSaveSlots = usesLoaderSave && !hasSameLoaderNameInFolder;
        _operationItem.hasSave = !entry.isFolder &&
            (usesLoaderSave ? !hasSameLoaderNameInFolder : !hasSameNameInFolder) &&
            (operation != Operation::Delete || IsSaveDeleted(_target));
    }
    _operation = operation;
    _operationDone = false;
    OpenPage(Page::Working);
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        if (_operation == Operation::NewFolder)
            _operationResult = FileOperations::CreateFolder(_newPath);
        else if (_operation == Operation::Delete)
            _operationResult = FileOperations::Delete(_operationItem, !_operationItem.isFolder && !_sameNameElsewhere);
        else
            _operationResult = FileOperations::Rename(_operationItem, _newPath,
                _operation == Operation::Rename && !_operationItem.isFolder && !_sameNameElsewhere);
        _operationDone = true;
        return TaskResult<void>::Completed();
    });
}

/// Brings the game data and the list up to date with a change on the card.
void DsMenuProcess::FinishOperation()
{
    Operation operation = _operation;
    _operation = Operation::None;
    _savesOpen = false;
    _savesGame = GameLibrary::NO_ENTRY;
    BackToHome();
    if (_operationResult != DsText::Done)
    {
        PlaySound(DsMenuSound::Refuse);
        Say(_operationResult);
        if (_operationResult == DsText::ErrorPartly)
            StartScan(false);
        return;
    }

    AppSettings& settings = _appSettingsService.GetAppSettings();
    const char* lastPath = settings.lastUsedFilePath;
    const char* oldName = _oldPath[0] ? strrchr(_oldPath, '/') + 1 : "";
    bool changed = false;
    if (operation == Operation::Delete)
    {
        if (!_operationItem.isFolder && !_sameNameElsewhere)
        {
            _gameDataService.RemoveEntry(oldName);
            changed = true;
        }
    }
    else if (operation != Operation::NewFolder)
    {
        u32 oldLength = strlen(_oldPath);
        if (_operationItem.isFolder)
            changed = _gameDataService.RenameFolder(_oldPath, _newPath);
        else if (!_sameNameElsewhere)
            changed = _gameDataService.RenameEntry(oldName, strrchr(_newPath, '/') + 1, _newPath);
        if (strncasecmp(lastPath, _oldPath, oldLength) == 0 &&
            (lastPath[oldLength] == 0 || (_operationItem.isFolder && lastPath[oldLength] == '/')) &&
            strlen(_newPath) + strlen(lastPath + oldLength) < sizeof(_newPath))
        {
            char path[sizeof(_newPath)];
            strcpy(path, _newPath);
            strcat(path, lastPath + oldLength);
            settings.lastUsedFilePath = path;
            SaveSettings();
        }
    }
    if (changed)
        _gameDataService.SaveAsync(&_ioTaskQueue);
    if (operation != Operation::Delete)
        strcpy(_pathToSelect, _newPath);
    PlaySound(DsMenuSound::Select);
    Say(DsText::Done);
    // the paths in the tiles are the old ones
    _tileCache.Clear();
    StartScan(false);
}

// ---------------- cheats ----------------

void DsMenuProcess::OpenCheats(u32 game, u32 slot)
{
    PlaySound(DsMenuSound::Select);
    _cheatsReady = false;
    _cheatsShown = false;
    _cheatsChanged = false;
    _cheatLevel = 0;
    _cheatSlot = slot;
    _cheatsAreNew = IsNewSave(game, slot);
    GetSaveName(game, slot, _cheatSaveName, sizeof(_cheatSaveName));
    strcpy(_oldPath, _library->GetPath(game));
    _target = game;
    OpenPage(Page::Cheats);
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        _cheats.reset();
        FastFileRef fileRef;
        if (_fileTypes.GetFileType(_oldPath) == &NdsFileType::sInstance && TileCache::FindFile(_oldPath, fileRef))
            _cheats = _launcher.GetCheatRepository().GetCheatsForGame(fileRef);
        if (_cheats)
        {
            const auto saveCheats = std::make_unique<SaveCheats>();
            saveCheats->Load(_oldPath);
            if (_cheatsAreNew)
                saveCheats->Clear(_cheatSlot);
            saveCheats->Apply(_cheatSlot, _cheats.get());
        }
        _cheatsReady = true;
        return TaskResult<void>::Completed();
    });
}

int DsMenuProcess::GetCheatCount() const
{
    if (!_cheatsShown || !_cheats)
        return 0;
    u32 count;
    _cheatCategories[_cheatLevel]->GetSubEntries(count);
    return count;
}

void DsMenuProcess::DrawCheats()
{
    char title[256];
    StringUtil::Copy(title, GetDsText(DsText::Cheats), sizeof(title));
    if (_cheatsShown && _cheats)
    {
        strcat(title, " - ");
        StringUtil::Copy(title + strlen(title),
            _cheatLevel == 0 ? _cheatSaveName : _cheatCategories[_cheatLevel]->GetName(), sizeof(title) - strlen(title));
    }
    int count = GetCheatCount();
    DrawTitle(title, GetDsText(DsText::BackHint), count ? GetDsText(DsText::CheatsOffHint) : "");
    if (count == 0)
    {
        _canvas.TextCentered(128, 92, GetDsText(_cheatsShown ? DsText::NoCheats : DsText::Working), DsMenuArt::INK_DIM);
        return;
    }
    u32 entryCount;
    const CheatEntry* entries = _cheatCategories[_cheatLevel]->GetSubEntries(entryCount);
    for (int i = _itemScroll; i < count; i++)
    {
        int y;
        if (!DrawListRow(i, y))
            break;
        const CheatEntry& entry = entries[i];
        if (entry.IsCheatCategory())
        {
            DsMenuArt::SmallFolder(_canvas, 22, y + 5);
        }
        else
        {
            _canvas.Fill(24, y + 6, 11, 11, 0xFFFFFF);
            _canvas.Box(24, y + 6, 11, 11, DsMenuArt::LINE);
            if (entry.GetIsCheatActive())
                _canvas.Fill(27, y + 9, 5, 5, _colors.dark);
        }
        char text[256];
        StringUtil::Copy(text, entry.GetName(), sizeof(text));
        Canvas::FitText(text, sizeof(text), 188);
        _canvas.Text(44, y + 8, text, DsMenuArt::INK);
    }
    DrawListBar(count);
}

void DsMenuProcess::ActivateCheat()
{
    int count = GetCheatCount();
    if (_item >= count)
        return;
    u32 entryCount;
    const CheatEntry* category = _cheatCategories[_cheatLevel];
    const CheatEntry* entries = category->GetSubEntries(entryCount);
    const CheatEntry& entry = entries[_item];
    _pageChanged = true;
    PlaySound(DsMenuSound::Select);
    if (entry.IsCheatCategory())
    {
        if (_cheatLevel + 1 == MAX_CHEAT_LEVELS)
            return;
        _cheatItems[_cheatLevel] = _item;
        _cheatCategories[++_cheatLevel] = &entry;
        _item = 0;
        _itemScroll = 0;
        return;
    }
    bool isActive = !entry.GetIsCheatActive();
    if (isActive && category->GetIsMaxOneCheatActive())
    {
        for (u32 i = 0; i < entryCount; i++)
            entries[i].SetIsCheatActive(false);
    }
    entry.SetIsCheatActive(isActive);
    _cheatsChanged = true;
}

void DsMenuProcess::TurnCheatsOff()
{
    if (!_cheats)
        return;
    PlaySound(DsMenuSound::Select);
    DisableCheats(_cheats.get());
    _cheatsChanged = true;
    _pageChanged = true;
}

void DsMenuProcess::DisableCheats(const CheatEntry* category)
{
    u32 count;
    const CheatEntry* entries = category->GetSubEntries(count);
    for (u32 i = 0; i < count; i++)
    {
        if (entries[i].IsCheatCategory())
            DisableCheats(&entries[i]);
        else
            entries[i].SetIsCheatActive(false);
    }
}

void DsMenuProcess::CloseCheats()
{
    _cheatsShown = false;
    if (_cheatsChanged)
    {
        if (_cheatsAreNew)
        {
            strcpy(_newCheatsPath, _oldPath);
            _newCheatsSlot = _cheatSlot;
        }
        if (_countedGame == _target && !_countRunning)
            _cheatCounts[_cheatSlot] = SaveCheats().Count(_cheatSlot, _cheats.get());
        else
            _countedGame = GameLibrary::NO_ENTRY;
        _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
        {
            const auto saveCheats = std::make_unique<SaveCheats>();
            // what can't be read isn't written over: the other saves have theirs in it
            bool isLoaded = saveCheats->Load(_oldPath);
            saveCheats->Store(_cheatSlot, _cheats.get());
            _cheatsFailed = !isLoaded || !saveCheats->Save(_oldPath);
            _cheats.reset();
            return TaskResult<void>::Completed();
        });
    }
    BackToHome();
}

// ---------------- questions ----------------

void DsMenuProcess::OpenQuestion(Question question)
{
    _question = question;
    // on No, the first one
    OpenPage(Page::Question);
}

void DsMenuProcess::DrawQuestion()
{
    char name[256];
    const char* lines[3];
    const char* title;
    if (_question == Question::Restart)
    {
        title = GetDsText(DsText::DsMenu);
        lines[0] = GetDsText(DsText::Restart1);
        lines[1] = GetDsText(DsText::Restart2);
        lines[2] = GetDsText(DsText::Restart3);
    }
    else if (_question == Question::PowerOff)
    {
        title = GetDsText(DsText::DsMenu);
        lines[0] = GetDsText(DsText::PowerOff1);
        lines[1] = GetDsText(DsText::PowerOff2);
        lines[2] = GetDsText(DsText::PowerOff3);
    }
    else
    {
        bool isFolder = _library->GetEntry(_target).isFolder;
        title = GetDsText(DsText::Delete);
        StringUtil::Copy(name, _library->GetName(_target), sizeof(name));
        lines[0] = name;
        lines[1] = GetDsText(isFolder ? DsText::DeleteFolder1 : DsText::DeleteGame1);
        lines[2] = GetDsText(isFolder ? DsText::DeleteFolder2 :
            IsSaveDeleted(_target) ? DsText::DeleteGame2 : DsText::DeleteGameOnly);
    }
    DrawTitle(title, GetDsText(DsText::BackHint), GetDsText(DsText::SelectHint));
    DsMenuArt::Frame(_canvas, 20, 44, 216, 62, 0xFFFFFF, 0xE6E9F0);
    char text[256];
    for (int i = 0; i < 3; i++)
    {
        StringUtil::Copy(text, lines[i], sizeof(text));
        Canvas::FitText(text, sizeof(text), 206);
        _canvas.TextCentered(128, 56 + i * 15, text, DsMenuArt::INK);
    }
    for (int i = 0; i < 2; i++)
    {
        DsMenuArt::Frame(_canvas, 40 + i * 96, 122, 80, 30);
        _canvas.TextCentered(80 + i * 96, 134, GetDsText(i ? DsText::Yes : DsText::No), DsMenuArt::INK);
    }
}

void DsMenuProcess::AnswerQuestion()
{
    if (_item == 0)
    {
        GoBack();
        return;
    }
    PlaySound(DsMenuSound::Select);
    if (_question == Question::Delete)
    {
        StartOperation(Operation::Delete);
        return;
    }
    if (_question == Question::Restart)
    {
        _systemMenu = std::make_unique<SystemMenu>();
        if (_systemMenu->StartReading())
        {
            OpenPage(Page::Working);
        }
        else
        {
            _systemMenu.reset();
            OpenQuestion(Question::PowerOff);
        }
        return;
    }
    // nothing may still be on its way to the card
    _ioTaskQueue.WaitForQueued();
    _gameDataService.SavePendingAsync(&_ioTaskQueue);
    _ioTaskQueue.WaitForQueued();
    OpenPage(Page::Working);
    power_turnOff();
}

void DsMenuProcess::DrawStarting()
{
    _canvas.Fill(0, 0, 256, 192, 0xFFFFFF);
    const char* title = nullptr;
    char text[GameTile::LINE_LENGTH];
    if (_target == GameLibrary::NO_ENTRY)
    {
        title = GetDsText(_appIsPictoChat ? DsText::PictoChat : DsText::DownloadPlay);
    }
    else
    {
        const GameTile* tile = _tileCache.Get(*_library, _target);
        if (tile && tile->hasIcon)
            _canvas.Icon(112, 62, tile->icon, tile->palette, 0, false);
        title = tile ? tile->lines[0] : _library->GetName(_target);
    }
    StringUtil::Copy(text, title, sizeof(text));
    Canvas::FitText(text, sizeof(text), 240);
    _canvas.TextCentered(128, 106, text, DsMenuArt::INK);
    _canvas.TextCentered(128, 126, GetDsText(DsText::Starting), DsMenuArt::INK_FAINT);
}
