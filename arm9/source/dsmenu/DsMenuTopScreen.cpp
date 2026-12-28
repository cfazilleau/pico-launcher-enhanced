#include "common.h"
#include <stdlib.h>
#include <malloc.h>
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
#include "rtcIpc.h"
#include "backlightIpc.h"
#include "DsMenuText.h"
#include "DsMenuTopScreen.h"

/// 128x128 in direct color, after the 256x192 of the drawing.
#define COVER_VRAM_OFFSET   0x10000
#define COVER_WIDTH         106
#define COVER_HEIGHT        96

/// Below the clock. It has as many dots to go as it takes to be off the screen.
#define PREVIEW_Y           146
#define PREVIEW_HEIGHT      44
#define PREVIEW_TRAVEL      48

#define CLOCK_X             63
#define CLOCK_Y             95
#define CALENDAR_X          127
#define CALENDAR_Y          47

static u8 sPreviewTiles[256 * 64] alignas(32);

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

/// The sine of a clock angle, 0 to 719 for one turn, as 1.12 fixed point.
static int sine(int angle)
{
    static const s16 quarter[16] =
        { 0, 428, 852, 1266, 1666, 2048, 2408, 2741, 3044, 3314, 3547, 3742, 3896, 4006, 4074, 4096 };
    angle %= 720;
    int sign = 1;
    if (angle >= 360)
    {
        angle -= 360;
        sign = -1;
    }
    if (angle > 180)
        angle = 360 - angle;
    int step = angle / 12;
    if (step == 15)
        return sign * 4096;
    return sign * (quarter[step] + (quarter[step + 1] - quarter[step]) * (angle % 12) / 12);
}

DsMenuTopScreen::DsMenuTopScreen()
    : _canvas(256, 192), _preview(256, 64)
{
    // PersonalData is packed, so the letters are read one by one
    u32 length = PersonalData->nameLen > 10 ? 10 : PersonalData->nameLen;
    u32 position = 0;
    for (u32 i = 0; i < length; i++)
    {
        u32 letter = PersonalData->name[i];
        if (letter < 0x80)
        {
            _userName[position++] = letter;
        }
        else if (letter < 0x800)
        {
            _userName[position++] = 0xC0 | (letter >> 6);
            _userName[position++] = 0x80 | (letter & 0x3F);
        }
        else
        {
            _userName[position++] = 0xE0 | (letter >> 12);
            _userName[position++] = 0x80 | ((letter >> 6) & 0x3F);
            _userName[position++] = 0x80 | (letter & 0x3F);
        }
    }
    _userName[position] = 0;
    _coverTitle[0] = 0;
}

void DsMenuTopScreen::InitVram()
{
    REG_BG3CNT_SUB = (1 << 14) | (1 << 7) | 1;
    gfx_setSubBg3Affine(256, 0, 0, 256, 0, 0);
    // the cover, scaled down to the 95 pixels inside the clock's frame
    REG_BG2CNT_SUB = (0 << 14) | (COVER_VRAM_OFFSET / 0x4000 << 8) | (1 << 7) | (1 << 2);
    int scale = COVER_WIDTH * 256 / 95;
    gfx_setSubBg2Affine(scale, 0, 0, scale, -(CLOCK_X - 47) * scale, -(CLOCK_Y - 47) * scale);
    REG_BLDCNT_SUB = 0;
    // extended bitmap backgrounds, the drawing only at first
    REG_DISPCNT_SUB = 0x10005 | (1 << 11) | (1 << 4) | (2 << 20) | (1 << 12);
    _oam.Clear();
    _oam.Apply(GFX_OAM_SUB);
}

