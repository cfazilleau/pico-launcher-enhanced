#include "common.h"
#include "DsMenuArt.h"

/// The sixteen colors of the console's settings.
static const u32 sConsoleColors[16] =
{
    0x61829A, 0xBA4900, 0xE00018, 0xF070C8, 0xF08000, 0xC8B400, 0x7CC000, 0x00B400,
    0x00A238, 0x20B070, 0x20A0E0, 0x0A5FD0, 0x000092, 0x8A00D3, 0xC800D8, 0xE80088
};

DsMenuColors DsMenuArt::GetColors(u32 consoleColor, u32 choice)
{
    switch (choice)
    {
        case 1:
            return { 0xC0141C, 0xF2707A };
        case 2:
            return { 0x0A8A3A, 0x5FD07F };
        case 3:
            return { 0xD23C9C, 0xF79AD4 };
        default:
        {
            u32 color = sConsoleColors[consoleColor & 15];
            if (color == 0x0A5FD0)
                return { color, 0x46AEF0 };
            return { color, Canvas::Mix(color, 0xFFFFFF, 45, 100) };
        }
    }
}

void DsMenuArt::Frame(Canvas& canvas, int x, int y, int width, int height, u32 top, u32 bottom)
{
    canvas.Box(x, y, width, height, 0xFFFFFF);
    canvas.Box(x + 1, y + 1, width - 2, height - 2, LINE);
    canvas.Gradient(x + 2, y + 2, width - 4, height - 4, top, bottom);
    canvas.Box(x + 2, y + 2, width - 4, height - 4, 0xFBFCFE);
}

void DsMenuArt::WideTile(Canvas& canvas, int x, int y)
{
    Frame(canvas, x, y, 190, 45, 0xFBFBFD, 0xD3D8E3);
    canvas.Gradient(x + 3, y + 3, 44, 39, 0xE6E9F0, 0xA3ABC0);
    canvas.Fill(x + 47, y + 1, 1, 43, LINE);
}

