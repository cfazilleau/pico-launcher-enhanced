#include "common.h"
#include "systemMenu/SystemGraphics.h"
#include "DsMenuArt.h"
#include <algorithm>
#include <string.h>

/// The sixteen colors of the console's settings.
static const u32 sConsoleColors[16] =
{
    0x61829A, 0xBA4900, 0xE00018, 0xF070C8, 0xF08000, 0xC8B400, 0x7CC000, 0x00B400,
    0x00A238, 0x20B070, 0x20A0E0, 0x0A5FD0, 0x000092, 0x8A00D3, 0xC800D8, 0xE80088
};

DsMenuColors DsMenuArt::SetColor(u32 consoleColor)
{
    SystemGraphics::SetColor(consoleColor);
    if (SystemGraphics::IsLoaded())
    {
        return { SystemGraphics::GetColor(8), SystemGraphics::GetColor(6), SystemGraphics::GetColor(1),
            SystemGraphics::GetColor(3), SystemGraphics::GetColor(9), SystemGraphics::GetColor(7) };
    }
    u32 color = sConsoleColors[consoleColor & 15];
    u32 light = color == 0x0A5FD0 ? 0x46AEF0 : Canvas::Mix(color, 0xFFFFFF, 45, 100);
    u32 today = Canvas::Mix(light, 0xFFFFFF, 45, 100);
    return { color, light, 0xFFFFFF, today, color, today };
}

void DsMenuArt::Frame(Canvas& canvas, int x, int y, int width, int height, u32 top, u32 bottom)
{
    canvas.Box(x, y, width, height, 0xFFFFFF);
    canvas.Box(x + 1, y + 1, width - 2, height - 2, LINE);
    canvas.Gradient(x + 2, y + 2, width - 4, height - 4, top, bottom);
    canvas.Box(x + 2, y + 2, width - 4, height - 4, 0xFBFCFE);
}

/// The color of the bars gets lighter in seven steps, with every other pixel of the next
/// one in between. The dark side is next to the black line.
static void drawBar(Canvas& canvas, bool isTop, const DsMenuColors& colors)
{
    // twice the step, odd for half and half
    static const u8 steps[23] = { 0, 0, 0, 2, 2, 2, 4, 4, 5, 5, 6, 6, 7, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11 };
    canvas.Fill(0, isTop ? 23 : 168, 256, 1, 0x101010);
    for (int i = 0; i < 23; i++)
    {
        int y = isTop ? 22 - i : 169 + i;
        canvas.Fill(0, y, 256, 1, Canvas::Mix(colors.dark, 0xFFFFFF, steps[i] / 2 * 11, 100));
        if (steps[i] & 1)
        {
            u32 next = Canvas::Mix(colors.dark, 0xFFFFFF, (steps[i] / 2 + 1) * 11, 100);
            for (int x = y & 1; x < 256; x += 2)
                canvas.Pixel(x, y, next);
        }
    }
}

void DsMenuArt::TopBar(Canvas& canvas, const DsMenuColors& colors)
{
    if (SystemGraphics::IsLoaded())
    {
        // the bar is 32 high and starts above the screen
        SystemGraphics::Draw(canvas, 0, -8, SystemPicture::TopBar);
        return;
    }
    drawBar(canvas, true, colors);
}