/// Slides the wide tile of a game in from below. With nullptr it slides out.
void DsMenuTopScreen::ShowPreview(const GameTile* tile, const char* fileName, bool isFavorite, bool isCompleted)
{
    _previewShown = tile != nullptr;
    if (!tile)
        return;
    _preview.ResetColors();
    _preview.SetOrigin(0, 0);
    _preview.Clear(0, 0, 256, 64);
    DsMenuArt::Frame(_preview, 8, 0, 240, PREVIEW_HEIGHT, 0xFBFBFD, 0xD3D8E3);
    _preview.Gradient(11, 3, 44, PREVIEW_HEIGHT - 6, 0xE6E9F0, 0xA3ABC0);
    _preview.Fill(55, 1, 1, PREVIEW_HEIGHT - 2, DsMenuArt::LINE);
    if (tile->hasIcon)
        _preview.Icon(17, (PREVIEW_HEIGHT - 32) / 2, tile->icon, tile->palette, 0, false);
    else
        DsMenuArt::PlainFile(_preview, 17, (PREVIEW_HEIGHT - 32) / 2, "");

    // the title on one line, the maker, and the file
    char text[GameTile::LINE_LENGTH * 2 + 1];
    strcpy(text, tile->lines[0]);
    const char* maker = tile->lines[1];
    if (tile->lines[2][0])
    {
        strcat(text, " ");
        strcat(text, tile->lines[1]);
        maker = tile->lines[2];
    }
    // the same marks as on the game's tile, right of the title
    int marksX = 243;
    if (isFavorite)
    {
        marksX -= 11;
        DsMenuArt::Heart(_preview, marksX, 6);
    }
    if (isCompleted)
    {
        marksX -= 11;
        DsMenuArt::Check(_preview, marksX, 6, 0x0A8A3A);
    }
    Canvas::FitText(text, sizeof(text), marksX - 61);
    _preview.Text(61, 7, text, DsMenuArt::INK);
    StringUtil::Copy(text, maker, sizeof(text));
    Canvas::FitText(text, sizeof(text), 182);
    _preview.Text(61, 19, text, DsMenuArt::INK_DIM);
    StringUtil::Copy(text, fileName, sizeof(text));
    Canvas::FitText(text, sizeof(text), 182);
    _preview.Text(61, 31, text, DsMenuArt::INK_FAINT);
    for (int i = 0; i < 8; i++)
        _preview.CopyAsTiles(i % 4 * 64, i / 4 * 32, 8, 4, sPreviewTiles + i * 64 * 32);
    DC_FlushRange(sPreviewTiles, sizeof(sPreviewTiles));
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

    _oam.Clear();
    if (_previewOffset == PREVIEW_TRAVEL * 256)
        return;
    int y = PREVIEW_Y + ((_previewOffset + 128) >> 8);
    gfx_oam_entry_t* oam = _oam.AllocOams(8);
    for (int i = 0; i < 8; i++)
    {
        int partY = y + i / 4 * 32;
        oam[i].attr0 = partY >= 192 ? GFX_OAM_ATTR0_HIDDEN :
            GFX_OAM_ATTR0_Y(partY) | GFX_OAM_ATTR0_PLTT256 | GFX_OAM_ATTR0_SHAPE_64_32;
        oam[i].attr1 = GFX_OAM_ATTR1_X(i % 4 * 64) | GFX_OAM_ATTR1_SIZE_64_32;
        oam[i].attr2 = i * 64 * 32 / 128;
    }
}

static const char* const sDayNames[7] = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" };

void DsMenuTopScreen::SetColors(const DsMenuColors& colors)
{
    _colors = colors;
    _drawn = false;
}

void DsMenuTopScreen::ShowCover(const u8* cover, const u16* palette, const char* title)
{
    _coverToUpload = cover;
    _coverPaletteToUpload = palette;
    _coverShown = true;
    StringUtil::Copy(_coverTitle, title, sizeof(_coverTitle));
    DrawClock();
}

void DsMenuTopScreen::HideCover()
{
    if (!_coverShown)
        return;
    _coverShown = false;
    _coverToUpload = nullptr;
    DrawClock();
}

