#include "common.h"
#include <malloc.h>
#include <string.h>
#include <algorithm>
#include <memory>
#include <nds/system.h>
#include <nds/arm9/cache.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include "dsmenu/Canvas.h"
#include "ipcChannels.h"
#include "systemMenuData.h"
#include "SystemGraphics.h"

// The fifth part of the firmware has the graphics. These are for the one with this checksum
// in the header: other versions have things in other places.
#define GRAPHICS_CRC        0x4F5D
#define PACKED_START        0x14F18
#define PACKED_END          0x248CC
#define UNPACKED_SIZE       0x3A7A0

// where things are after unpacking
#define LETTERS_START       0x02C84
#define LETTERS_END         0x06D50
#define LARGE_LETTERS       0x036CC
#define LARGE_CHARACTERS    0x02D44
#define SMALL_LETTERS       0x05B18
#define SMALL_CHARACTERS    0x02F20
#define SOUNDS_START        0x07078
#define SOUNDS_END          0x09A98
#define PICTURES_START      0x17BC0
#define PICTURES_END        0x2F0BC
#define PALETTES            0x17BC0
/// One palette for each of the 16 favorite colors.
#define COLOR_PALETTES      0x17FC0
#define PICTURE_LIST        0x1C778

#define SYMBOL_BITS         9
#define DISTANCE_BITS       11

u8* SystemGraphics::sPictures = nullptr;
u8* SystemGraphics::sLetters = nullptr;
u8* SystemGraphics::sSounds = nullptr;
SystemGraphics::Status SystemGraphics::sStatus = Status::Failed;
u32 SystemGraphics::sVersion = 0;
u8 SystemGraphics::sHeader[FIRMWARE_HEADER_SIZE];
bool SystemGraphics::sHeaderRead = false;

static u8* sBuffer = nullptr;
static system_menu_data_t* sData = nullptr;

void SystemGraphics::StartLoading()
{
    sStatus = Status::Failed;
    u32 size = (sizeof(system_menu_data_t) + 31) & ~31;
    sBuffer = (u8*)memalign(32, size);
    if (!sBuffer)
        return;
    DC_FlushRange(sBuffer, size);
    sData = (system_menu_data_t*)memUncached(sBuffer);
    // the menu of a DSi is another one, so only the header is read there
    sData->readStart = isDSiMode() ? 0 : PACKED_START;
    sData->readEnd = isDSiMode() ? 0x200 : PACKED_END;
    sData->readDone = false;
    sData->shouldStart = false;
    ipc_sendFifoMessage(IPC_CHANNEL_SYSTEM_MENU, (u32)sData >> 5);
}

static u32 read16(const u8* data)
{
    return data[0] | (data[1] << 8);
}

static u32 read32(const u8* data)
{
    return read16(data) | (read16(data + 2) << 16);
}

/// The bits of a stream, the highest one of each byte first.
class BitReader
{
public:
    BitReader(const u8* data, const u8* end)
        : _data(data), _end(end) { }

    u32 Bit()
    {
        if (_mask == 0)
        {
            _byte = _data < _end ? *_data++ : 0;
            _mask = 0x80;
        }
        u32 bit = (_byte & _mask) != 0;
        _mask >>= 1;
        return bit;
    }

private:
    const u8* _data;
    const u8* _end;
    u32 _byte = 0;
    u32 _mask = 0;
};

/// A Huffman code. The tree is at the start of its stream: a 1 for a fork, with its two
/// sides after it, or a 0 and the symbol.
class HuffmanCode
{
public:
    HuffmanCode(const u8* data, const u8* end, int symbolBits)
        : _reader(data, end), _symbolBits(symbolBits), _maxCount(1 << symbolBits)
        , _forks(new u16[_maxCount * 2])
    {
        _root = ReadTree(0);
    }

    bool IsValid() const { return _isValid; }

    u32 Next()
    {
        u32 node = _root;
        while (!(node & LEAF))
            node = _forks[node * 2 + _reader.Bit()];
        return node & ~LEAF;
    }

private:
    static constexpr u32 LEAF = 0x8000;

