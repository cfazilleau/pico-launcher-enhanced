#include "common.h"
#include <algorithm>
#include <stdlib.h>
#include <string.h>
#include "core/StringUtil.h"
#include "DsMenuProcess.h"

// The keyboard of the console's own menu, as on the page for the personal message there.
// The pages with Japanese letters and with small faces are left out: file names can't do
// much with those.

#define CELLS_IN_ROW        13
#define CELL_COUNT          (CELLS_IN_ROW * 2)
#define TAB_COUNT           3
/// How long the backspace key is held before it goes on, and the time from one letter to
/// the next, in frames.
#define ERASE_DELAY         25
#define ERASE_INTERVAL      6

#define KEY_COLOR           0xE8E8E8
#define WIDE_KEY_COLOR      0xC8C8C8
#define PANEL_COLOR         0xF8F8F8
#define EDGE_COLOR          0x505050
#define KEY_ON_COLOR        0x98D8F8
#define WIDE_KEY_ON_COLOR   0xB0D0E8
#define TEXT_ON_COLOR       0x0068F8

/// A row of keys, 16 apart.
struct KeyRow
{
    int x;
    int y;
    const char* letters;
    const char* shiftLetters;
};

static const KeyRow sLetterRows[] =
{
    { 44, 65, "1234567890-=", "!@#$%^&*()_+" },
    { 53, 80, "qwertyuiop", "QWERTYUIOP" },
    { 60, 96, "asdfghjkl", "ASDFGHJKL" },
    { 68, 112, "zxcvbnm,./", "ZXCVBNM<>?" },
    { 76, 128, ";'", ":~" },
    { 188, 128, "[]", "{}" }
};

static const char* const sSignRows[2][5] =
{
    { "àáâäèéêëìíî", "ïòóôöœùúûüç", "ñßÀÁÂÄÈÉÊËÌ", "ÍÎÏÒÓÔÖŒÙÚÛ", "ÜÇÑ¡¿€¢£" },
    { "!?&″'～:;@~_", "+-*/×÷=→←↑↓", "「」“”()<>{}•", "%※〒#♭♪±$¢£\\", "^°|／＼∞∴…™©®" }
};

/// Five lines of three dots for each letter on the wide keys, the leftmost one in the
/// highest bit.
static u32 getSmallLetter(char letter)
{
    switch (letter)
    {
        case 'A': return 0b010'101'111'101'101;
        case 'C': return 0b011'100'100'100'011;
        case 'E': return 0b111'100'110'100'111;
        case 'F': return 0b111'100'111'100'100;
        case 'H': return 0b101'101'111'101'101;
        case 'I': return 0b100'100'100'100'100;
        case 'P': return 0b110'101'110'100'100;
        case 'S': return 0b011'100'111'001'110;
        default: return 0b111'010'010'010'010;
    }
}

static void drawSmallText(Canvas& canvas, int x, int y, const char* text, int right, u32 color)
{
    for (; *text; text++)
    {
        u32 dots = getSmallLetter(*text);
        for (int i = 0; i < 15; i++)
        {
            if ((dots & (0x4000 >> i)) && x + i % 3 < right)
                canvas.Pixel(x + i % 3, y + i / 3, color);
        }
        x += *text == 'I' ? 2 : 4;
    }
}

static int countLetters(const char* text)
{
    int count = 0;
    for (; *text; text++)
        count += (*text & 0xC0) != 0x80;
    return count;
}

/// Copies the first letter of UTF-8 text and gives what comes after it.
static const char* copyLetter(const char* text, char* letter)
{
    do
        *letter++ = *text++;
    while ((*text & 0xC0) == 0x80);
    *letter = 0;
    return text;
}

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
    else if (operation == Operation::RenameSave)
    {
        GetSaveName(_target, _targetSlot, _input, sizeof(_input));
    }
    _shift = false;
    _caps = false;
    _keyTab = 0;
    _heldKey = -1;
    OpenPage(Page::Keyboard);
    LayOutKeys();
}

/// The part of the name that stays, "" for a folder.
const char* DsMenuProcess::GetInputExtension() const
{
    if (_operationToName != Operation::Rename || _library->GetEntry(_target).isFolder)
        return "";
    const char* extension = strrchr(_library->GetName(_target), '.');
    return extension ? extension : "";
}

// ---------------- keys ----------------

void DsMenuProcess::AddKey(KeyType type, int x, int y, int width, const char* text)
{
    // the first and the last row of the letters are a line less high
    int height = _keyTab == 0 && (y == 65 || y == 128) ? 14 : 15;
    _keys[_keyCount++] = { type, (u8)x, (u8)y, (u8)width, (u8)height, text };
}