/// The button that \p text starts with is a letter in a dark circle, as in "B Back".
static void barButton(Canvas& canvas, int x, const char* text, u32 textColor)
{
    const char* letters = "ABXY";
    const char* letter = text[1] == ' ' ? strchr(letters, text[0]) : nullptr;
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x, 169, SystemPicture::Button);
        // the text on the left button is a bit off its middle
        int middle = x == 31 ? 69 : x + 40;
        if (!letter)
        {
            canvas.TextCentered(middle, 177, text, textColor);
            return;
        }
        // the menu has these among its own characters, U+E000 to U+E003 in UTF-8
        char circled[4] = "\xEE\x80\x80";
        circled[2] += letter - letters;
        text += 2;
        int left = middle - (Canvas::MeasureText(text) + 13) / 2;
        canvas.Text(left, 177, circled, textColor);
        canvas.Text(left + 13, 177, text, textColor);
        return;
    }

    canvas.Fill(x + 1, 172, 78, 18, 0x484848);
    canvas.Fill(x, 173, 80, 16, 0x484848);
    canvas.Fill(x + 1, 173, 78, 16, 0xF8F8F8);
    canvas.Gradient(x + 2, 174, 76, 14, 0xB0B0B0, 0xE0E0E0);
    canvas.Gradient(x + 3, 175, 74, 13, 0xC0C0C0, 0xF8F8F8);
    if (!letter)
    {
        canvas.TextCentered(x + 40, 177, text, textColor);
        return;
    }
    text += 2;
    int left = x + 40 - (Canvas::MeasureText(text) + 12) / 2;
    canvas.Fill(left + 2, 176, 5, 9, textColor);
    canvas.Fill(left + 1, 177, 7, 7, textColor);
    canvas.Fill(left, 178, 9, 5, textColor);
    const char circled[2] = { *letter, 0 };
    canvas.Text(left + 2, 177, circled, 0xE0E0E0);
    canvas.Text(left + 12, 177, text, textColor);
}

void DsMenuArt::BottomBar(Canvas& canvas, const DsMenuColors& colors, const char* text1, const char* text2,
    u32 textColor)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, 0, 168, SystemPicture::BottomBar);
    }
    else
    {
        drawBar(canvas, false, colors);
    }
    barButton(canvas, 31, text1, textColor);
    if (text2[0])
        barButton(canvas, 144, text2, textColor);
}

void DsMenuArt::Panel(Canvas& canvas, int x, int y, int width, int height)
{
    for (int line = 0; line < height; line++)
    {
        // the corners are cut off, those of the edge and of what is in it a bit more
        int row = std::min(line, height - 1 - line);
        int left = std::max(5 - row, 0);
        canvas.Fill(x + left, y + line, width - left * 2, 1, 0x000000);
        if (row < 2)
            continue;
        left = std::max(8 - row, 2);
        canvas.Fill(x + left, y + line, width - left * 2, 1, 0xF86800);
        if (row < 4)
            continue;
        left = std::max(11 - row, 4);
        canvas.Fill(x + left, y + line, width - left * 2, 1, 0x000000);
        if (row & 1)
            canvas.Fill(x + left + 1, y + line, width - left * 2 - 2, 1, 0x484848);
    }
}

void DsMenuArt::StatusBar(Canvas& canvas, const DsMenuColors& colors)
{
    static const u8 dividers[] = { 143, 175, 207, 223, 239 };
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, 0, 0, SystemPicture::StatusBar, 15);
        for (u32 x : dividers)
            SystemGraphics::Draw(canvas, x, -1, SystemPicture::StatusDivider);
        return;
    }
    canvas.Gradient(0, 0, 256, 15, colors.light, colors.dark);
    canvas.Fill(0, 15, 256, 1, LINE);
    u32 dividerColor = Canvas::Mix(colors.dark, 0, 35, 100);
    for (u32 x : dividers)
    {
        for (int y = 0; y < 15; y += 3)
            canvas.Fill(x, y, 1, 2, dividerColor);
    }
}

void DsMenuArt::PreviewTile(Canvas& canvas, int y)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, 0, y, SystemPicture::Preview);
        return;
    }
    canvas.Fill(0, y, 256, 1, 0x000000);
    canvas.Gradient(0, y + 1, 256, 14, 0xF8F8F8, 0xC0C0C0);
    canvas.Fill(0, y + 15, 256, 33, 0xC0C0C0);
    canvas.Box(49, y + 15, 206, 32, 0xF8F8F8);
    canvas.Fill(50, y + 16, 204, 30, 0x282828);
}