void DsMenuArt::Brightness(Canvas& canvas, int x, int y, int level)
{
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

void DsMenuArt::Gear(Canvas& canvas, int x, int y)
{
    static const char* const rows[11] =
    {
        "....111....", ".11.111.11.", ".111111111.", "..111.111..", "1111...1111", "111.....111",
        "1111...1111", "..111.111..", ".111111111.", ".11.111.11.", "....111...."
    };
    for (int row = 0; row < 11; row++)
    {
        for (int column = 0; column < 11; column++)
        {
            if (rows[row][column] == '1')
                canvas.Pixel(x - 5 + column, y - 5 + row, 0x3B4254);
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

void DsMenuArt::FolderIcon(Canvas& canvas, int x, int y, bool up)
{
    canvas.Fill(x + 2, y + 5, 12, 4, 0xD99A1C);
    canvas.Fill(x + 2, y + 8, 28, 19, 0xF3C04A);
    canvas.Box(x + 2, y + 8, 28, 19, 0x8A5C08);
    canvas.Fill(x + 4, y + 11, 24, 1, 0xFFE7A8);
    if (up)
    {
        canvas.Fill(x + 14, y + 15, 4, 9, 0x8A5C08);
        canvas.Fill(x + 12, y + 17, 8, 1, 0x8A5C08);
        canvas.Fill(x + 13, y + 16, 6, 1, 0x8A5C08);
    }
}

void DsMenuArt::SmallFolder(Canvas& canvas, int x, int y)
{
    canvas.Fill(x, y, 14, 3, 0xD99A1C);
    canvas.Fill(x, y + 2, 16, 10, 0xF3C04A);
    canvas.Box(x, y + 2, 16, 10, 0x8A5C08);
}

void DsMenuArt::SaveCard(Canvas& canvas, int x, int y, const char* text)
{
    canvas.Fill(x + 3, y + 2, 26, 28, 0x59627A);
    canvas.Fill(x + 5, y + 4, 22, 17, 0xEEF0F5);
    canvas.TextCentered(x + 16, y + 9, text, INK);
    for (int i = 0; i < 5; i++)
        canvas.Fill(x + 6 + i * 4, y + 24, 2, 4, 0xD9B24A);
}

void DsMenuArt::EmptyCard(Canvas& canvas, int x, int y)
{
    canvas.Box(x + 3, y + 2, 26, 28, 0x8D95A8);
    canvas.Box(x + 6, y + 5, 20, 15, 0x8D95A8);
    for (int i = 0; i < 5; i++)
        canvas.Fill(x + 6 + i * 4, y + 24, 2, 4, 0x8D95A8);
}

void DsMenuArt::PlainFile(Canvas& canvas, int x, int y, const char* extension)
{
    canvas.Fill(x + 3, y + 2, 26, 28, 0xFFFFFF);
    canvas.Box(x + 3, y + 2, 26, 28, 0x59627A);
    canvas.Fill(x + 3, y + 10, 26, 12, 0x59627A);
    canvas.TextCentered(x + 16, y + 13, extension, 0xFFFFFF);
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
        canvas.Fill(x + i, y + 3 + i, 1, 2, color);
    for (int i = 0; i < 4; i++)
        canvas.Fill(x + 3 + i, y + 4 - i, 1, 2, color);
}

void DsMenuArt::Arrow(Canvas& canvas, int x, int y, bool right, u32 color)
{
    for (int i = 0; i < 4; i++)
    {
        int height = right ? 7 - 2 * i : 1 + 2 * i;
        canvas.Fill(x + i, y + (7 - height) / 2, 1, height, color);
    }
}

void DsMenuArt::Backspace(Canvas& canvas, int x, int y)
{
    canvas.Fill(x, y + 3, 16, 2, INK);
    canvas.Fill(x + 1, y + 2, 2, 4, INK);
    canvas.Fill(x + 3, y, 2, 8, INK);
}

void DsMenuArt::SelectorCorner(Canvas& canvas, int x, int y, const DsMenuColors& colors)
{
    u32 color = Canvas::Mix(colors.dark, 0x101A50, 35, 100);
    canvas.Fill(x, y, 9, 4, 0xFFFFFF);
    canvas.Fill(x, y, 4, 9, 0xFFFFFF);
    canvas.Fill(x, y, 8, 3, color);
    canvas.Fill(x, y, 3, 8, color);
}

void DsMenuArt::TallNumbers(Canvas& canvas, int x, int y, const char* text, u32 color)
{
    // 0 to 9 and the slash, one byte for each row with the left dot in bit 4
    static const u8 rows[11][9] =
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
        { 0x02, 0x02, 0x02, 0x04, 0x04, 0x04, 0x08, 0x08, 0x08 }
    };
    for (; *text; text++, x += 8)
    {
        const u8* letter = rows[*text == '/' ? 10 : *text - '0'];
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

void DsMenuArt::GbaSlot(Canvas& canvas, int x, int y)
{
    canvas.Fill(x, y, 11, 11, INK);
    canvas.Fill(x + 1, y + 1, 9, 9, 0xDCE0E6);
    canvas.Fill(x + 2, y + 2, 7, 7, INK);
    canvas.Fill(x + 3, y + 3, 5, 2, 0xF0930A);
    canvas.Fill(x + 3, y + 6, 5, 2, 0x9AA3B2);
    canvas.Fill(x, y + 5, 11, 1, INK);
}

void DsMenuArt::StartMode(Canvas& canvas, int x, int y, bool isAuto)
{
    // seven rows of seven dots, the left one in bit 6
    static const u8 letters[2][7] =
    {
        { 0x63, 0x77, 0x7F, 0x6B, 0x63, 0x63, 0x63 },
        { 0x1C, 0x36, 0x63, 0x63, 0x7F, 0x63, 0x63 }
    };
    canvas.Fill(x, y, 11, 11, INK);
    canvas.Fill(x + 1, y + 1, 9, 9, 0x6D7F9A);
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
    // the end on the right is pointed
    canvas.Fill(x, y, 10, 7, INK);
    canvas.Fill(x + 10, y + 1, 1, 5, INK);
    canvas.Fill(x + 11, y + 2, 1, 3, INK);
    canvas.Fill(x + 1, y + 1, 9, 5, isLow ? 0x59627A : 0x2FE04E);
    canvas.Fill(x + 10, y + 2, 1, 3, isLow ? 0x59627A : 0x2FE04E);
    if (isLow)
        canvas.Fill(x + 8, y + 1, 2, 5, 0xE02020);
}
