#include "common.h"
#include <algorithm>
#include <string.h>
#include "core/StringUtil.h"
#include "core/mini-printf.h"
#include "romBrowser/FileType/Nds/NdsFileType.h"
#include "romBrowser/SaveFileName.h"
#include "backlightIpc.h"
#include "picoLoaderBootstrap.h"
#include "DsMenuProcess.h"

#define FILE_MENU_COUNT 6
#define FOOTER_Y        168

/// The files of a folder that moves get longer paths than the games in it: "saves/" and
/// one more letter for the extension.
#define MAX_MOVED_PATH  (255 - 7)

int DsMenuProcess::GetSettingCount()
{
    return usbDrive_isSupported() ? USB_DRIVE_ITEM + 1 : INFO_ITEM + 1;
}

void DsMenuProcess::UpdatePage()
{
    if (_page == Page::UsbDrive)
        UpdateUsbDrive();
    if (_page == Page::Cheats && !_cheatsShown && _cheatsRead == _cheatsAsked)
    {
        _cheatsShown = true;
        _cheatLevel = 0;
        _cheatCategories[0] = _cheats.get();
        _pageChanged = true;
    }
    if (_page == Page::Info && !_infoShown && _infoRead == _infoAsked)
    {
        _infoShown = true;
        _pageChanged = true;
    }
    if (_page == Page::Keyboard)
        UpdateHeldKey();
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
        DrawKeys();
    }
    // the keyboard has its own selector
    if (_page != Page::Keyboard && _page != Page::Info && _page != Page::UsbDrive && _page != Page::Working && _page != Page::Starting && !(_page == Page::Cheats && GetCheatCount() == 0))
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
        case Page::Info: DrawInfo(); break;
        case Page::UsbDrive: DrawUsbDrive(); break;
        case Page::File: DrawFileMenu(); break;
        case Page::Move: DrawMove(); break;
        case Page::Keyboard: DrawKeyboard(); break;
        case Page::Cheats: DrawCheats(); break;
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
    DsMenuArt::TopBar(_canvas, _colors);
    _canvas.TextCentered(128, 8, text, 0xFFFFFF);
    DsMenuArt::BottomBar(_canvas, _colors, hint1, hint2);
}

/// Draws the box of an item in a list, false when it isn't in view.
bool DsMenuProcess::DrawListRow(int item, int& y)
{
    if (item < _itemScroll || item >= _itemScroll + LIST_ROWS)
        return false;
    y = 25 + (item - _itemScroll) * 24;
    _canvas.Box(16, y, 224, 22, 0x888888);
    _canvas.Gradient(17, y + 1, 222, 20, 0xF8F8F8, 0xD8D8D8);
    return true;
}

void DsMenuProcess::DrawListBar(int count)
{
    if (count <= LIST_ROWS)
        return;
    int height = std::max(142 * LIST_ROWS / count, 4);
    _canvas.Fill(246, 25, 4, 142, 0xD8D8D8);
    _canvas.Fill(246, 25 + (142 - height) * _itemScroll / (count - LIST_ROWS), 4, height, 0x606060);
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
    if (_page == Page::File)
        return { 14 + _item / 3 * 114, 78 + _item % 3 * 30, 114, 26 };
    return { 14, 23 + (_item - _itemScroll) * 24, 228, 26 };
}

