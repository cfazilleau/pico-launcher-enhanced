#include "common.h"
#include <math.h>
#include <string.h>
#include <nds/system.h>
#include <nds/arm9/cache.h>
#include <libtwl/dma/dmaNitro.h>
#include <libtwl/gfx/gfx.h>
#include <libtwl/gfx/gfxBackground.h>
#include <libtwl/gfx/gfxOam.h>
#include <libtwl/gfx/gfxPalette.h>
#include "core/mini-printf.h"
#include "core/StringUtil.h"
#include "backlightIpc.h"
#include "systemMenu/SystemGraphics.h"
#include "DsMenuText.h"
#include "DsMenuTopScreen.h"

/// The preview comes up from below the screen, and the clock and calendar move up for it.
#define PREVIEW_Y           144
#define PREVIEW_TRAVEL      48
#define CLOCK_TRAVEL        16
/// The first line of the preview in the canvas for sprites.
#define PREVIEW_LINE        16

#define CLOCK_X             63
#define CLOCK_Y             95
#define CALENDAR_X          127
#define CALENDAR_Y          47

/// 32 sprites of 32x16.
static u8 sSpriteTiles[256 * 64] alignas(32);
#define SPRITE_SIZE     (32 * 16)
#define STATUS_BAR_SIZE (8 * SPRITE_SIZE)

static int fromBcd(int value)
{
    return (value >> 4) * 10 + (value & 15);
}

static int daysInMonth(int year, int month)
{
    static const u8 days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    // every fourth year is a leap year from 2000 to 2099, all the clock can show
    return month == 2 && year % 4 == 0 ? 29 : days[month - 1];
}

/// 0 for Sunday. The clock's own day of the week counts from a day the user picks.
static int dayOfWeek(int year, int month, int day)
{
    static const u8 offsets[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (month < 3)
        year--;
    return (year + year / 4 - year / 100 + year / 400 + offsets[month - 1] + day) % 7;
}

static int divideDown(int value, int divisor)
{
    return (value < 0 ? value - divisor + 1 : value) / divisor;
}

DsMenuTopScreen::DsMenuTopScreen()
    : _canvas(256, 192), _sprites(256, 64)
{
    _canvas.SetSmallText(true);
    _userName[0] = 0;
}

void DsMenuTopScreen::SetUserName(const char* name)
{
    _framesToClock = 0;
    _second = -1;
    if (name[0])
    {
        StringUtil::Copy(_userName, name, sizeof(_userName));
        return;
    }
    // PersonalData is packed, so the letters are read one by one
    u32 length = PersonalData->nameLen > 10 ? 10 : PersonalData->nameLen;
    u32 position = 0;
    for (u32 i = 0; i < length; i++)
        position += EncodeUtf8(PersonalData->name[i], &_userName[position]);
    _userName[position] = 0;
}

void DsMenuTopScreen::InitVram()
{
    REG_BG3CNT_SUB = (1 << 14) | (1 << 7) | 1;
    gfx_setSubBg3Affine(256, 0, 0, 256, 0, 0);
    REG_BLDCNT_SUB = 0;
    // one extended bitmap background, and sprites
    REG_DISPCNT_SUB = 0x10005 | (1 << 11) | (1 << 4) | (2 << 20) | (1 << 12);
    _oam.Clear();
    _oam.Apply(GFX_OAM_SUB);
}

void DsMenuTopScreen::ShowPreview(const GameTile* tile, const char* fileName, bool isFavorite, bool isCompleted)
{
    // the title on one line, the maker, and the file
    char title[GameTile::LINE_LENGTH * 2 + 1];
    strcpy(title, tile->lines[0]);
    const char* maker = tile->lines[1];
    if (tile->lines[2][0])
    {
        strcat(title, " ");
        strcat(title, tile->lines[1]);
        maker = tile->lines[2];
    }
    int marksX = 251 - 11 * (isFavorite + isCompleted);
    DrawPreview(title, marksX - 54, maker, fileName);
    // the same marks as on the game's tile, right of the title
    if (isFavorite)
        DsMenuArt::Heart(_sprites, 240, PREVIEW_LINE + 5);
    if (isCompleted)
        DsMenuArt::Check(_sprites, marksX, PREVIEW_LINE + 5, 0x0A8A3A);
    DsMenuArt::PreviewIconFrame(_sprites, 0, PREVIEW_LINE + 1);
    if (tile->hasIcon)
        _sprites.Icon(8, PREVIEW_LINE + 8, tile->icon, tile->palette, 0, false);
    else
        DsMenuArt::PlainFile(_sprites, 8, PREVIEW_LINE + 8, "");
}

void DsMenuTopScreen::ShowSettingsPreview(const char* title, const char* line1, const char* line2)
{
    DrawPreview(title, 196, line1, line2);
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(_sprites, 0, PREVIEW_LINE + 1, SystemPicture::SettingsIcon);
        return;
    }
    DsMenuArt::PreviewIconFrame(_sprites, 0, PREVIEW_LINE + 1);
    DsMenuArt::Gear(_sprites, 24, PREVIEW_LINE + 24);
}

