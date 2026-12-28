#include "common.h"
#include <string.h>
#include <nds/disc_io.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include <libtwl/mem/memSwap.h>
#include <libtwl/rtos/rtosMutex.h>
#include <libtwl/rtos/rtosThread.h>
#include "tusb.h"
#include "ipcChannels.h"
#include "UsbStorage.h"

// Shows the SD card to a PC as a USB drive, over the port of the DSpico. After the
// mass-storage example of https://github.com/LNH-team/dspico-usb-examples (Zlib license, see
// libs/dspico-usb). The ARM9 stays off the card from IPC_USB_START until it gets
// IPC_USB_STATE_OFF.

#define BLOCK_SIZE  512

extern FN_MEDIUM_READSECTORS _DLDI_readSectors_ptr;
extern FN_MEDIUM_WRITESECTORS _DLDI_writeSectors_ptr;

rtos_mutex_t gCardMutex;

static rtos_thread_t sThread;
static u32 sThreadStack[512];
static bool sIsInitialized = false;
static u32 sBlockCount = 0;
static u8 sFirstBlock[BLOCK_SIZE] alignas(4);

static volatile u8 sRequest = 0;
static u8 sSentState = IPC_USB_STATE_OFF;
/// @brief Nothing of the PC gets to the card while this is false. Changed with the mutex held.
static volatile bool sIsActive = false;
static volatile bool sIsEjected = false;
static bool sWasMounted = false;

static void ipcMessageHandler(u32 channel, u32 data, void* arg)
{
    sRequest = data;
}

static u32 readWord(const u8* data)
{
    return data[0] | (data[1] << 8) | (data[2] << 16) | (data[3] << 24);
}

/// The DSpico doesn't tell how large the card is, so it is as large as its partitions.
static u32 findBlockCount()
{
    rtos_lockMutex(&gCardMutex);
    bool isRead = _DLDI_readSectors_ptr(0, 1, sFirstBlock);
    rtos_unlockMutex(&gCardMutex);
    if (!isRead || sFirstBlock[510] != 0x55 || sFirstBlock[511] != 0xAA)
        return 0;

    // a card without a partition table starts with its file system
    if ((sFirstBlock[0] == 0xEB || sFirstBlock[0] == 0xE9) &&
        (memcmp(sFirstBlock + 54, "FAT", 3) == 0 || memcmp(sFirstBlock + 82, "FAT32   ", 8) == 0 ||
        memcmp(sFirstBlock + 3, "EXFAT   ", 8) == 0))
    {
        if (memcmp(sFirstBlock + 3, "EXFAT   ", 8) == 0)
            return readWord(sFirstBlock + 72);
        u32 count = sFirstBlock[19] | (sFirstBlock[20] << 8);
        return count != 0 ? count : readWord(sFirstBlock + 32);
    }

    u32 blockCount = 0;
    for (u32 entry = 0x1BE; entry < 0x1FE; entry += 16)
    {
        u32 end = readWord(sFirstBlock + entry + 8) + readWord(sFirstBlock + entry + 12);
        if (sFirstBlock[entry + 4] != 0 && end > blockCount)
            blockCount = end;
    }
    return blockCount;
}

static void threadMain(void* arg)
{
    while (true)
        tud_task();
}

static void sendState(u32 state)
{
    sSentState = state;
    ipc_sendFifoMessage(IPC_CHANNEL_USB, state);
}

static void start()
{
    sIsEjected = false;
    sWasMounted = false;
    if (!sIsInitialized)
    {
        sBlockCount = findBlockCount();
        if (sBlockCount == 0)
        {
            sendState(IPC_USB_STATE_ERROR);
            return;
        }
    }
    sIsActive = true;
    sendState(IPC_USB_STATE_WAITING);
    if (sIsInitialized)
    {
        tud_connect();
        return;
    }
    sIsInitialized = true;
    tusb_rhport_init_t device = { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO };
    tusb_init(0, &device);
    rtos_createThread(&sThread, 3, threadMain, nullptr, sThreadStack, sizeof(sThreadStack));
    rtos_wakeupThread(&sThread);
}

static void stop()
{
    // what is being written gets finished first
    rtos_lockMutex(&gCardMutex);
    sIsActive = false;
    rtos_unlockMutex(&gCardMutex);
    if (sIsInitialized)
        tud_disconnect();
    sendState(IPC_USB_STATE_OFF);
}

void usbStorage_init()
{
    rtos_createMutex(&gCardMutex);
    ipc_setChannelHandler(IPC_CHANNEL_USB, ipcMessageHandler, nullptr);
}

void usbStorage_update()
{
    u8 request = mem_swapByte(0, &sRequest);
    if (request == IPC_USB_START && !sIsActive)
        start();
    else if (request == IPC_USB_STOP)
        stop();

    if (!sIsActive)
        return;
    bool isMounted = tud_mounted() && !tud_suspended();
    sWasMounted |= isMounted;
    u32 state = isMounted && !sIsEjected ? IPC_USB_STATE_CONNECTED :
        sWasMounted ? IPC_USB_STATE_GONE : IPC_USB_STATE_WAITING;
    if (state != sSentState)
        sendState(state);
}

bool usbStorage_isActive()
{
    return sIsActive;
}

// ---------------- what TinyUSB calls for the PC ----------------

void tud_mount_cb()
{
    sIsEjected = false;
}

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendorId[8], uint8_t productId[16], uint8_t productRevision[4])
{
    memcpy(vendorId, "DSpico  ", 8);
    memcpy(productId, "SD card         ", 16);
    memcpy(productRevision, "1.0 ", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun)
{
    return sIsActive && !sIsEjected;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t* blockCount, uint16_t* blockSize)
{
    *blockCount = sBlockCount;
    *blockSize = BLOCK_SIZE;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t powerCondition, bool start, bool loadEject)
{
    if (loadEject)
        sIsEjected = !start;
    return true;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t block, uint32_t offset, void* buffer, uint32_t size)
{
    if (offset != 0 || size % BLOCK_SIZE != 0)
        return -1;
    rtos_lockMutex(&gCardMutex);
    bool isRead = sIsActive && _DLDI_readSectors_ptr(block, size / BLOCK_SIZE, buffer);
    rtos_unlockMutex(&gCardMutex);
    return isRead ? (int32_t)size : -1;
}

bool tud_msc_is_writable_cb(uint8_t lun)
{
    return true;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t block, uint32_t offset, uint8_t* buffer, uint32_t size)
{
    if (offset != 0 || size % BLOCK_SIZE != 0)
        return -1;
    rtos_lockMutex(&gCardMutex);
    bool isWritten = sIsActive && _DLDI_writeSectors_ptr(block, size / BLOCK_SIZE, buffer);
    rtos_unlockMutex(&gCardMutex);
    return isWritten ? (int32_t)size : -1;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const command[16], void* buffer, uint16_t size)
{
    // everything else a drive needs is answered by TinyUSB
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
    return -1;
}