    BitReader _reader;
    int _symbolBits;
    int _maxCount;
    int _count = 0;
    bool _isValid = true;
    std::unique_ptr<u16[]> _forks;
    u32 _root;

    u32 ReadTree(int depth)
    {
        if (_reader.Bit())
        {
            if (_count == _maxCount || depth == 32)
            {
                _isValid = false;
                return LEAF;
            }
            int fork = _count++;
            _forks[fork * 2] = ReadTree(depth + 1);
            _forks[fork * 2 + 1] = ReadTree(depth + 1);
            return fork;
        }
        u32 symbol = 0;
        for (int i = 0; i < _symbolBits; i++)
            symbol = (symbol << 1) | _reader.Bit();
        return LEAF | symbol;
    }
};

/// LZ77 with two Huffman codes: one for the bytes and lengths, one for the distances.
static bool unpack(const u8* data, const u8* end, u8* out)
{
    u32 size = (data[5] << 16) | (data[6] << 8) | data[7];
    u32 distanceStart = (data[9] << 16) | (data[10] << 8) | data[11];
    if (size != UNPACKED_SIZE || distanceStart >= (u32)(end - data))
        return false;
    HuffmanCode symbols(data + 12, data + distanceStart, SYMBOL_BITS);
    HuffmanCode distances(data + distanceStart, end, DISTANCE_BITS);
    if (!symbols.IsValid() || !distances.IsValid())
        return false;
    for (u32 position = 0; position < size; )
    {
        u32 symbol = symbols.Next();
        if (symbol < 0x100)
        {
            out[position++] = symbol;
            continue;
        }
        u32 length = symbol - 0x100 + 3;
        u32 distance = distances.Next() + 1;
        if (distance > position)
            return false;
        for (; length > 0 && position < size; length--, position++)
            out[position] = out[position - distance];
    }
    return true;
}

void SystemGraphics::FinishLoading()
{
    if (!sBuffer)
        return;
    while (!sData->readDone)
        VBlank::Wait();

    // it wasn't in the cache since the ARM7 wrote it
    const u8* firmware = sBuffer + offsetof(system_menu_data_t, firmware);
    memcpy(sHeader, firmware, sizeof(sHeader));
    sHeaderRead = true;
    sVersion = read16(firmware + 0x26);
    // a DSi or 3DS that runs as a DS has nothing in place of the menu
    if (isDSiMode() || memcmp(firmware + 8, "MAC", 3) != 0)
    {
        sStatus = Status::NoMenu;
    }
    else if (read16(firmware + 0x16) * 8 != PACKED_START || sVersion != GRAPHICS_CRC)
    {
        sStatus = Status::OtherVersion;
    }
    else
    {
        // what stays goes first, to leave the memory in one piece
        u8* pictures = (u8*)malloc(PICTURES_END - PICTURES_START);
        u8* letters = (u8*)malloc(LETTERS_END - LETTERS_START);
        u8* unpacked = (u8*)malloc(UNPACKED_SIZE);
        if (pictures && letters && unpacked && unpack(firmware + PACKED_START, firmware + PACKED_END, unpacked) &&
            memcmp(unpacked + PICTURE_LIST, "JNCD", 4) == 0 && memcmp(unpacked + LARGE_LETTERS, "JNFR", 4) == 0)
        {
            memcpy(pictures, unpacked + PICTURES_START, PICTURES_END - PICTURES_START);
            memcpy(letters, unpacked + LETTERS_START, LETTERS_END - LETTERS_START);
            sPictures = pictures;
            sLetters = letters;
            sStatus = Status::Loaded;
            sSounds = (u8*)malloc(SOUNDS_END - SOUNDS_START);
            if (sSounds)
                memcpy(sSounds, unpacked + SOUNDS_START, SOUNDS_END - SOUNDS_START);
        }
        else
        {
            free(pictures);
            free(letters);
        }
        free(unpacked);
    }
    free(sBuffer);
    sBuffer = nullptr;
}

u8* SystemGraphics::TakeSounds()
{
    u8* sounds = sSounds;
    sSounds = nullptr;
    return sounds;
}