void DsMenuTopScreen::Update()
{
    // asking the clock takes the ARM7 some time, and half a second is close enough
    bool timeChanged = false;
    if (_framesToClock-- == 0)
    {
        _framesToClock = 29;
        rtc_datetime_t dateTime;
        rtc_readDateTime(&dateTime);
        int second = fromBcd(dateTime.time.second);
        timeChanged = second != _second;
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

    UpdatePreview();

    if (!_drawn)
    {
        _drawn = true;
        _canvas.ResetColors();
        DrawFrame();
        DrawDate();
        DrawCalendar();
        timeChanged = true;
    }
    if (timeChanged)
    {
        DrawTime();
        DrawClock();
    }
}

void DsMenuTopScreen::VBlank()
{
    if (_coverToUpload)
    {
        // two dots high and wide free on the right and below, which stay see-through
        vu16* target = (vu16*)((vu8*)GFX_BG_SUB + COVER_VRAM_OFFSET);
        for (int y = 0; y < COVER_HEIGHT; y++)
        {
            const u8* row = &_coverToUpload[(COVER_HEIGHT - 1 - y) * 128];
            for (int x = 0; x < COVER_WIDTH; x++)
                target[y * 128 + x] = _coverPaletteToUpload[row[x]] | 0x8000;
        }
        _coverToUpload = nullptr;
    }
    _canvas.Upload(GFX_BG_SUB, GFX_PLTT_BG_SUB);
    if (_previewChanged)
    {
        _previewChanged = false;
        dma_ntrCopy32(3, sPreviewTiles, GFX_OBJ_SUB, sizeof(sPreviewTiles));
        // dma can't read the stack
        static u16 sPalette[256] alignas(32);
        memcpy(sPalette, _preview.GetPaletteData(), sizeof(sPalette));
        DC_FlushRange(sPalette, sizeof(sPalette));
        dma_ntrCopy32(3, sPalette, GFX_PLTT_OBJ_SUB, sizeof(sPalette));
    }
    _oam.Apply(GFX_OAM_SUB);
    if (_coverShown)
        REG_DISPCNT_SUB |= 1 << 10;
    else
        REG_DISPCNT_SUB &= ~(1 << 10);
}

void DsMenuTopScreen::DrawFrame()
{
    _canvas.Fill(0, 0, 256, 192, 0xF7F8FA);
    for (int y = 17; y < 192; y += 2)
        _canvas.Fill(0, y, 256, 1, 0xECEEF2);
    for (int x = 15; x < 256; x += 16)
        _canvas.Fill(x, 16, 1, 176, 0xCED3DC);
    for (int y = 31; y < 192; y += 16)
        _canvas.Fill(0, y, 256, 1, 0xCED3DC);

    _canvas.Gradient(0, 0, 256, 15, _colors.light, _colors.dark);
    _canvas.Fill(0, 15, 256, 1, DsMenuArt::INK);
    static const u8 dividers[] = { 143, 175, 207, 223, 239 };
    u32 dividerColor = Canvas::Mix(_colors.dark, 0, 35, 100);
    for (u32 x : dividers)
    {
        for (int y = 0; y < 15; y += 3)
            _canvas.Fill(x, y, 1, y + 2 <= 15 ? 2 : 1, dividerColor);
    }
    _canvas.Text(3, 4, _userName, 0xFFFFFF);

    // the GBA slot, the start mode and the battery
    DsMenuArt::GbaSlot(_canvas, 210, 2);
    DsMenuArt::StartMode(_canvas, 226, 2, PersonalData->autoMode);
}

void DsMenuTopScreen::DrawDate()
{
    char text[8];
    mini_snprintf(text, sizeof(text), "%02d/%02d", _day, _month);
    _canvas.TextCentered(191, 4, text, 0xFFFFFF);
}

void DsMenuTopScreen::DrawTime()
{
    _canvas.Gradient(144, 0, 31, 15, _colors.light, _colors.dark);
    char text[4];
    mini_snprintf(text, sizeof(text), "%02d", _hour);
    _canvas.TextRight(158, 4, text, 0xFFFFFF);
    if (!(_second & 1))
        _canvas.Text(159, 4, ":", 0xFFFFFF);
    mini_snprintf(text, sizeof(text), "%02d", _minute);
    _canvas.Text(162, 4, text, 0xFFFFFF);

    DsMenuArt::Battery(_canvas, 242, 4, battery_isLow());
}

void DsMenuTopScreen::DrawHand(int angle, int length, int thickness, u32 color)
{
    int offset = thickness > 1 ? 1 : 0;
    int sin = sine(angle), cos = sine(angle + 180);
    for (int i = 0; i <= length; i++)
    {
        _canvas.Fill(CLOCK_X + ((sin * i + 2048) >> 12) - offset, CLOCK_Y - ((cos * i + 2048) >> 12) - offset,
            thickness, thickness, color);
    }
}

void DsMenuTopScreen::DrawClock()
{
    _canvas.Fill(15, 47, 97, 97, 0xFFFFFF);
    if (_coverShown)
    {
        _canvas.Box(15, 47, 97, 97, DsMenuArt::INK);
        char title[sizeof(_coverTitle)];
        strcpy(title, _coverTitle);
        Canvas::FitText(title, sizeof(title), 90);
        _canvas.TextCentered(CLOCK_X, 135, title, DsMenuArt::INK);
        return;
    }

    for (int i = 31; i < 112; i += 16)
    {
        _canvas.Fill(i, 47, 1, 97, 0xECEEF2);
        _canvas.Fill(15, i + 32, 97, 1, 0xECEEF2);
    }
    _canvas.Box(15, 47, 97, 97, DsMenuArt::INK);

    // 12, 3, 9 and 6 in blocks
    static const u8 digits[][4] =
    {
        { 56, 51, 4, 20 }, { 53, 51, 3, 4 },
        { 62, 51, 10, 4 }, { 68, 51, 4, 12 }, { 62, 59, 10, 4 }, { 62, 59, 4, 12 }, { 62, 67, 10, 4 },
        { 96, 86, 11, 4 }, { 97, 94, 10, 4 }, { 96, 102, 11, 4 }, { 103, 86, 4, 20 },
        { 20, 86, 11, 4 }, { 20, 86, 4, 12 }, { 20, 94, 11, 4 }, { 27, 86, 4, 20 }, { 20, 102, 11, 4 },
        { 58, 120, 11, 4 }, { 58, 120, 4, 20 }, { 58, 128, 11, 4 }, { 65, 128, 4, 12 }, { 58, 136, 11, 4 }
    };
    for (const auto& bar : digits)
        _canvas.Fill(bar[0], bar[1], bar[2], bar[3], 0xC6CBD4);
    static const u8 marks[][2] =
        { { 40, 56 }, { 84, 56 }, { 24, 72 }, { 100, 72 }, { 24, 116 }, { 100, 116 }, { 40, 132 }, { 84, 132 } };
    for (const auto& mark : marks)
        _canvas.Fill(mark[0], mark[1], 4, 4, 0x59627A);

    DrawHand((_hour % 12) * 60 + _minute, 24, 2, 0x6B7280);
    DrawHand(_minute * 12, 32, 2, 0x6B7280);
    DrawHand(_second * 12, 34, 2, _colors.dark);
    _canvas.Fill(CLOCK_X - 2, CLOCK_Y - 2, 5, 5, DsMenuArt::INK);
}

void DsMenuTopScreen::DrawCalendar()
{
    int firstDay = dayOfWeek(_year, _month, 1);
    int dayCount = daysInMonth(_year, _month);
    int weeks = (firstDay + dayCount + 6) / 7;

    char text[12];
    mini_snprintf(text, sizeof(text), "%02d/%04d", _month, _year);
    DsMenuArt::TallNumbers(_canvas, 156, 35, text, DsMenuArt::INK);

    for (int i = 0; i < 7; i++)
    {
        int x = CALENDAR_X + i * 16;
        _canvas.Fill(x, CALENDAR_Y, 16, 16, i == 0 ? 0xD30A0A : i == 6 ? 0x0A41C3 : 0x59616E);
        _canvas.TextCentered(x + 9, CALENDAR_Y + 5, sDayNames[i], 0xFFFFFF);
        _canvas.Fill(x, CALENDAR_Y + 16, 16, weeks * 16, i == 0 ? 0xFBD0EE : i == 6 ? 0xA9C6FB : 0xFFFFFF);
    }
    for (int i = 0; i <= 7; i++)
    {
        _canvas.Fill(CALENDAR_X + i * 16, CALENDAR_Y, 1, 16, DsMenuArt::INK);
        _canvas.Fill(CALENDAR_X + i * 16, CALENDAR_Y + 16, 1, weeks * 16, i % 7 ? 0x9AA1AE : DsMenuArt::INK);
    }
    for (int i = 0; i <= weeks + 1; i++)
    {
        // a sixth week reaches the last line of the screen
        _canvas.Fill(CALENDAR_X, CALENDAR_Y + i * 16, 113, 1,
            i <= 1 || i > weeks ? DsMenuArt::INK : 0x9AA1AE);
    }

    for (int day = 1; day <= dayCount; day++)
    {
        int column = (firstDay + day - 1) % 7;
        int x = CALENDAR_X + column * 16;
        int y = CALENDAR_Y + 16 + (firstDay + day - 1) / 7 * 16;
        if (day == _day)
        {
            _canvas.Fill(x + 2, y + 2, 13, 13, Canvas::Mix(_colors.light, 0xFFFFFF, 45, 100));
            for (int i = 0; i < 13; i += 2)
            {
                _canvas.Pixel(x + 2 + i, y + 2, _colors.dark);
                _canvas.Pixel(x + 2 + i, y + 14, _colors.dark);
                _canvas.Pixel(x + 2, y + 2 + i, _colors.dark);
                _canvas.Pixel(x + 14, y + 2 + i, _colors.dark);
            }
        }
        mini_snprintf(text, sizeof(text), "%d", day);
        _canvas.TextCentered(x + 9, y + 5, text, column == 0 ? 0x790028 : column == 6 ? 0x00107A : DsMenuArt::INK);
    }
}