void DsMenuArt::PreviewIconFrame(Canvas& canvas, int x, int y)
{
    if (SystemGraphics::IsLoaded())
        SystemGraphics::Draw(canvas, x, y, SystemPicture::WideTile, -1, 45);
    else
        canvas.Gradient(x + 4, y + 2, 41, 43, 0xF8F8F8, 0xC0C0C0);
    canvas.Box(x + 3, y + 2, 43, 43, 0xF8F8F8);
    canvas.Box(x + 2, y + 1, 45, 45, 0x000000);
}

void DsMenuArt::WideTile(Canvas& canvas, int x, int y, bool isDim)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x - 2, y - 1, SystemPicture::WideTile, isDim ? 4 : -1);
        return;
    }
    Frame(canvas, x, y, 190, 45, 0xF8F8F8, 0xE0E0E0);
    canvas.Gradient(x + 3, y + 3, 44, 39, 0xF8F8F8, 0xC0C0C0);
    canvas.Fill(x + 47, y + 1, 1, 43, LINE);
}

void DsMenuArt::PictoChatTile(Canvas& canvas, int x, int y)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x - 2, y - 1, SystemPicture::PictoChat);
        return;
    }
    Frame(canvas, x, y, 94, 45);
    PictoChatLogo(canvas, x + 8, y + 14);
    Wireless(canvas, x + 77, y + 28);
}

void DsMenuArt::DownloadPlayTile(Canvas& canvas, int x, int y, const char* text)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x - 2, y - 1, SystemPicture::DownloadPlay);
        canvas.SetSmallText(true);
        canvas.TextCentered(x + 48, y + 5, text, INK);
        canvas.SetSmallText(false);
        return;
    }
    Frame(canvas, x, y, 94, 45);
    canvas.Fill(x + 2, y + 2, 90, 14, 0xF8F8F8);
    canvas.Box(x + 2, y + 2, 90, 14, LINE);
    // the Japanese name is too wide for this font, and does without its "DS"
    if (Canvas::MeasureText(text) > 91)
        text += 2;
    canvas.TextCentered(x + 47, y + 6, text, INK);
    Console(canvas, x + 17, y + 20, true);
    for (int i = 0; i < 4; i++)
        canvas.Fill(x + 37 + i * 3, y + 28 - i * 2, 1, 1 + i * 4, INK);
    Console(canvas, x + 50, y + 20, false);
    Wireless(canvas, x + 77, y + 28);
}

void DsMenuArt::DsButton(Canvas& canvas, int x, int y)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x, y, SystemPicture::DsButton);
        return;
    }
    canvas.Fill(x + 2, y + 1, 21, 21, 0x505050);
    canvas.Fill(x + 3, y + 2, 19, 19, 0xE0E0E0);
    Console(canvas, x + 4, y + 3, true);
}

void DsMenuArt::Brightness(Canvas& canvas, int x, int y, int level)
{
    if (SystemGraphics::IsLoaded())
    {
        // the menu shows the level only by the light itself
        SystemGraphics::Draw(canvas, x - 8, y - 7, SystemPicture::Brightness, 1);
        return;
    }
    const u32 color = 0xE8960C;
    canvas.Fill(x - 3, y - 2, 6, 5, color);
    canvas.Fill(x - 2, y - 3, 4, 7, color);
    if (level > 0)
    {
        canvas.Fill(x - 1, y - 6, 1, 2, color);
        canvas.Fill(x - 1, y + 5, 1, 2, color);
        canvas.Fill(x - 7, y, 2, 1, color);
        canvas.Fill(x + 5, y, 2, 1, color);
    }
    if (level > 1)
    {
        canvas.Pixel(x - 5, y - 4, color);
        canvas.Pixel(x + 4, y - 4, color);
        canvas.Pixel(x - 5, y + 4, color);
        canvas.Pixel(x + 4, y + 4, color);
    }
    if (level > 2)
    {
        canvas.Pixel(x - 6, y - 5, color);
        canvas.Pixel(x + 5, y - 5, color);
        canvas.Pixel(x - 6, y + 5, color);
        canvas.Pixel(x + 5, y + 5, color);
    }
}

