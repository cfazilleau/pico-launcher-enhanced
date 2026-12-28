#include "common.h"
#include <string.h>
#include <nds/arm9/cache.h>
#include <nds/system.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include "usbDriveIpc.h"

extern u8 gDldiStub[];

static usb_drive_data_t sDataBuffer alignas(32);
static volatile u32 sState = IPC_USB_STATE_OFF;

static void ipcMessageHandler(u32 channel, u32 data, void* arg)
{
    sState = data;
}

bool usbDrive_isSupported()
{
    // the type of its SD card driver
    return memcmp(gDldiStub + 0x60, "PICO", 4) == 0;
}

void usbDrive_start(const usb_drive_data_t& data)
{
    memcpy(&sDataBuffer, &data, sizeof(sDataBuffer));
    DC_FlushRange(&sDataBuffer, sizeof(sDataBuffer));
    ipc_setChannelHandler(IPC_CHANNEL_USB, ipcMessageHandler, nullptr);
    sState = IPC_USB_STATE_WAITING;
    ipc_sendFifoMessage(IPC_CHANNEL_USB, (u32)memUncached(&sDataBuffer) >> 5);
}

void usbDrive_stop()
{
    ipc_sendFifoMessage(IPC_CHANNEL_USB, IPC_USB_STOP);
}

const usb_drive_data_t& usbDrive_getData()
{
    return *(const usb_drive_data_t*)memUncached(&sDataBuffer);
}

u32 usbDrive_getState()
{
    return sState;
}
