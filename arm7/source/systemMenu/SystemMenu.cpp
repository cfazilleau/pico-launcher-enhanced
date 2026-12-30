#include "common.h"
#include <string.h>
#include <nds/interrupts.h>
#include <nds/system.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include <libtwl/sound/sound.h>
#include "ipcChannels.h"
#include "systemMenuData.h"
#include "SystemMenu.h"

extern "C" u32 ReadBiosByte(u32 address);
extern "C" const u32 SystemMenu7Start[];
extern "C" const u32 SystemMenu7End[];

static system_menu_data_t* volatile sData = nullptr;

static void ipcMessageHandler(u32 channel, u32 data, void* arg)
{
    sData = (system_menu_data_t*)(data << 5);
}

static void readConsole(system_menu_data_t* data)
{
    // in parts, since interrupts are off during each
    u32 end = data->readEnd ? data->readEnd : SYSTEM_MENU_FIRMWARE_SIZE;
    readFirmware(0, data->firmware, 0x200);
    for (u32 i = data->readStart & ~0x1FF; i < end; i += 0x200)
        readFirmware(i, data->firmware + i, 0x200);

    // only the menu of a DS is encrypted with it
    if (!data->readEnd && memcmp(data->firmware + 8, "MAC", 3) == 0)
    {
        int irqs = enterCriticalSection();
        for (u32 i = 0; i < SYSTEM_MENU_KEY_SIZE / 4; i++)
        {
            u32 word = 0;
            for (u32 j = 0; j < 4; j++)
                word |= ReadBiosByte(0x30 + i * 4 + j) << (j * 8);
            data->key[i] = word;
        }
        leaveCriticalSection(irqs);
    }
    data->readDone = true;
}

void systemMenu_init()
{
    ipc_setChannelHandler(IPC_CHANNEL_SYSTEM_MENU, ipcMessageHandler, nullptr);
}

void systemMenu_update()
{
    system_menu_data_t* data = sData;
    if (!data)
        return;
    // the memory can be used for something else once it is read
    sData = nullptr;
    if (!data->shouldStart)
    {
        readConsole(data);
        return;
    }

    snd_setMasterEnable(false);
    enterCriticalSection();
    vu32* vram = (vu32*)0x06000000;
    for (int i = 0; i < SystemMenu7End - SystemMenu7Start; i++)
        vram[i] = SystemMenu7Start[i];
    ((void (*)(u32, u32))vram)(data->arm7Address, data->arm7Size);
}