/// In place of the alarm clock of the DS menu, in the same colors.
void DsMenuArt::Gear(Canvas& canvas, int x, int y)
{
    static const char* const rows[13] =
    {
        ".....111.....", ".11.11211.11.", ".12112221121.", "..122222221..", ".11221112211.", "11221...12211",
        "12221...12221", "11221...12211", ".11221112211.", "..122222221..", ".12112221121.", ".11.11211.11.",
        ".....111....."
    };
    for (int row = 0; row < 13; row++)
    {
        for (int column = 0; column < 13; column++)
        {
            char pixel = rows[row][column];
            if (pixel != '.')
                canvas.Pixel(x - 6 + column, y - 6 + row, pixel == '1' ? 0x484848 : 0xC0C0C0);
        }
    }
}

void DsMenuArt::Console(Canvas& canvas, int x, int y, bool filled)
{
    canvas.Fill(x, y, 17, 17, 0xFFFFFF);
    canvas.Box(x, y, 17, 17, INK);
    canvas.Fill(x, y + 8, 17, 1, INK);
    if (filled)
    {
        canvas.Fill(x + 5, y + 2, 7, 5, INK);
        canvas.Fill(x + 5, y + 10, 7, 5, INK);
    }
    else
    {
        canvas.Box(x + 5, y + 2, 7, 5, INK);
        canvas.Box(x + 5, y + 10, 7, 5, INK);
    }
    canvas.Fill(x + 1, y + 12, 3, 1, INK);
    canvas.Fill(x + 2, y + 11, 1, 3, INK);
    canvas.Pixel(x + 13, y + 13, INK);
    canvas.Pixel(x + 14, y + 12, INK);
    canvas.Pixel(x + 13, y + 11, INK);
    canvas.Pixel(x + 15, y + 11, INK);
}

void DsMenuArt::Wireless(Canvas& canvas, int x, int y)
{
    canvas.Fill(x, y, 16, 16, INK);
    canvas.Fill(x + 2, y + 1, 12, 1, 0xFFFFFF);
    canvas.Fill(x + 4, y + 3, 8, 1, 0xFFFFFF);
    canvas.Fill(x + 6, y + 5, 4, 1, 0xFFFFFF);
    canvas.Fill(x + 1, y + 8, 14, 7, 0xFFFFFF);
    canvas.Fill(x + 5, y + 9, 6, 3, INK);
    canvas.Fill(x + 5, y + 13, 6, 2, INK);
}

void DsMenuArt::PictoChatLogo(Canvas& canvas, int x, int y)
{
    static const u8 bars[][4] =
    {
        // P I C T
        { 0, 0, 7, 1 }, { 0, 0, 1, 9 }, { 7, 0, 1, 5 }, { 0, 5, 8, 1 },
        { 10, 0, 1, 9 },
        { 13, 0, 7, 1 }, { 13, 0, 1, 9 }, { 13, 8, 7, 1 },
        { 22, 0, 8, 1 }, { 26, 0, 1, 9 },
        // the face
        { 31, 0, 9, 1 }, { 31, 8, 9, 1 }, { 31, 0, 1, 9 }, { 39, 0, 1, 9 },
        { 34, 2, 1, 2 }, { 37, 2, 1, 2 }, { 33, 5, 1, 1 }, { 38, 5, 1, 1 }, { 34, 6, 4, 1 },
        // C H A T
        { 42, 0, 7, 1 }, { 42, 0, 1, 9 }, { 42, 8, 7, 1 },
        { 51, 0, 1, 9 }, { 58, 0, 1, 9 }, { 51, 4, 8, 1 },
        { 61, 0, 8, 1 }, { 61, 0, 1, 9 }, { 68, 0, 1, 9 }, { 61, 4, 8, 1 },
        { 71, 0, 8, 1 }, { 75, 0, 1, 9 }
    };
    for (const auto& bar : bars)
        canvas.Fill(x + bar[0], y + bar[1], bar[2], bar[3], INK);
}

