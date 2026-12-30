#include "common.h"
#include <malloc.h>
#include <new>
#include <string.h>
#include <nds/interrupts.h>
#include <nds/arm9/cache.h>
#include <nds/arm9/video.h>
#include <libtwl/dma/dmaNitro.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include <libtwl/ipc/ipcSync.h>
#include <libtwl/mem/memVram.h>
#include "ipcChannels.h"
#include "SystemMenu.h"

#define ARM9_MAX_SIZE   0x20000
#define ARM7_MAX_SIZE   0x18000

extern "C" void StartSystemMenu9(u32 address, u32 size);

bool SystemMenu::StartReading()
{
    // the menu of a DSi is another one
    if (isDSiMode())
        return false;
    // new stops the launcher when memory runs out, so see first if there is enough
    void* test = malloc(sizeof(system_menu_data_t) + SYSTEM_MENU_KEY_SIZE + ARM9_MAX_SIZE + ARM7_MAX_SIZE + 1024);
    if (!test)
        return false;
    free(test);
    _dataBuffer.reset(new(cache_align) u8[(sizeof(system_menu_data_t) + 31) & ~31]);
    _key = std::make_unique_for_overwrite<u32[]>(SYSTEM_MENU_KEY_SIZE / 4);
    _arm9Code.reset(new(cache_align) u8[ARM9_MAX_SIZE]);
    _arm7Code.reset(new(cache_align) u8[ARM7_MAX_SIZE]);

    DC_FlushRange(_dataBuffer.get(), (sizeof(system_menu_data_t) + 31) & ~31);
    _data = (system_menu_data_t*)memUncached(_dataBuffer.get());
    _data->readStart = 0;
    _data->readEnd = 0;
    _data->readDone = false;
    _data->shouldStart = false;
    ipc_sendFifoMessage(IPC_CHANNEL_SYSTEM_MENU, (u32)_data >> 5);
    return true;
}

u32 SystemMenu::ReadHeader(u32 offset) const
{
    return _data->firmware[offset] | (_data->firmware[offset + 1] << 8);
}

/// Blowfish, with the halves the way the DS has them.
void SystemMenu::Crypt(u32* block, bool encrypt) const
{
    const u32* key = _key.get();
    u32 y = block[0];
    u32 x = block[1];
    for (int i = 0; i < 16; i++)
    {
        u32 z = key[encrypt ? i : 17 - i] ^ x;
        x = key[0x12 + (z >> 24)];
        x += key[0x112 + ((z >> 16) & 0xFF)];
        x ^= key[0x212 + ((z >> 8) & 0xFF)];
        x += key[0x312 + (z & 0xFF)];
        x ^= y;
        y = z;
    }
    block[0] = x ^ key[encrypt ? 16 : 1];
    block[1] = y ^ key[encrypt ? 17 : 0];
}

void SystemMenu::ApplyKeycode(u32* keycode)
{
    Crypt(keycode + 1, true);
    Crypt(keycode, true);
    for (int i = 0; i < 0x12; i++)
        _key[i] ^= __builtin_bswap32(keycode[i % 3]);
    u32 scratch[2] = { 0, 0 };
    for (int i = 0; i < SYSTEM_MENU_KEY_SIZE / 4; i += 2)
    {
        Crypt(scratch, true);
        _key[i] = scratch[1];
        _key[i + 1] = scratch[0];
    }
}

int SystemMenu::NextByte()
{
    if (_blockPosition == 8)
    {
        if (_inLeft < 8)
            return -1;
        memcpy(_block, _in, 8);
        Crypt(_block, false);
        _in += 8;
        _inLeft -= 8;
        _blockPosition = 0;
    }
    return ((const u8*)_block)[_blockPosition++];
}

/// Decrypts and unpacks one part, in the LZ77 format of the BIOS. Returns its size, or 0
/// when it isn't one.
u32 SystemMenu::UnpackPart(u32 offset, u8* out, u32 outSize)
{
    if (offset < 0x200 || offset >= SYSTEM_MENU_FIRMWARE_SIZE)
        return 0;
    _in = _data->firmware + offset;
    _inLeft = SYSTEM_MENU_FIRMWARE_SIZE - offset;
    _blockPosition = 8;

    int type = NextByte();
    u32 size = NextByte();
    size |= NextByte() << 8;
    size |= NextByte() << 16;
    if ((type & 0xF0) != 0x10 || size > outSize)
        return 0;

    u32 position = 0;
    while (position < size)
    {
        int flags = NextByte();
        if (flags < 0)
            return 0;
        for (int i = 0; i < 8 && position < size; i++, flags <<= 1)
        {
            int value = NextByte();
            if (value < 0)
                return 0;
            if (!(flags & 0x80))
            {
                out[position++] = value;
                continue;
            }
            int low = NextByte();
            u32 distance = (((value & 0xF) << 8) | low) + 1;
            u32 length = (value >> 4) + 3;
            if (low < 0 || distance > position)
                return 0;
            for (; length > 0 && position < size; length--, position++)
                out[position] = out[position - distance];
        }
    }
    return size;
}

static u32 addToCrc16(u32 crc, const u8* data, u32 size)
{
    for (u32 i = 0; i < size; i++)
    {
        crc ^= data[i];
        for (int j = 0; j < 8; j++)
            crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
    }
    return crc;
}