/// Lists the keys that there are now, row by row.
void DsMenuProcess::LayOutKeys()
{
    _keyCount = 0;
    if (_keyTab == 0)
    {
        for (int i = 0; i < 6; i++)
        {
            const KeyRow& row = sLetterRows[i];
            if (i == 2)
                AddKey(KeyType::Caps, 42, 96, 17, "CAPS");
            else if (i == 3)
                AddKey(KeyType::Shift, 42, 112, 25, "SHIFT");
            else if (i == 5)
                AddKey(KeyType::Space, 108, 128, 79, "SPACE");
            // caps lock is only for letters
            bool isUpper = _shift || (_caps && i >= 1 && i <= 3);
            for (int j = 0; row.letters[j]; j++)
            {
                bool isLetter = row.letters[j] >= 'a' && row.letters[j] <= 'z';
                AddKey(KeyType::Letter, row.x + j * 16, row.y, 15,
                    (isUpper && (_shift || isLetter) ? row.shiftLetters : row.letters) + j);
            }
            if (i == 1)
                AddKey(KeyType::Erase, 213, 80, 25, "");
        }
    }
    else
    {
        for (int i = 0; i < 5; i++)
        {
            int y = 64 + i * 16;
            const char* text = sSignRows[_keyTab - 1][i];
            char letter[5];
            for (int j = 0; *text; j++)
            {
                // the keys on the left are a bit wider
                if (Canvas::HasLetter(text))
                    AddKey(KeyType::Letter, j == 0 ? 42 : 44 + j * 16, y, j == 0 ? 17 : 15, text);
                text = copyLetter(text, letter);
            }
            if (i == 1)
                AddKey(KeyType::Erase, 220, y, 18, "");
            else if (i == 4)
                AddKey(KeyType::Space, 220, y, 18, "SPACE");
        }
    }
    AddKey(KeyType::Cancel, 42, 144, 96, GetDsText(DsText::Cancel));
    AddKey(KeyType::Confirm, 142, 144, 96, GetDsText(DsText::Confirm));
}

/// The key at a place on the touch screen, -1 for none. The gaps belong to the key before.
int DsMenuProcess::FindKey(const Point& point) const
{
    for (int i = 0; i < _keyCount; i++)
    {
        const Key& key = _keys[i];
        if (point.x >= key.x && point.x <= key.x + key.width && point.y >= key.y && point.y <= key.y + key.height)
            return i;
    }
    return -1;
}

/// The key above or below the selected one, from one end to the other.
int DsMenuProcess::FindKeyInNextRow(int direction) const
{
    const Key& from = _keys[_item];
    int first = _item;
    while (_keys[first].y == from.y)
        first = (first + direction + _keyCount) % _keyCount;
    int best = first;
    for (int i = 0; i < _keyCount; i++)
    {
        int center = from.x * 2 + from.width;
        if (_keys[i].y == _keys[first].y && abs(_keys[i].x * 2 + _keys[i].width - center) <
            abs(_keys[best].x * 2 + _keys[best].width - center))
        {
            best = i;
        }
    }
    return best;
}

int DsMenuProcess::FindKeyInRow(int direction) const
{
    int item = _item + direction;
    if (item >= 0 && item < _keyCount && _keys[item].y == _keys[_item].y)
        return item;
    item = _item;
    while (item - direction >= 0 && item - direction < _keyCount && _keys[item - direction].y == _keys[_item].y)
        item -= direction;
    return item;
}

// ---------------- drawing ----------------