void DsMenuArt::FolderIcon(Canvas& canvas, int x, int y)
{
    canvas.Fill(x + 2, y + 5, 12, 4, 0xD99A1C);
    canvas.Fill(x + 2, y + 8, 28, 19, 0xF3C04A);
    canvas.Box(x + 2, y + 8, 28, 19, 0x8A5C08);
    canvas.Fill(x + 4, y + 11, 24, 1, 0xFFE7A8);
}

void DsMenuArt::SmallFolder(Canvas& canvas, int x, int y)
{
    canvas.Fill(x, y, 14, 3, 0xD99A1C);
    canvas.Fill(x, y + 2, 16, 10, 0xF3C04A);
    canvas.Box(x, y + 2, 16, 10, 0x8A5C08);
}

void DsMenuArt::SaveCard(Canvas& canvas, int x, int y, const char* text)
{
    canvas.Fill(x + 3, y + 2, 26, 28, 0x606060);
    canvas.Fill(x + 5, y + 4, 22, 17, 0xF0F0F0);
    canvas.TextCentered(x + 16, y + 9, text, INK);
    for (int i = 0; i < 5; i++)
        canvas.Fill(x + 6 + i * 4, y + 24, 2, 4, 0xD9B24A);
}

void DsMenuArt::EmptyCard(Canvas& canvas, int x, int y)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x, y, SystemPicture::DsCard, 4);
        return;
    }
    canvas.Box(x + 3, y + 2, 26, 28, 0x909090);
    canvas.Box(x + 6, y + 5, 20, 15, 0x909090);
    for (int i = 0; i < 5; i++)
        canvas.Fill(x + 6 + i * 4, y + 24, 2, 4, 0x909090);
}

void DsMenuArt::PlainFile(Canvas& canvas, int x, int y, const char* extension)
{
    canvas.Fill(x + 3, y + 2, 26, 28, 0xFFFFFF);
    canvas.Box(x + 3, y + 2, 26, 28, 0x606060);
    canvas.Fill(x + 3, y + 10, 26, 12, 0x606060);
    canvas.TextCentered(x + 16, y + 13, extension, 0xFFFFFF);
}

void DsMenuArt::UsbPlug(Canvas& canvas, int x, int y)
{
    canvas.Fill(x + 3, y, 9, 9, 0x606060);
    canvas.Fill(x + 4, y + 1, 7, 8, 0xE0E0E0);
    canvas.Fill(x + 5, y + 3, 2, 2, 0x606060);
    canvas.Fill(x + 8, y + 3, 2, 2, 0x606060);
    canvas.Fill(x, y + 9, 15, 14, 0x0A5FD0);
    canvas.Fill(x + 1, y + 10, 13, 4, 0x46AEF0);
    canvas.Fill(x + 5, y + 23, 5, 3, 0x0A5FD0);
    canvas.Fill(x + 6, y + 26, 3, 8, 0x606060);
}

void DsMenuArt::MemoryCard(Canvas& canvas, int x, int y, u32 color)
{
    // the cut corner is at the top left
    for (int i = 0; i < 24; i++)
    {
        int cut = std::max(5 - i, 0);
        canvas.Fill(x + cut, y + i, 19 - cut, 1, color);
    }
    for (int i = 0; i < 4; i++)
        canvas.Fill(x + 5 + i * 3, y + 2, 2, 5, 0xF0C848);
    canvas.TextCentered(x + 10, y + 13, "SD", 0xFFFFFF);
}