void DsMenuProcess::HandlePageKeys()
{
    if (_touching)
        return;
    switch (_page)
    {
        case Page::Settings:
        {
            MoveInList(GetSettingCount());
            if (_inputRepeater.Triggered(InputKey::DpadLeft))
                ChangeSetting(-1);
            else if (_inputRepeater.Triggered(InputKey::DpadRight | InputKey::A))
                ChangeSetting(1);
            else if (_inputRepeater.Triggered(InputKey::B | InputKey::Start))
                GoBack();
            break;
        }
        case Page::Info:
        case Page::UsbDrive:
        {
            if (_inputRepeater.Triggered(InputKey::B))
                GoBack();
            break;
        }
        case Page::File:
        {
            int oldItem = _item;
            // the menu of a save has two rows
            if (_targetSlot >= 0 && _inputRepeater.Triggered(InputKey::DpadUp | InputKey::DpadDown))
                _item = _item / 3 * 3 + 1 - _item % 3;
            else if (_inputRepeater.Triggered(InputKey::DpadUp))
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
        default:
            break;
    }
}

/// What B does.
void DsMenuProcess::GoBack()
{
    PlaySound(_page == Page::Keyboard ? DsMenuSound::Cancel : DsMenuSound::Back);
    if (_page == Page::Settings)
    {
        CloseSettings();
    }
    else if (_page == Page::Info)
    {
        ReturnToSettings(INFO_ITEM);
    }
    else if (_page == Page::UsbDrive)
    {
        // goes on in UpdateUsbDrive, once the card is free
        if (_usbPreparing)
            return;
        if (_usbState == IPC_USB_STATE_CONNECTED)
            OpenQuestion(Question::StopUsbDrive);
        else
            usbDrive_stop();
    }
    else if (_page == Page::Keyboard && _operationToName == Operation::Nickname)
    {
        ReturnToSettings(NICKNAME_ITEM);
    }
    else if (_page == Page::Move || _page == Page::Keyboard)
    {
        OpenPage(Page::File);
    }
    else if (_page == Page::Cheats)
    {
        if (_cheatsShown && _cheatLevel > 0)
        {
            _cheatLevel--;
            _item = _cheatItems[_cheatLevel];
            // this was how far the other list was scrolled
            _itemScroll = 0;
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
        OpenPage(Page::Home);
    }
}

void DsMenuProcess::HandlePageDrag()
{
    if (_page != Page::Settings && _page != Page::Move && (_page != Page::Cheats || !_cheatsShown))
        return;
    if (_touchStart.y < 24 || _touchStart.y >= 24 + LIST_ROWS * 24)
        return;
    int dy = _touchPoint.y - _touchStart.y;
    if (std::abs(dy) > 6)
        _dragged = true;
    if (!_dragged)
        return;

    // row by row, a row goes along once the pen is halfway to the next one
    int count = _page == Page::Settings ? GetSettingCount() : _page == Page::Move ? _folderCount : GetCheatCount();
    int rows = (std::abs(dy) + 12) / 24;
    int scroll = std::clamp(_touchScroll + (dy < 0 ? rows : -rows), 0, std::max(0, count - LIST_ROWS));
    if (scroll == _itemScroll)
        return;
    _itemScroll = scroll;
    _item = std::clamp(_item, scroll, scroll + LIST_ROWS - 1);
    _pageChanged = true;
}

void DsMenuProcess::HandlePageTap(const Point& point)
{
    int x = point.x, y = point.y;
    if (_page == Page::Starting || _page == Page::Working || (_page == Page::Cheats && !_cheatsShown))
        return;
    if (y >= FOOTER_Y)
    {
        // the two hints are buttons
        if (_page == Page::Keyboard && x < 128)
            EraseLetter();
        else if (x < 128)
            GoBack();
        else if (_page == Page::Settings)
            ChangeSetting(1);
        else if (_page == Page::File)
            ActivateFileMenu();
        else if (_page == Page::Move)
            MoveToFolder();
        else if (_page == Page::Keyboard)
            PressKey(_item);
        else if (_page == Page::Cheats)
            TurnCheatsOff();
        return;
    }
    switch (_page)
    {
        case Page::Settings:
        case Page::Move:
        case Page::Cheats:
        {
            int count = _page == Page::Settings ? GetSettingCount() : _page == Page::Move ? _folderCount : GetCheatCount();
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
                int left = 14 + i / 3 * 114, top = 78 + i % 3 * 30;
                if (x >= left && x < left + 114 && y >= top && y < top + 26 && (_targetSlot < 0 || i % 3 != 2))
                {
                    _item = i;
                    ActivateFileMenu();
                    return;
                }
            }
            break;
        }
        case Page::Keyboard:
            HandleKeyboardTap();
            break;
        default:
            break;
    }
}

// ---------------- settings ----------------

DsText DsMenuProcess::GetSettingName(int item)
{
    static const DsText names[] =
    {
        DsText::LastGame, DsText::AppsPosition, DsText::Folders, DsText::HiddenFiles, DsText::SortBy, DsText::Sounds,
        DsText::Language, DsText::Keyboard, DsText::Nickname, DsText::Color, DsText::ConsoleMessage, DsText::Info,
        DsText::UsbDrive
    };
    return names[item];
}

void DsMenuProcess::DrawSettings()
{
    // each in its own language, to find the way back
    static const char* const languages[] =
        { nullptr, "日本語", "English", "Français", "Deutsch", "Italiano", "Español" };
    static const char* const keyboards[] = { nullptr, "QWERTY", "AZERTY", "QWERTZ", "かな" };
    static const DsText positions[] = { DsText::Top, DsText::Bottom, DsText::Hidden };
    const char* const values[SETTING_COUNT] =
    {
        GetDsText(_settings.showLastGame ? DsText::Shown : DsText::Hidden),
        GetDsText(positions[(u32)_settings.appsPosition]),
        GetDsText(_settings.showFolders ? DsText::Browse : DsText::OneList),
        GetDsText(_settings.showHiddenFiles ? DsText::Shown : DsText::Hidden),
        GetDsText(_settings.sort == DsMenuSort::Recent ? DsText::Recent : DsText::Name),
        GetDsText(_settings.sounds ? DsText::On : DsText::Off),
        _settings.language == DsMenuLanguage::Console ? GetDsText(DsText::FromConsole) : languages[(u32)_settings.language],
        _settings.keyboard == DsMenuKeyboard::Automatic ? GetDsText(DsText::Automatic) : keyboards[(u32)_settings.keyboard],
        _settings.nickname.GetString()[0] ? _settings.nickname.GetString() : GetDsText(DsText::FromConsole),
        GetDsText(DsText::FromConsole),
        GetDsText(_settings.showSystemMenuNote ? DsText::Shown : DsText::Hidden)
    };
    DrawTitle(GetDsText(DsText::Settings), GetDsText(DsText::BackHint), GetDsText(DsText::ChangeHint));
    // yellow, light green and the like can't be read on the light rows
    u32 color = _colors.dark;
    int brightness = (((color >> 16) & 255) * 3 + ((color >> 8) & 255) * 6 + (color & 255)) / 10;
    if (brightness > 120)
        color = Canvas::Mix(color, 0, brightness - 100, brightness);
    for (int i = 0; i < SETTING_COUNT; i++)
    {
        int y;
        if (!DrawListRow(i, y))
            continue;
        _canvas.Text(24, y + 8, GetDsText(GetSettingName(i)), DsMenuArt::INK);
        // the name is typed on another page
        if (i != NICKNAME_ITEM)
            DsMenuArt::Arrow(_canvas, 149, y + 7, false, 0x888888);
        if (i == COLOR_ITEM && _settings.color >= 0)
        {
            _canvas.Box(172, y + 5, 40, 12, 0x606060);
            _canvas.Fill(173, y + 6, 38, 10, _colors.dark);
        }
        else
        {
            char text[64];
            StringUtil::Copy(text, values[i], sizeof(text));
            Canvas::FitText(text, sizeof(text), 72);
            _canvas.TextCentered(192, y + 8, text, color);
        }
        DsMenuArt::Arrow(_canvas, 230, y + 7, true, 0x888888);
    }
    int y;
    if (DrawListRow(INFO_ITEM, y))
    {
        _canvas.Text(24, y + 8, GetDsText(DsText::Info), DsMenuArt::INK);
        DsMenuArt::Arrow(_canvas, 230, y + 7, true, 0x888888);
    }
    if (GetSettingCount() > USB_DRIVE_ITEM && DrawListRow(USB_DRIVE_ITEM, y))
    {
        _canvas.Text(24, y + 8, GetDsText(DsText::UsbDrive), DsMenuArt::INK);
        DsMenuArt::Arrow(_canvas, 230, y + 7, true, 0x888888);
    }
    DrawListBar(GetSettingCount());
}

void DsMenuProcess::ChangeSetting(int direction)
{
    if (_item == INFO_ITEM)
    {
        if (direction > 0)
            OpenInfo();
        return;
    }
    if (_item == USB_DRIVE_ITEM)
    {
        if (direction > 0)
            OpenUsbDrive();
        return;
    }
    if (_item == NICKNAME_ITEM)
    {
        if (direction > 0)
        {
            PlaySound(DsMenuSound::Open);
            OpenKeyboard(Operation::Nickname);
        }
        return;
    }
    switch (_item)
    {
        case LAST_GAME_ITEM:
            _settings.showLastGame = !_settings.showLastGame;
            break;
        case APPS_ITEM:
        {
            const int count = (int)DsMenuAppsPosition::Count;
            _settings.appsPosition = (DsMenuAppsPosition)(((int)_settings.appsPosition + count + direction) % count);
            break;
        }
        case FOLDERS_ITEM:
            _settings.showFolders = !_settings.showFolders;
            break;
        case HIDDEN_FILES_ITEM:
            _settings.showHiddenFiles = !_settings.showHiddenFiles;
            _hiddenFilesChanged = !_hiddenFilesChanged;
            break;
        case SORT_ITEM:
            _settings.sort = _settings.sort == DsMenuSort::Name ? DsMenuSort::Recent : DsMenuSort::Name;
            break;
        case SOUNDS_ITEM:
            _settings.sounds = !_settings.sounds;
            break;
        case LANGUAGE_ITEM:
        {
            const int count = (int)DsMenuLanguage::Count;
            _settings.language = (DsMenuLanguage)(((int)_settings.language + count + direction) % count);
            ApplyLook();
            // the titles of the games follow it
            _tileCache.Clear();
            break;
        }
        case KEYBOARD_ITEM:
        {
            const int count = (int)DsMenuKeyboard::Count;
            _settings.keyboard = (DsMenuKeyboard)(((int)_settings.keyboard + count + direction) % count);
            break;
        }
        case COLOR_ITEM:
            // 16 colors, and the one of the console before them
            _settings.color = (_settings.color + 1 + 17 + direction) % 17 - 1;
            ApplyLook();
            break;
        case NOTE_ITEM:
            _settings.showSystemMenuNote = !_settings.showSystemMenuNote;
            _topScreen.SetSystemMenuNote(_settings.showSystemMenuNote);
            break;
    }
    _settingsChanged = true;
    _pageChanged = true;
    PlaySound(direction < 0 ? DsMenuSound::Down : DsMenuSound::Up);
}

/// Back from a page that one of the settings opened.
void DsMenuProcess::ReturnToSettings(int item)
{
    OpenPage(Page::Settings);
    _item = item;
    _itemScroll = std::max(0, item - LIST_ROWS + 1);
    _previewOutdated = true;
}

void DsMenuProcess::CloseSettings()
{
    if (_settingsChanged)
    {
        SaveSettings();
        _settingsChanged = false;
        _savesOpen = false;
        _savesGame = GameLibrary::NO_ENTRY;
        if (!_settings.showFolders)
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
    OpenPage(Page::Home);
}

// ---------------- file menu ----------------

void DsMenuProcess::OpenFileMenu(u32 entry, int saveSlot)
{
    if (_scanRunning)
    {
        // the files can only be changed when it is known where they are
        PlaySound(DsMenuSound::Refuse);
        Say(DsText::Reading);
        return;
    }
    PlaySound(DsMenuSound::Open);
    _target = entry;
    _targetSlot = saveSlot;
    OpenPage(Page::File);
}

void DsMenuProcess::DrawFileMenu()
{
    if (_targetSlot >= 0)
    {
        DrawSaveMenu();
        return;
    }
    DrawTitle(GetDsText(DsText::File), GetDsText(DsText::BackHint), GetDsText(DsText::SelectHint));
    _canvas.Fill(16, 25, 224, 48, 0xFFFFFF);
    _canvas.Box(16, 25, 224, 48, 0x888888);

    bool isGame = false;
    const GameDataEntry* data = nullptr;
    char text[256];
    if (_target == GameLibrary::NO_ENTRY)
    {
        StringUtil::Copy(text, _folder == GameLibrary::NO_ENTRY ? GetDsText(DsText::SdCard) : _library->GetName(_folder),
            sizeof(text));
        Canvas::FitText(text, sizeof(text), 208);
        _canvas.Text(24, 32, text, DsMenuArt::INK);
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
            mini_snprintf(text, sizeof(text), GetDsText(count == 1 ? DsText::SaveCount1 : DsText::SaveCount), count);
        else
            mini_snprintf(text, sizeof(text), GetDsText(count == 1 ? DsText::GameCount1 : DsText::GameCount), count);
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
        DsText::Rename, DsText::Move,
        DsText::NewFolder,
        data && data->favorite ? DsText::NotFavorite : DsText::Favorite,
        data && data->completed ? DsText::NotCompleted : DsText::Completed,
        DsText::Delete
    };
    for (int i = 0; i < FILE_MENU_COUNT; i++)
    {
        int x = 16 + i / 3 * 114, y = 80 + i % 3 * 30;
        bool canUse = i == 2 || (_target != GameLibrary::NO_ENTRY && (isGame || i < 2 || i == 5));
        _canvas.Box(x, y, 110, 22, 0x606060);
        _canvas.Gradient(x + 1, y + 1, 108, 20, 0xF8F8F8, 0xD0D0D0);
        _canvas.TextCentered(x + 55, y + 8, GetDsText(names[i]),
            !canUse ? 0xA0A0A0 : i == 5 ? 0xA81420 : DsMenuArt::INK);
    }
}

/// The same page for one save, which leaves the game and its other saves alone.
void DsMenuProcess::DrawSaveMenu()
{
    DrawTitle(GetDsText(DsText::Save), GetDsText(DsText::BackHint), GetDsText(DsText::SelectHint));
    _canvas.Fill(16, 25, 224, 48, 0xFFFFFF);
    _canvas.Box(16, 25, 224, 48, 0x888888);

    const GameDataEntry* data = _gameDataService.GetEntry(_library->GetName(_target));
    const GameSaveInfo* info = _gameDataService.GetSaveInfo(_library->GetName(_target), _targetSlot);
    bool isFavorite = _targetSlot == 0 ? data && data->favorite : info && info->favorite;
    bool isCompleted = _targetSlot == 0 ? data && data->completed : info && info->completed;
    bool exists = _library->GetEntry(_target).saveSlots & (1 << _targetSlot);
    char text[256];
    GetSaveName(_target, _targetSlot, text, sizeof(text));
    Canvas::FitText(text, sizeof(text), 184);
    _canvas.Text(24, 32, text, DsMenuArt::INK);
    if (isFavorite)
        DsMenuArt::Heart(_canvas, 225, 31);
    if (isCompleted)
        DsMenuArt::Check(_canvas, isFavorite ? 216 : 225, 31, 0x0A8A3A);
    if (exists && BuildSaveFileName(_library->GetName(_target), _targetSlot, text, sizeof(text)))
    {
        Canvas::FitText(text, sizeof(text), 208);
        _canvas.Text(24, 45, text, DsMenuArt::INK_DIM);
    }
    bool isLastUsed = GetSaveDate(_target, _targetSlot, text);
    _canvas.Text(24, 58, text, DsMenuArt::INK_DIM);
    if (isLastUsed)
        _canvas.TextRight(232, 58, GetDsText(DsText::LastUsed), DsMenuArt::INK_DIM);

    // in the places of the other menu, without its last row
    const DsText names[FILE_MENU_COUNT] =
    {
        DsText::Rename, DsText::Delete, DsText::Count,
        isFavorite ? DsText::NotFavorite : DsText::Favorite,
        isCompleted ? DsText::NotCompleted : DsText::Completed,
        DsText::Count
    };
    for (int i = 0; i < FILE_MENU_COUNT; i++)
    {
        if (names[i] == DsText::Count)
            continue;
        int x = 16 + i / 3 * 114, y = 80 + i % 3 * 30;
        _canvas.Box(x, y, 110, 22, 0x606060);
        _canvas.Gradient(x + 1, y + 1, 108, 20, 0xF8F8F8, 0xD0D0D0);
        _canvas.TextCentered(x + 55, y + 8, GetDsText(names[i]),
            i != 1 ? DsMenuArt::INK : exists ? 0xA81420 : 0xA0A0A0);
    }
}

void DsMenuProcess::ActivateSaveMenu()
{
    const LibraryEntry& game = _library->GetEntry(_target);
    const char* name = _library->GetName(_target);
    if (_item == 0)
    {
        PlaySound(DsMenuSound::Open);
        OpenKeyboard(Operation::RenameSave);
        return;
    }
    if (_item == 1)
    {
        if (!(game.saveSlots & (1 << _targetSlot)))
        {
            PlaySound(DsMenuSound::Refuse);
            return;
        }
        // two games that only differ in their extension have the same saves
        const char* extension = strrchr(name, '.');
        u32 baseLength = extension ? extension - name : strlen(name);
        for (u32 i = 0; i < _library->GetCount(); i++)
        {
            const char* otherName = _library->GetName(i);
            if (i != _target && !_library->GetEntry(i).isFolder && _library->GetEntry(i).folder == game.folder &&
                strncasecmp(otherName, name, baseLength) == 0 && strrchr(otherName, '.') == otherName + baseLength &&
                _fileTypes.GetFileType(otherName)->UsesLoaderSave())
            {
                PlaySound(DsMenuSound::Refuse);
                Say(DsText::ErrorSharedSave);
                return;
            }
        }
        PlaySound(DsMenuSound::Open);
        OpenQuestion(Question::DeleteSave);
        return;
    }

    PlaySound(DsMenuSound::Select);
    ToggleMark(_item == 3);
}

/// For the game or the save the file menu is open for. The main save's marks are the game's.
void DsMenuProcess::ToggleMark(bool isFavorite)
{
    const char* name = _library->GetName(_target);
    const char* path = _library->GetPath(_target);
    const GameTile* tile = _tileCache.Get(*_library, _target);
    const char* gameCode = tile && tile->gameCode[0] ? tile->gameCode : nullptr;
    if (_targetSlot > 0)
        _gameDataService.ToggleSaveMark(name, _targetSlot, isFavorite, gameCode);
    else if (isFavorite)
        _gameDataService.ToggleFavorite(name, gameCode, path);
    else
        _gameDataService.ToggleCompleted(name, gameCode, path);
    _gameDataService.SaveAsync(&_ioTaskQueue);
    _pageChanged = true;
    // the preview on the top screen has the marks too, so draw it again
    _previewOutdated = true;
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
    if (_targetSlot >= 0)
    {
        ActivateSaveMenu();
        return;
    }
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
    // the keyboard and the questions come up with another sound than a list
    PlaySound(_item == 0 || _item == 2 || _item == 5 ? DsMenuSound::Open : DsMenuSound::Select);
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
            ToggleMark(_item == 3);
            break;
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
        else if (_operation == Operation::DeleteSave)
            _operationResult = FileOperations::DeleteSave(_operationItem, _targetSlot);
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
    if (operation == Operation::DeleteSave && _operationResult == DsText::Done)
    {
        OpenPage(Page::Home);
        _gameDataService.ClearSaveInfo(_library->GetName(_target), _targetSlot);
        _gameDataService.SaveAsync(&_ioTaskQueue);
        _library->RemoveSave(_target, _targetSlot);
        // a new save in its place starts without cheats
        _newCheatsPath[0] = 0;
        _countedGame = GameLibrary::NO_ENTRY;
        OpenSaves(_target);
        _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
        {
            _library->WriteIndex(_settings.showHiddenFiles);
            return TaskResult<void>::Completed();
        });
        PlaySound(DsMenuSound::Select);
        Say(DsText::Done);
        return;
    }
    _savesOpen = false;
    _savesGame = GameLibrary::NO_ENTRY;
    OpenPage(Page::Home);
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
        {
            // the data goes by the file name, so what another game with the new name has stays
            const char* newName = strrchr(_newPath, '/') + 1;
            bool isTaken = false;
            for (u32 i = 0; i < _library->GetCount(); i++)
            {
                isTaken |= !_library->GetEntry(i).isFolder && strcasecmp(_library->GetName(i), newName) == 0 &&
                    strcasecmp(_library->GetPath(i), _oldPath) != 0;
            }
            if (!isTaken)
                changed = _gameDataService.RenameEntry(oldName, newName, _newPath);
        }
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
    PlaySound(DsMenuSound::Open);
    _cheatsAsked++;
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
        _cheatsRead = _cheatsRead + 1;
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
    // a save without any choices left
    SaveCheats none;
    none.Clear(0);
    none.Apply(0, _cheats.get());
    _cheatsChanged = true;
    _pageChanged = true;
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
        strcpy(_writtenCheatsPath, _oldPath);
        _writtenCheatsSlot = _cheatSlot;
        _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
        {
            const auto saveCheats = std::make_unique<SaveCheats>();
            // what can't be read isn't written over: the other saves have theirs in it
            bool isLoaded = saveCheats->Load(_writtenCheatsPath);
            saveCheats->Store(_writtenCheatsSlot, _cheats.get());
            _cheatsFailed = !isLoaded || !saveCheats->Save(_writtenCheatsPath);
            _cheats.reset();
            return TaskResult<void>::Completed();
        });
    }
    OpenPage(Page::Home);
}