void DsMenuProcess::DrawInput()
{
    // the stripes at the left end
    static const u32 stripes[14] =
    {
        0xE0E0E0, 0xD0D0D0, 0xF0F0F0, 0xD0D0D0, 0xC0C0C0, 0xF0F0F0, 0xC0C0C0,
        0xB0B0B0, 0xF0F0F0, 0xB0B0B0, 0xA0A0A0, 0xF0F0F0, 0xA0A0A0, 0x787878
    };
    for (int i = 0; i < 14; i++)
    {
        _canvas.Fill(16 + i, 32, 1, 15, stripes[i]);
        _canvas.Fill(16 + i, 48, 1, 15, stripes[i]);
    }

    _canvas.Box(31, 31, 209, 33, 0x000000);
    _canvas.Fill(32, 47, 207, 1, 0x000000);
    for (int row = 0; row < 2; row++)
    {
        _canvas.Fill(32, 32 + row * 16, 207, 15, EDGE_COLOR);
        for (int column = 0; column < CELLS_IN_ROW; column++)
        {
            for (int line = 0; line < 13; line++)
                _canvas.Fill(33 + column * 16, 33 + row * 16 + line, 13, 1, line & 1 ? 0x484848 : 0x282828);
        }
    }

    // the end of the name is what is typed at
    const char* extension = GetInputExtension();
    int cursor = countLetters(_input);
    int length = cursor + 1 + countLetters(extension);
    int first = length > CELL_COUNT ? (length - CELL_COUNT + CELLS_IN_ROW - 1) / CELLS_IN_ROW * CELLS_IN_ROW : 0;
    first = std::min(first, cursor / CELLS_IN_ROW * CELLS_IN_ROW);
    const char* text = _input;
    for (int i = 0; i < std::min(length, first + CELL_COUNT); i++)
    {
        int x = 31 + (i - first) % CELLS_IN_ROW * 16, y = 31 + (i - first) / CELLS_IN_ROW * 16;
        if (i == cursor)
        {
            _canvas.Fill(x, y, 17, 16, EDGE_COLOR);
            _canvas.Fill(x + 1, y + 1, 15, 15, 0xF8F8F8);
            _canvas.Fill(x + 2, y + 2, 13, 13, 0xE06000);
            text = extension;
            continue;
        }
        char letter[5];
        text = copyLetter(text, letter);
        if (i >= first)
            _canvas.TextCentered(x + 9, y + 5, letter, i < cursor ? 0xF8F8F8 : DsMenuArt::INK_FAINT);
    }
}

/// Four corners of red dots around the selected key.
void DsMenuProcess::DrawKeySelector(const Key& key)
{
    bool isButton = key.type == KeyType::Cancel || key.type == KeyType::Confirm;
    int x = isButton ? key.x + 2 : key.x;
    int y = isButton ? 145 : key.y == 64 ? 65 : key.y == 128 ? 127 : key.y;
    int width = isButton ? 92 : key.width, height = isButton ? 13 : 15;
    for (int i = 0; i < 8; i++)
    {
        u32 color = i & 1 ? 0xF8F8F8 : 0xF80000;
        _canvas.Pixel(x + i, y, color);
        _canvas.Pixel(x + width - 1 - i, y, color);
        _canvas.Pixel(x + i, y + height - 1, color);
        _canvas.Pixel(x + width - 1 - i, y + height - 1, color);
        _canvas.Pixel(x, y + i, color);
        _canvas.Pixel(x, y + height - 1 - i, color);
        _canvas.Pixel(x + width - 1, y + i, color);
        _canvas.Pixel(x + width - 1, y + height - 1 - i, color);
    }
}

void DsMenuProcess::DrawKeys()
{
    // the corners are cut off, and stay as they are
    _canvas.Fill(41, 67, 198, 73, PANEL_COLOR);
    _canvas.Fill(40, 67, 1, 73, EDGE_COLOR);
    _canvas.Fill(239, 67, 1, 73, EDGE_COLOR);
    _canvas.Fill(44, 143, 192, 1, EDGE_COLOR);
    for (int i = 1; i < 4; i++)
    {
        int cut = 4 - i;
        for (int y : { 63 + i, 143 - i })
        {
            _canvas.Fill(40 + cut, y, 200 - cut * 2, 1, PANEL_COLOR);
            _canvas.Pixel(40 + cut, y, EDGE_COLOR);
            _canvas.Pixel(239 - cut, y, EDGE_COLOR);
        }
    }

    for (int i = 0; i < _keyCount; i++)
    {
        const Key& key = _keys[i];
        bool isOn = i == _heldKey || (key.type == KeyType::Caps && _caps) || (key.type == KeyType::Shift && _shift);
        u32 color = isOn ? WIDE_KEY_ON_COLOR : WIDE_KEY_COLOR;
        u32 textColor = isOn ? TEXT_ON_COLOR : EDGE_COLOR;
        if (key.type == KeyType::Letter)
        {
            _canvas.Fill(key.x, key.y, key.width, key.height, isOn ? KEY_ON_COLOR : KEY_COLOR);
            char letter[5];
            copyLetter(key.text, letter);
            // without the space after it
            int width = Canvas::MeasureText(letter) - 1;
            _canvas.Text(key.x + (key.width - width) / 2, key.y == 64 ? 69 : key.y == 128 ? 131 : key.y + 4, letter,
                isOn ? TEXT_ON_COLOR : DsMenuArt::INK);
        }
        else if (key.type == KeyType::Cancel || key.type == KeyType::Confirm)
        {
            DrawKeyboardButton(key, isOn);
        }
        else
        {
            _canvas.Fill(key.x, key.y, key.width, key.height, color);
            if (key.type == KeyType::Erase)
                DsMenuArt::Backspace(_canvas, key.x + (key.width == 25 ? 6 : 3), key.y + 4, textColor);
            else if (key.type == KeyType::Caps)
                drawSmallText(_canvas, 43, 101, key.text, 256, textColor);
            else if (key.type == KeyType::Shift)
                drawSmallText(_canvas, 46, 117, key.text, 256, textColor);
            else
                drawSmallText(_canvas, key.width == 18 ? 221 : 138, key.width == 18 ? 133 : 134, key.text,
                    key.x + key.width, textColor);
        }
    }
    DrawKeySelector(_keys[_item]);
}