void DsMenuArt::Computer(Canvas& canvas, int x, int y, bool isOn)
{
    u32 color = isOn ? 0x383838 : 0xA0A0A0;
    canvas.Fill(x, y, 30, 19, color);
    canvas.Fill(x + 2, y + 2, 26, 15, isOn ? 0x46AEF0 : 0xC8C8C8);
    if (isOn)
        canvas.Fill(x + 2, y + 2, 26, 3, 0xA8D8F8);
    canvas.Fill(x + 12, y + 19, 6, 3, color);
    canvas.Fill(x + 7, y + 22, 16, 2, color);
}

void DsMenuArt::Heart(Canvas& canvas, int x, int y)
{
    const u32 color = 0xE0405A;
    canvas.Fill(x + 1, y, 2, 1, color);
    canvas.Fill(x + 4, y, 2, 1, color);
    canvas.Fill(x, y + 1, 7, 2, color);
    canvas.Fill(x + 1, y + 3, 5, 1, color);
    canvas.Fill(x + 2, y + 4, 3, 1, color);
    canvas.Fill(x + 3, y + 5, 1, 1, color);
}

void DsMenuArt::Check(Canvas& canvas, int x, int y, u32 color)
{
    for (int i = 0; i < 3; i++)
        canvas.Fill(x + i, y + 2 + i, 1, 2, color);
    for (int i = 0; i < 4; i++)
        canvas.Fill(x + 3 + i, y + 3 - i, 1, 2, color);
}

void DsMenuArt::Arrow(Canvas& canvas, int x, int y, bool right, u32 color)
{
    for (int i = 0; i < 4; i++)
    {
        int height = right ? 7 - 2 * i : 1 + 2 * i;
        canvas.Fill(x + i, y + (7 - height) / 2, 1, height, color);
    }
}

void DsMenuArt::Backspace(Canvas& canvas, int x, int y, u32 color)
{
    canvas.Fill(x + 1, y + 2, 12, 3, color);
    canvas.Fill(x, y + 3, 1, 1, color);
    canvas.Fill(x + 2, y + 1, 2, 5, color);
    canvas.Fill(x + 3, y, 1, 7, color);
}

void DsMenuArt::KeyboardTab(Canvas& canvas, int x, int y, int tab, bool isSelected, const DsMenuColors& colors)
{
    static const SystemPicture pictures[4] =
        { SystemPicture::LettersTab, SystemPicture::AccentsTab, SystemPicture::KanaTab, SystemPicture::SignsTab };
    static const char* const texts[4] = { "A1", "Ã", "あ", "@" };
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x, y, pictures[tab], isSelected ? 15 : -1);
        return;
    }
    canvas.Box(x, y, 17, 16, isSelected ? colors.dark : 0x484848);
    canvas.Fill(x + 1, y + 1, 15, 14, isSelected ? colors.light : 0xB0B0B0);
    canvas.TextCentered(x + 9, y + 4, texts[tab], INK);
}

void DsMenuArt::SelectorCorner(Canvas& canvas, int x, int y, const DsMenuColors& colors)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x, y, SystemPicture::SelectorCorner);
        return;
    }
    u32 color = Canvas::Mix(colors.dark, 0x101A50, 35, 100);
    canvas.Fill(x, y, 9, 4, 0xFFFFFF);
    canvas.Fill(x, y, 4, 9, 0xFFFFFF);
    canvas.Fill(x, y, 8, 3, color);
    canvas.Fill(x, y, 3, 8, color);
}