/// PictoChat and Download Play are part of the menu. Its main function shows the menu
/// until something is picked:
///
///     bl OpenMenu
///     movs r5, #1
///     ...
///         if (r5) picked = UpdateMenu();
///
/// With the number of the app in place of the second call, the app starts the way the menu
/// starts it, before the menu and the health warning are shown. OpenMenu has to stay, since
/// it turns on the display that the apps draw on.
void SystemMenu::OpenAppDirectly(App app)
{
    // from after the call to OpenMenu to the first test of what was picked, with 0 for the
    // halves of the calls, which differ between versions
    static const u16 sMainLoop[] =
    {
        0x2501,         // movs r5, #1
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0x2800, 0,      // cmp r0, #0; bne to the end
        0x2D00, 0,      // cmp r5, #0; beq to what was picked
        0, 0,           // bl UpdateMenu
        0x1C04, 0x2C00, // adds r4, r0, #0; cmp r4, #0
        0, 0x2C01,      // cmp r4, #1
        0, 0x2C02,      // cmp r4, #2
        0, 0x2C03       // cmp r4, #3
    };
    constexpr u32 LENGTH = sizeof(sMainLoop) / 2;
    constexpr u32 UPDATE_MENU = 19;

    u16* code = (u16*)_arm9Code.get();
    for (u32 i = 0; i + LENGTH <= _arm9Size / 2; i++)
    {
        u32 matching = 0;
        while (matching < LENGTH && (sMainLoop[matching] == 0 || sMainLoop[matching] == code[i + matching]))
            matching++;
        // it has to be a call
        if (matching < LENGTH ||
            (code[i + UPDATE_MENU] & 0xF800) != 0xF000 || (code[i + UPDATE_MENU + 1] & 0xF800) != 0xF800)
            continue;
        code[i + UPDATE_MENU] = 0x2000 | (u32)app; // movs r0, #app
        code[i + UPDATE_MENU + 1] = 0x46C0;   // nop
        return;
    }
}

bool SystemMenu::Unpack(App app)
{
    if (memcmp(_data->firmware + 8, "MAC", 3) != 0)
        return false;

    memcpy(_key.get(), _data->key, SYSTEM_MENU_KEY_SIZE);
    u32 id;
    memcpy(&id, _data->firmware + 8, 4);
    u32 keycode[3] = { id, id >> 1, id << 1 };
    ApplyKeycode(keycode);
    ApplyKeycode(keycode);

    u32 shifts = ReadHeader(0x14);
    _arm9Address = 0x02800000 - (ReadHeader(0x0E) << (2 + ((shifts >> 3) & 7)));
    _arm7Address = 0x03810000 - (ReadHeader(0x12) << (2 + ((shifts >> 9) & 7)));
    _arm9Size = UnpackPart(ReadHeader(0x0C) << (2 + (shifts & 7)), _arm9Code.get(), ARM9_MAX_SIZE);
    _arm7Size = UnpackPart(ReadHeader(0x10) << (2 + ((shifts >> 6) & 7)), _arm7Code.get(), ARM7_MAX_SIZE);
    if (_arm9Size == 0 || _arm7Size == 0)
        return false;
    u32 crc = addToCrc16(0xFFFF, _arm9Code.get(), _arm9Size);
    if (addToCrc16(crc, _arm7Code.get(), _arm7Size) != ReadHeader(6))
        return false;
    if (app != App::Menu)
        OpenAppDirectly(app);
    // what the two processors still need must stay whole while the code is copied
    return _arm9Address >= 0x02000000 && (_arm9Address & 0x3FFFFF) + _arm9Size <= 0x3FF800 &&
        _arm7Address >= 0x037F8000 && _arm7Address + _arm7Size <= 0x0380FE00;
}

static void copyToVram(u32 address, const u8* data, u32 size)
{
    // vram ignores writes of single bytes
    for (u32 i = 0; i < (size + 3) / 4; i++)
        ((vu32*)address)[i] = ((const u32*)data)[i];
}

void SystemMenu::Start()
{
    enterCriticalSection();
    for (int i = 0; i < 4; i++)
        dma_ntrStopSafe(i);

    // white, as the menu begins
    REG_DISPCNT = 0x10000;
    REG_DISPCNT_SUB = 0x10000;
    BG_PALETTE[0] = 0x7FFF;
    BG_PALETTE_SUB[0] = 0x7FFF;
    REG_BLDCNT = 0;
    REG_BLDCNT_SUB = 0;
    REG_MASTER_BRIGHT = 0;
    REG_MASTER_BRIGHT_SUB = 0;

    // main memory is cleared on the way, so the code waits in vram
    mem_setVramAMapping(MEM_VRAM_AB_LCDC);
    mem_setVramDMapping(MEM_VRAM_D_LCDC);
    copyToVram(0x06800000, _arm9Code.get(), _arm9Size);
    copyToVram(0x06860000, _arm7Code.get(), _arm7Size);
    mem_setVramCMapping(MEM_VRAM_C_ARM7_00000);
    mem_setVramDMapping(MEM_VRAM_D_ARM7_20000);
    WRAM_CR = 3;
    ipc_setArm9SyncBits(0);
    _data->arm7Address = _arm7Address;
    _data->arm7Size = _arm7Size;
    _data->shouldStart = true;
    ipc_sendFifoMessage(IPC_CHANNEL_SYSTEM_MENU, (u32)_data >> 5);

    DC_FlushAll();
    StartSystemMenu9(_arm9Address, _arm9Size);
}