/// The two under the keys, each with its outer corners cut off.
void DsMenuProcess::DrawKeyboardButton(const Key& key, bool isOn)
{
    bool isLeft = key.type == KeyType::Cancel;
    for (int line = 0; line < 16; line++)
    {
        // the last line is all edge
        int cut = line == 15 ? 4 : std::max({ 3 - line, line - 11, 0 });
        int left = isLeft ? 40 + cut : 140, right = isLeft ? 140 : 240 - cut;
        _canvas.Fill(left, 144 + line, right - left, 1, 0x000000);
        if (line == 15)
            continue;
        _canvas.Fill(left + 1, 144 + line, right - left - 2, 1, PANEL_COLOR);
        if (line < 14)
            _canvas.Fill(left + 2, 144 + line, right - left - 4, 1, isOn ? _colors.light : WIDE_KEY_COLOR);
    }
    _canvas.TextCentered(key.x + key.width / 2, 148, key.text, DsMenuArt::INK);
}

void DsMenuProcess::DrawKeyboard()
{
    DrawTitle(GetDsText(_operationToName == Operation::Rename ? DsText::Rename :
        _operationToName == Operation::RenameSave ? DsText::RenameSave : DsText::NewFolder),
        GetDsText(DsText::EraseHint), GetDsText(DsText::InputHint));
    // with black text here
    DsMenuArt::BottomBar(_canvas, _colors, GetDsText(DsText::EraseHint), GetDsText(DsText::InputHint), 0x000000);
    // finer squares than on the other pages
    for (int y = 24; y < 168; y++)
        _canvas.Fill(0, y, 256, 1, y % 16 == 15 ? 0xC0C0C0 : y & 1 ? 0xE0E0E0 : 0xF8F8F8);
    for (int x = 15; x < 256; x += 16)
        _canvas.Fill(x, 24, 1, 144, 0xC0C0C0);
    for (int i = 0; i < TAB_COUNT; i++)
        DsMenuArt::KeyboardTab(_canvas, 15, 64 + i * 16, i, i == _keyTab, _colors);
    DrawInput();
    DrawKeys();
}

// ---------------- input ----------------

void DsMenuProcess::HandleKeyboardKeys()
{
    int oldItem = _item;
    if (_inputRepeater.Triggered(InputKey::DpadLeft))
        _item = FindKeyInRow(-1);
    else if (_inputRepeater.Triggered(InputKey::DpadRight))
        _item = FindKeyInRow(1);
    else if (_inputRepeater.Triggered(InputKey::DpadUp))
        _item = FindKeyInNextRow(-1);
    else if (_inputRepeater.Triggered(InputKey::DpadDown))
        _item = FindKeyInNextRow(1);
    else if (_inputRepeater.Triggered(InputKey::A))
        PressKey(_item);
    else if (_inputRepeater.Triggered(InputKey::B))
        EraseLetter();
    else if (_inputRepeater.Triggered(InputKey::Y))
        OpenKeyTab((_keyTab + 1) % TAB_COUNT);
    else if (_inputRepeater.Triggered(InputKey::Start))
    {
        // as in the console's menu, so that it takes one more press
        _item = _keyCount - 1;
        _inputChanged = true;
        return;
    }
    if (_page != Page::Keyboard || _item == oldItem)
        return;
    // another page of keys has its own sound, and starts on the first one
    if (!_pageChanged)
        PlaySound(DsMenuSound::Move);
    _inputChanged = true;
}

/// Lights up the key below the stylus, and goes on erasing while that key is held.
void DsMenuProcess::UpdateHeldKey()
{
    int key = _touching ? FindKey(_touchStart) : -1;
    if (key >= 0 && FindKey(_touchPoint) != key)
        key = -1;
    if (key != _heldKey)
    {
        _heldKey = key;
        _heldFrames = 0;
        _inputChanged = true;
    }
    if (key < 0 || _keys[key].type != KeyType::Erase)
        return;
    _heldFrames++;
    if (_heldFrames >= ERASE_DELAY && (_heldFrames - ERASE_DELAY) % ERASE_INTERVAL == 0 && _input[0] != 0)
        EraseLetter();
}

