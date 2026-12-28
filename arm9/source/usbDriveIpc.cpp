#include "common.h"
#include <string.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include "usbDriveIpc.h"

extern u8 gDldiStub[];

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

void usbDrive_start()
{
    ipc_setChannelHandler(IPC_CHANNEL_USB, ipcMessageHandler, nullptr);
    sState = IPC_USB_STATE_WAITING;
    ipc_sendFifoMessage(IPC_CHANNEL_USB, IPC_USB_START);
}

void usbDrive_stop()
{
    ipc_sendFifoMessage(IPC_CHANNEL_USB, IPC_USB_STOP);
}

u32 usbDrive_getState()
{
    return sState;
}