void DsMenuTopScreen::ShowUsbPreview(const char* title, const char* line1, const char* line2)
{
    DrawPreview(title, 196, line1, line2);
    DsMenuArt::PreviewIconFrame(_sprites, 0, PREVIEW_LINE + 1);
    DsMenuArt::UsbPlug(_sprites, 17, PREVIEW_LINE + 7);
}

/// The wide tile without the icon. It slides in from below when it wasn't there.
void DsMenuTopScreen::DrawPreview(const char* title, int titleWidth, const char* line1, const char* line2)
{
    DsMenuArt::PreviewTile(_sprites, PREVIEW_LINE);
    char text[256];
    StringUtil::Copy(text, title, sizeof(text));
    Canvas::FitText(text, sizeof(text), titleWidth);
    _sprites.Text(52, PREVIEW_LINE + 5, text, DsMenuArt::INK);
    StringUtil::Copy(text, line1, sizeof(text));
    Canvas::FitText(text, sizeof(text), 200);
    _sprites.Text(52, PREVIEW_LINE + 21, text, 0xFFFFFF);
    StringUtil::Copy(text, line2, sizeof(text));
    Canvas::FitText(text, sizeof(text), 200);
    _sprites.Text(52, PREVIEW_LINE + 34, text, 0xFFFFFF);
    _previewShown = true;
    _previewChanged = true;
}

void DsMenuTopScreen::UpdatePreview()
{
    int target = _previewShown ? 0 : PREVIEW_TRAVEL * 256;
    int distance = target - _previewOffset;
    if (distance > -160 && distance < 160)
        _previewOffset = target;
    else
        _previewOffset += distance * 87 / 256;

    if (_statusBarChanged || _previewChanged)
    {
        for (int i = 0; i < 32; i++)
            _sprites.CopyAsTiles(i % 8 * 32, i / 8 * 16, 4, 2, sSpriteTiles + i * SPRITE_SIZE);
        DC_FlushRange(sSpriteTiles, sizeof(sSpriteTiles));
    }

    _oam.Clear();
    gfx_oam_entry_t* oam = _oam.AllocOams(32);
    int previewY = PREVIEW_Y + ((_previewOffset + 128) >> 8);
    for (int i = 0; i < 32; i++)
    {
        int y = i < 8 ? 0 : previewY + (i / 8 - 1) * 16;
        oam[i].attr0 = y >= 192 ? GFX_OAM_ATTR0_HIDDEN :
            GFX_OAM_ATTR0_Y(y) | GFX_OAM_ATTR0_PLTT256 | GFX_OAM_ATTR0_SHAPE_32_16;
        oam[i].attr1 = GFX_OAM_ATTR1_X(i % 8 * 32) | GFX_OAM_ATTR1_SIZE_32_16;
        oam[i].attr2 = i * SPRITE_SIZE / 128;
    }
}