void DsMenuArt::TallNumbers(Canvas& canvas, int x, int y, const char* text, u32 color)
{
    if (SystemGraphics::IsLoaded())
    {
        // the large letters, 8 dots apart
        for (; *text; text++, x += 8)
        {
            char letter[2] = { *text, 0 };
            int width = Canvas::MeasureText(letter) - 1;
            canvas.SetSmallText(false);
            canvas.Text(x + 5 - width, y + 1, letter, color);
            canvas.SetSmallText(true);
        }
        return;
    }
    // 0 to 9, the slash and the point, one byte for each row with the left dot in bit 4
    static const u8 rows[12][9] =
    {
        { 0x0E, 0x11, 0x13, 0x13, 0x15, 0x19, 0x19, 0x11, 0x0E },
        { 0x06, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02 },
        { 0x1E, 0x01, 0x01, 0x01, 0x0E, 0x10, 0x10, 0x10, 0x0F },
        { 0x1E, 0x01, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x01, 0x1E },
        { 0x11, 0x11, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x01, 0x01 },
        { 0x0F, 0x10, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x01, 0x1E },
        { 0x0E, 0x10, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x0E },
        { 0x1E, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01 },
        { 0x0E, 0x11, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x11, 0x0E },
        { 0x0E, 0x11, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x01, 0x0E },
        { 0x02, 0x02, 0x02, 0x04, 0x04, 0x04, 0x08, 0x08, 0x08 },
        { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04 }
    };
    for (; *text; text++, x += 8)
    {
        const u8* letter = rows[*text == '/' ? 10 : *text == '.' ? 11 : *text - '0'];
        for (int row = 0; row < 9; row++)
        {
            for (int column = 0; column < 5; column++)
            {
                if (letter[row] & (0x10 >> column))
                    canvas.Pixel(x + column, y + row, color);
            }
        }
    }
}

void DsMenuArt::GbaScreen(Canvas& canvas, int x, int y, bool isLower)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x - 2, y - 3, isLower ? SystemPicture::GbaLowerScreen : SystemPicture::GbaUpperScreen);
        return;
    }
    canvas.Fill(x, y, 11, 11, INK);
    canvas.Fill(x + 1, y + 1, 9, 9, 0xE0E0E0);
    canvas.Fill(x + 2, y + 2, 7, 7, INK);
    canvas.Fill(x + 3, y + 3, 5, 2, isLower ? 0x787878 : 0xF86800);
    canvas.Fill(x + 3, y + 6, 5, 2, isLower ? 0xF86800 : 0x787878);
}

void DsMenuArt::StartMode(Canvas& canvas, int x, int y, bool isAuto)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x - 2, y - 2, isAuto ? SystemPicture::AutoStart : SystemPicture::ManualStart);
        return;
    }
    // seven rows of seven dots, the left one in bit 6
    static const u8 letters[2][7] =
    {
        { 0x63, 0x77, 0x7F, 0x6B, 0x63, 0x63, 0x63 },
        { 0x1C, 0x36, 0x63, 0x63, 0x7F, 0x63, 0x63 }
    };
    canvas.Fill(x, y, 11, 11, INK);
    canvas.Fill(x + 1, y + 1, 9, 9, 0x808080);
    for (int row = 0; row < 7; row++)
    {
        for (int column = 0; column < 7; column++)
        {
            if (letters[isAuto][row] & (0x40 >> column))
                canvas.Pixel(x + 2 + column, y + 2 + row, 0xFBFBF4);
        }
    }
}

void DsMenuArt::Battery(Canvas& canvas, int x, int y, bool isLow)
{
    if (SystemGraphics::IsLoaded())
    {
        SystemGraphics::Draw(canvas, x - 2, y - 4, isLow ? SystemPicture::BatteryLow : SystemPicture::Battery);
        return;
    }
    // the end on the right is pointed
    canvas.Fill(x, y, 10, 7, INK);
    canvas.Fill(x + 10, y + 1, 1, 5, INK);
    canvas.Fill(x + 11, y + 2, 1, 3, INK);
    canvas.Fill(x + 1, y + 1, 9, 5, isLow ? 0x606060 : 0x2FE04E);
    canvas.Fill(x + 10, y + 2, 1, 3, isLow ? 0x606060 : 0x2FE04E);
    if (isLow)
        canvas.Fill(x + 8, y + 1, 2, 5, 0xE02020);
}