void SystemGraphics::Unload()
{
    free(sPictures);
    free(sLetters);
    sPictures = nullptr;
    sLetters = nullptr;
}

u32 SystemGraphics::GetColor(int shade)
{
    u32 color = read16(sPictures - PICTURES_START + COLOR_PALETTES + (PersonalData->theme & 15) * 32 + shade * 2);
    return ((color & 31) << 19) | ((color & 0x3E0) << 6) | ((color & 0x7C00) >> 7);
}

void SystemGraphics::Draw(Canvas& canvas, int x, int y, SystemPicture picture, int palette, int width)
{
    // each picture is a few sprites, with the first one on top
    static const u8 sizes[3][4][2] =
    {
        { { 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 } },
        { { 16, 8 }, { 32, 8 }, { 32, 16 }, { 64, 32 } },
        { { 8, 16 }, { 8, 32 }, { 16, 32 }, { 32, 64 } }
    };
    const u8* list = sPictures + PICTURE_LIST - PICTURES_START;
    const u8* entry = list + read32(list + 8) + (u32)picture * 6;
    const u8* sprites = list + read32(list + 12) + read16(entry + 2) * 12;
    const u8* tiles = list + read32(list + 16);
    for (int i = read16(entry + 4) - 1; i >= 0; i--)
    {
        const u8* sprite = sprites + i * 12;
        u32 attr0 = read16(sprite), attr1 = read16(sprite + 2), attr2 = read16(sprite + 4);
        int spriteX = attr1 & 0x1FF, spriteY = attr0 & 0xFF;
        const u8* size = sizes[attr0 >> 14][attr1 >> 14];
        u32 row = palette >= 0 ? palette : attr2 >> 12;
        // the last one is the one of the favorite color
        const u8* colors = sPictures - PICTURES_START +
            (row == 15 ? COLOR_PALETTES + (PersonalData->theme & 15) * 32 : PALETTES + row * 32);
        canvas.Tiles(x + spriteX, y + spriteY, size[0], size[1], tiles + ((attr2 & 0x3FF) + read16(sprite + 8)) * 128,
            (const u16*)colors, attr1 & 0x1000, attr1 & 0x2000, x + width);
    }
}

bool SystemGraphics::FindLetter(u32 character, bool isSmall, Letter& letter)
{
    if (!sLetters)
        return false;
    const u8* base = sLetters - LETTERS_START;

    // ranges of characters, then a sorted list of single ones
    const u8* map = base + (isSmall ? SMALL_CHARACTERS : LARGE_CHARACTERS) + 8;
    const u8* ranges = map + read32(map);
    const u8* singles = map + read32(map + 4);
    int index = -1;
    int count = 0;
    for (u32 i = 0; i < read16(ranges) && index < 0; i++)
    {
        u32 first = read16(ranges + 2 + i * 4), last = read16(ranges + 4 + i * 4);
        if (character >= first && character <= last)
            index = count + character - first;
        count += last - first + 1;
    }
    for (u32 i = 0; i < read16(singles) && index < 0; i++)
    {
        if (read16(singles + 4 + i * 2) == character)
            index = read16(singles + 2) + i;
    }
    if (index < 0)
        return false;

    const u8* font = base + (isSmall ? SMALL_LETTERS : LARGE_LETTERS);
    int width = font[8] & 0x1F;
    letter.height = read16(font + 8) >> 5;
    letter.above = isSmall ? 1 : 2;
    const u8* place = font + 10 + index * 2;
    int left = place[0], letterWidth = place[1];
    letter.advance = std::min(letterWidth + 1, width);
    // one bit for each pixel without gaps, and 0 is the color
    const u8* bits = font + 10 + read16(font + 6) * 2 + index * ((width * letter.height + 15) / 16 * 2);
    for (int row = 0; row < letter.height; row++)
    {
        u32 pixels = 0;
        for (int column = left; column < left + letterWidth; column++)
        {
            u32 bit = row * width + column;
            if (!(bits[bit >> 3] & (1 << (bit & 7))))
                pixels |= 0x8000 >> (column - left);
        }
        letter.rows[row] = pixels;
    }
    return true;
}