/// As in the console's own menu.
static const char* const sDayNames[(u32)DsLanguage::Count][7] =
{
    { "日", "月", "火", "水", "木", "金", "土" },
    { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" },
    { "Di", "Lu", "Ma", "Me", "Je", "Ve", "Sa" },
    { "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" },
    { "Do", "Lu", "Ma", "Me", "Gi", "Ve", "Sa" },
    { "Do", "Lu", "Ma", "Mi", "Ju", "Vi", "Sa" }
};

void DsMenuTopScreen::SetColors(const DsMenuColors& colors)
{
    _colors = colors;
    _drawn = false;
    // each color brings new shades, and there is only room for those of one
    _sprites.ResetColors();
}

bool DsMenuTopScreen::Update()
{
    // asking the clock takes the ARM7 some time, and half a second is close enough
    bool timeChanged = false, isNewSecond = false;
    if (_framesToClock-- == 0)
    {
        _framesToClock = 29;
        rtc_datetime_t dateTime;
        rtc_readDateTime(&dateTime);
        int second = fromBcd(dateTime.time.second);
        timeChanged = isNewSecond = second != _second;
        _second = second;
        int minute = fromBcd(dateTime.time.minute);
        if (minute != _minute)
            battery_update();
        _minute = minute;
        _hour = fromBcd(dateTime.time.hour) % 24;
        int day = fromBcd(dateTime.date.monthDay);
        int month = fromBcd(dateTime.date.month);
        int year = 2000 + fromBcd(dateTime.date.year);
        // a clock that was never set can hold a month 0
        if (day < 1 || day > 31 || month < 1 || month > 12)
            day = month = 1;
        if (day != _day || month != _month || year != _year)
        {
            _day = day;
            _month = month;
            _year = year;
            _drawn = false;
        }
    }

    if (!_drawn)
    {
        _drawn = true;
        _canvas.ResetColors();
        DrawBackground();
        DrawCalendar();
        DrawSystemMenuNote();
        timeChanged = true;
    }
    if (timeChanged)
    {
        DrawStatusBar();
        DrawClock();
    }
    UpdatePreview();
    return isNewSecond;
}

void DsMenuTopScreen::VBlank()
{
    _canvas.Upload(GFX_BG_SUB, GFX_PLTT_BG_SUB);
    if (_statusBarChanged || _previewChanged)
    {
        dma_ntrCopy32(3, sSpriteTiles, GFX_OBJ_SUB, _previewChanged ? sizeof(sSpriteTiles) : STATUS_BAR_SIZE);
        _statusBarChanged = false;
        _previewChanged = false;
        DC_FlushRange(_sprites.GetPaletteData(), 512);
        dma_ntrCopy32(3, _sprites.GetPaletteData(), GFX_PLTT_OBJ_SUB, 512);
    }
    // the clock and calendar move up while the preview comes in
    int scroll = CLOCK_TRAVEL - (_previewOffset * CLOCK_TRAVEL / PREVIEW_TRAVEL + 128) / 256;
    gfx_setSubBg3Affine(256, 0, 0, 256, 0, scroll * 256);
    _oam.Apply(GFX_OAM_SUB);
}

void DsMenuTopScreen::DrawBackground()
{
    int calendarHeight = (dayOfWeek(_year, _month, 1) + daysInMonth(_year, _month) + 6) / 7 * 16 + 17;
    _canvas.Fill(0, 0, 256, 192, 0xF8F8F8);
    for (int y = 17; y < 192; y += 2)
        _canvas.Fill(0, y, 256, 1, 0xE0E0E0);
    // a soft edge around the clock and the calendar, half of it below the lines
    _canvas.Fill(13, 46, 1, 98, 0xE0E0E0);
    _canvas.Fill(113, 47, 1, 97, 0xE0E0E0);
    _canvas.Fill(CALENDAR_X - 2, 47, 1, calendarHeight, 0xE0E0E0);
    _canvas.Fill(CALENDAR_X + 114, 47, 1, calendarHeight, 0xE0E0E0);
    for (int x = 15; x < 256; x += 16)
        _canvas.Fill(x, 16, 1, 176, 0xC0C0C0);
    for (int y = 31; y < 192; y += 16)
        _canvas.Fill(0, y, 256, 1, 0xC0C0C0);
    _canvas.Box(14, 46, 99, 99, 0xD0D0D0);
    _canvas.Box(CALENDAR_X - 1, CALENDAR_Y - 1, 115, calendarHeight + 2, 0xD0D0D0);
    _canvas.Pixel(112, 46, 0xE0E0E0);
    _canvas.Pixel(15, 145, 0xE0E0E0);
    _canvas.Pixel(CALENDAR_X - 1, 46, 0xE0E0E0);
    _canvas.Pixel(CALENDAR_X, 46, 0xC0C0C0);
    _canvas.Pixel(CALENDAR_X + 113, 46, 0xE0E0E0);
    _canvas.Pixel(CALENDAR_X, 48 + calendarHeight, 0xE0E0E0);
    // the box of the month
    _canvas.Fill(CALENDAR_X + 1, 32, 111, 14, 0xF8F8F8);
    _canvas.Fill(CALENDAR_X + 112, 32, 1, 14, 0xD0D0D0);
}

/// Says why the launcher doesn't look like the console's own menu, below the calendar. The
/// preview of a game covers it.
void DsMenuTopScreen::DrawSystemMenuNote()
{
    SystemGraphics::Status status = SystemGraphics::GetStatus();
    if (!_systemMenuNoteShown || status == SystemGraphics::Status::Loaded)
        return;
    DsText reason = status == SystemGraphics::Status::NoMenu ? DsText::NoSystemMenu :
        status == SystemGraphics::Status::OtherVersion ? DsText::OtherSystemMenu : DsText::SystemMenuFailed;
    char text[128];
    mini_snprintf(text, sizeof(text), GetDsText(reason), SystemGraphics::GetVersion());
    _canvas.Fill(0, 164, 256, 28, 0xF8F8F8);
    _canvas.Fill(0, 164, 256, 1, 0xC0C0C0);
    _canvas.SetSmallText(false);
    _canvas.TextCentered(128, 168, text, 0x303030);
    _canvas.TextCentered(128, 180, GetDsText(DsText::OwnPictures), 0x303030);
    _canvas.SetSmallText(true);
}

void DsMenuTopScreen::DrawStatusBar()
{
    DsMenuArt::StatusBar(_sprites, _colors);
    _sprites.SetSmallText(true);
    _sprites.Text(3, 4, _userName, _colors.text);

    char text[8];
    mini_snprintf(text, sizeof(text), "%02d", _hour);
    _sprites.TextRight(158, 4, text, _colors.text);
    if (!(_second & 1))
        _sprites.Text(158, 4, ":", _colors.text);
    mini_snprintf(text, sizeof(text), "%02d", _minute);
    _sprites.Text(162, 4, text, _colors.text);
    DsLanguage language = GetDsLanguage();
    bool isMonthFirst = language == DsLanguage::Japanese || language == DsLanguage::English;
    mini_snprintf(text, sizeof(text), language == DsLanguage::German ? "%02d.%02d." : "%02d/%02d",
        isMonthFirst ? _month : _day, isMonthFirst ? _day : _month);
    _sprites.TextCentered(191, 4, text, _colors.text);
    _sprites.SetSmallText(false);

    // the screen for GBA games, the start mode and the battery
    DsMenuArt::GbaScreen(_sprites, 210, 2, PersonalData->gbaScreen);
    DsMenuArt::StartMode(_sprites, 226, 2, PersonalData->autoMode);
    DsMenuArt::Battery(_sprites, 242, 4, battery_isLow());
    _statusBarChanged = true;
}

/// The menu draws a hand as a small box of 2x4 dots, stretched and turned by the hardware.
/// This gives the same dots.
/// @param minutes 0 to 59 for one turn.
/// @param length How often the 4 dots fit in it.
void DsMenuTopScreen::DrawHand(int minutes, int length, u32 color)
{
    float angle = ((minutes * (65536 / 60)) >> 4) * (float)M_PI / 2048;
    int sin = (int)(sinf(angle) * 4096), cos = (int)(cosf(angle) * 4096);
    int sinX = sin >> 4, cosX = cos >> 4;
    int sinY = divideDown(-sin, 16 * length), cosY = divideDown(cos, 16 * length);
    int range = length * 4 + 2;
    for (int y = -range; y <= range; y++)
    {
        for (int x = -range; x <= range; x++)
        {
            int boxX = (cosX * x + sinX * y) >> 8, boxY = (sinY * x + cosY * y) >> 8;
            if (boxX >= -1 && boxX <= 0 && boxY >= -4 && boxY <= -1)
                _canvas.Pixel(CLOCK_X + 1 + x, CLOCK_Y + 1 + y, color);
        }
    }
}

void DsMenuTopScreen::DrawClock()
{
    _canvas.Fill(15, 47, 97, 97, 0xF8F8F8);
    for (int y = 49; y < 143; y += 2)
        _canvas.Fill(15, y, 97, 1, 0xF0F0F0);
    for (int i = 31; i < 111; i += 16)
    {
        _canvas.Fill(i, 47, 1, 97, 0xD0D0D0);
        _canvas.Fill(15, i + 32, 97, 1, 0xD0D0D0);
    }
    _canvas.Box(15, 47, 97, 97, 0x000000);

    // where the lines and stripes differ around the numbers and at the right edge
    _canvas.Fill(65, 64, 3, 3, 0xF0F0F0);
    _canvas.Fill(96, 90, 2, 1, 0xF8F0F0);
    _canvas.Fill(96, 98, 2, 1, 0xF8F0F0);
    _canvas.Fill(108, 95, 3, 1, 0xF0F0F0);
    static const u8 paleDots[] = { 53, 69, 117, 133 };
    for (u8 y : paleDots)
        _canvas.Pixel(110, y, 0xF8F8F8);
    _canvas.Pixel(56, 127, 0xE0E0E0);
    _canvas.Fill(62, 127, 10, 1, 0xE0E0E0);
    _canvas.Fill(63, 124, 1, 19, 0xE0E0E0);
    // 12, 3, 9 and 6 in blocks
    static const u8 digits[][4] =
    {
        { 56, 51, 4, 20 },
        { 61, 51, 11, 4 }, { 68, 51, 4, 12 }, { 61, 59, 11, 4 }, { 61, 59, 4, 12 }, { 61, 67, 11, 4 },
        { 96, 86, 12, 4 }, { 96, 94, 12, 4 }, { 96, 102, 12, 4 }, { 104, 86, 4, 20 },
        { 19, 86, 12, 4 }, { 19, 86, 4, 12 }, { 19, 94, 12, 4 }, { 27, 86, 4, 20 }, { 19, 102, 12, 4 },
        { 58, 120, 12, 4 }, { 58, 120, 4, 20 }, { 58, 128, 12, 4 }, { 66, 128, 4, 12 }, { 58, 136, 12, 4 }
    };
    for (const auto& bar : digits)
        _canvas.Fill(bar[0], bar[1], bar[2], bar[3], 0xB0B0B0);
    static const u8 marks[][2] =
        { { 40, 56 }, { 84, 56 }, { 24, 72 }, { 100, 72 }, { 24, 116 }, { 100, 116 }, { 40, 132 }, { 84, 132 } };
    for (const auto& mark : marks)
        _canvas.Fill(mark[0], mark[1], 4, 4, 0x787878);

    // the alarm, the hour, the minute and the second
    DrawHand(PersonalData->alarmHour % 12 * 5 + PersonalData->alarmMinute / 12, 4, 0xF85870);
    DrawHand(_hour % 12 * 5 + _minute / 12, 6, 0x787878);
    DrawHand(_minute, 8, 0x787878);
    DrawHand(_second, 9, _colors.dark);
    _canvas.Fill(CLOCK_X - 2, CLOCK_Y - 2, 5, 5, 0x484848);
}

void DsMenuTopScreen::DrawCalendar()
{
    int firstDay = dayOfWeek(_year, _month, 1);
    int dayCount = daysInMonth(_year, _month);
    int weeks = (firstDay + dayCount + 6) / 7;

    char text[12];
    DsLanguage language = GetDsLanguage();
    if (language == DsLanguage::Japanese)
        mini_snprintf(text, sizeof(text), "%04d/%02d", _year, _month);
    else
        mini_snprintf(text, sizeof(text), language == DsLanguage::German ? "%02d.%04d" : "%02d/%04d", _month, _year);
    DsMenuArt::TallNumbers(_canvas, 156, 35, text, 0x000000);

    for (int i = 0; i < 7; i++)
    {
        int x = CALENDAR_X + i * 16;
        _canvas.Fill(x, CALENDAR_Y, 16, 16, i == 0 ? 0xD00000 : i == 6 ? 0x0040C0 : 0x686868);
        _canvas.TextCentered(x + 9, CALENDAR_Y + 5, sDayNames[(u32)language][i], 0xFFFFFF);
        _canvas.Fill(x, CALENDAR_Y + 16, 16, weeks * 16, i == 0 ? 0xF8A0E8 : i == 6 ? 0x80A8F8 : 0xF8F8F8);
    }
    for (int i = 1; i < 7; i++)
    {
        _canvas.Fill(CALENDAR_X + i * 16, CALENDAR_Y, 1, 16, 0x000000);
        _canvas.Fill(CALENDAR_X + i * 16, CALENDAR_Y + 16, 1, weeks * 16, 0x909090);
    }
    for (int i = 2; i <= weeks; i++)
        _canvas.Fill(CALENDAR_X, CALENDAR_Y + i * 16, 113, 1, 0x909090);
    _canvas.Fill(CALENDAR_X, CALENDAR_Y + 16, 113, 1, 0x000000);
    _canvas.Box(CALENDAR_X, CALENDAR_Y, 113, weeks * 16 + 17, 0x000000);

    for (int day = 1; day <= dayCount; day++)
    {
        int column = (firstDay + day - 1) % 7;
        int x = CALENDAR_X + column * 16;
        int y = CALENDAR_Y + 16 + (firstDay + day - 1) / 7 * 16;
        if (day == _day)
        {
            _canvas.Fill(x + 2, y + 2, 13, 13, _colors.today);
            for (int i = 0; i < 13; i++)
            {
                u32 color = i & 1 ? _colors.todayEdge2 : _colors.todayEdge1;
                _canvas.Pixel(x + 2 + i, y + 2, color);
                _canvas.Pixel(x + 2 + i, y + 14, color);
                _canvas.Pixel(x + 2, y + 2 + i, color);
                _canvas.Pixel(x + 14, y + 2 + i, color);
            }
        }
        mini_snprintf(text, sizeof(text), "%d", day);
        _canvas.TextCentered(x + 9, y + 5, text, column == 0 ? 0x780000 : column == 6 ? 0x000080 : 0x303030);
    }
}