void DsMenuProcess::HandleKeyboardTap()
{
    for (int i = 0; i < TAB_COUNT; i++)
    {
        if (_touchStart.x >= 15 && _touchStart.x < 32 && _touchStart.y >= 64 + i * 16 && _touchStart.y < 80 + i * 16)
        {
            if (i != _keyTab)
                OpenKeyTab(i);
            return;
        }
    }
    // a key does nothing when the stylus leaves it, or when it was held to erase
    int key = FindKey(_touchStart);
    if (key >= 0 && FindKey(_touchPoint) == key && !(_keys[key].type == KeyType::Erase && _heldFrames >= ERASE_DELAY))
        PressKey(key);
}

void DsMenuProcess::OpenKeyTab(int tab)
{
    PlaySound(DsMenuSound::Move);
    _keyTab = tab;
    _shift = false;
    _item = 0;
    _pageChanged = true;
    LayOutKeys();
}

void DsMenuProcess::PressKey(int index)
{
    const Key& key = _keys[index];
    _inputChanged = true;
    switch (key.type)
    {
        case KeyType::Letter:
        {
            char letter[5];
            copyLetter(key.text, letter);
            Type(letter);
            // it is for one letter
            if (_shift)
            {
                _shift = false;
                LayOutKeys();
            }
            break;
        }
        case KeyType::Space:
            Type(" ");
            break;
        case KeyType::Erase:
            EraseLetter();
            break;
        case KeyType::Caps:
        case KeyType::Shift:
        {
            PlaySound(DsMenuSound::Type);
            if (key.type == KeyType::Caps)
                _caps = !_caps;
            else
                _shift = !_shift;
            LayOutKeys();
            break;
        }
        case KeyType::Cancel:
            GoBack();
            break;
        case KeyType::Confirm:
            FinishKeyboard();
            break;
    }
}

void DsMenuProcess::Type(const char* letter)
{
    // the name of a save is only a label, but no file name can have these
    bool isLabel = _operationToName == Operation::RenameSave;
    u32 length = strlen(_input) + strlen(letter) + strlen(GetInputExtension());
    if ((!isLabel && strchr("\\/:*?\"<>|", letter[0])) || length > (isLabel ? GameSaveInfo::kMaxNameBytes : sizeof(_input) - 1))
    {
        PlaySound(DsMenuSound::Refuse);
        return;
    }
    strcat(_input, letter);
    PlaySound(DsMenuSound::Type);
}

void DsMenuProcess::EraseLetter()
{
    int length = strlen(_input);
    if (length == 0)
    {
        PlaySound(DsMenuSound::Refuse);
        return;
    }
    length--;
    while (length > 0 && (_input[length] & 0xC0) == 0x80)
        length--;
    _input[length] = 0;
    _inputChanged = true;
    PlaySound(DsMenuSound::Type);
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
    if (_operationToName == Operation::RenameSave)
    {
        // without a name it goes back to the one it had at first
        _gameDataService.SetSaveName(_library->GetName(_target), _targetSlot, "");
        char name[GameSaveInfo::kMaxNameBytes + 24];
        GetSaveName(_target, _targetSlot, name, sizeof(name));
        if (strcmp(_input, name) != 0)
            _gameDataService.SetSaveName(_library->GetName(_target), _targetSlot, _input);
        _gameDataService.SaveAsync(&_ioTaskQueue);
        PlaySound(DsMenuSound::Select);
        Say(DsText::Done);
        OpenPage(Page::Home);
        return;
    }
    if (_input[0] == 0)
    {
        PlaySound(DsMenuSound::Refuse);
        return;
    }

    char name[INPUT_LENGTH];
    strcpy(name, _input);
    strcat(name, GetInputExtension());
    bool isFolder = _operationToName == Operation::NewFolder || _library->GetEntry(_target).isFolder;
    if (!FileOperations::IsAllowedName(name, isFolder))
    {
        PlaySound(DsMenuSound::Refuse);
        Say(DsText::ErrorBadName);
        return;
    }
    if (_operationToName == Operation::Rename && strcmp(name, _library->GetName(_target)) == 0)
    {
        OpenPage(Page::Home);
        return;
    }
    u32 folder = _target != GameLibrary::NO_ENTRY ? _library->GetEntry(_target).folder : _folder;
    StartRename(_operationToName, folder, name);
}