// ---------------- questions ----------------

void DsMenuProcess::OpenQuestion(Question question)
{
    _question = question;
    if (question == Question::Restart)
    {
        OpenPopup(GetDsText(DsText::Restart1), GetDsText(DsText::Restart2), nullptr);
    }
    else if (question == Question::StopUsbDrive)
    {
        bool isWriting = _usbActivity == UsbActivity::Writing;
        OpenPopup(GetDsText(isWriting ? DsText::UsbStopWriting1 : DsText::UsbStop1),
            GetDsText(isWriting ? DsText::UsbStopWriting2 : DsText::UsbStop2), GetDsText(DsText::UsbStop3));
    }
    else if (question == Question::PowerOff)
    {
        OpenPopup(GetDsText(DsText::PowerOff1), GetDsText(DsText::PowerOff2), GetDsText(DsText::PowerOff3));
    }
    else if (question == Question::DeleteSave)
    {
        char name[GameSaveInfo::kMaxNameBytes + 24];
        GetSaveName(_target, _targetSlot, name, sizeof(name));
        OpenPopup(name, GetDsText(DsText::DeleteSave1), GetDsText(DsText::DeleteSave2));
    }
    else
    {
        bool isFolder = _library->GetEntry(_target).isFolder;
        OpenPopup(_library->GetName(_target), GetDsText(isFolder ? DsText::DeleteFolder1 : DsText::DeleteGame1),
            GetDsText(isFolder ? DsText::DeleteFolder2 : IsSaveDeleted(_target) ? DsText::DeleteGame2 : DsText::DeleteGameOnly));
    }
}

void DsMenuProcess::HandlePopupKeys()
{
    if (_touching)
        return;
    if (_inputRepeater.Triggered(InputKey::A))
        AnswerQuestion(true);
    else if (_inputRepeater.Triggered(InputKey::B))
        AnswerQuestion(false);
}

void DsMenuProcess::HandlePopupTap(const Point& point)
{
    if (point.y < FOOTER_Y)
        return;
    if (point.x >= 31 && point.x < 111)
        AnswerQuestion(false);
    else if (point.x >= 144 && point.x < 224)
        AnswerQuestion(true);
}

void DsMenuProcess::AnswerQuestion(bool isYes)
{
    _popupOpen = false;
    // the card may have been read again meanwhile, without the game
    if (!isYes || ((_question == Question::Delete || _question == Question::DeleteSave) &&
        _target == GameLibrary::NO_ENTRY))
    {
        PlaySound(DsMenuSound::Cancel);
        // an app that couldn't start leaves an empty page
        if (_page == Page::Working || _page == Page::Starting)
            OpenPage(Page::Home);
        return;
    }
    PlaySound(DsMenuSound::Open);
    if (_question == Question::Delete)
    {
        StartOperation(Operation::Delete);
        return;
    }
    if (_question == Question::DeleteSave)
    {
        StartOperation(Operation::DeleteSave);
        return;
    }
    if (_question == Question::StopUsbDrive)
    {
        usbDrive_stop();
        return;
    }
    if (_question == Question::Restart)
    {
        OpenPage(Page::Working);
        StartSystemMenu(SystemMenu::App::Menu);
        return;
    }
    FinishSaving();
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
