#include "common.h"
#include <string.h>
#include <nds/disc_io.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include <libtwl/rtos/rtosMutex.h>
#include <libtwl/rtos/rtosThread.h>
#include "tusb.h"
#include "device/dcd.h"
#include "DSPicoUsb.h"
#include "ipcChannels.h"
#include "usbDriveData.h"
#include "UsbStorage.h"

// Shows the SD card to a PC as a USB drive, over the port of the DSpico. After the
// mass-storage example of https://github.com/LNH-team/dspico-usb-examples (Zlib license, see
// libs/dspico-usb). The ARM9 stays off the card from when it asks for this until it gets
// IPC_USB_STATE_OFF.

#define BLOCK_SIZE  512

/// What a file system says about itself, in its first block and in the second entry of the FAT.
#define DIRTY_BOOT  1
#define DIRTY_FAT   2
/// For a card that was marked before: longer without a write is good enough.
#define QUIET_FRAMES    60

extern FN_MEDIUM_READSECTORS _DLDI_readSectors_ptr;
extern FN_MEDIUM_WRITESECTORS _DLDI_writeSectors_ptr;

rtos_mutex_t gCardMutex;

static rtos_thread_t sThread;
static u32 sThreadStack[512];
static bool sIsInitialized = false;
static u32 sBlockCount = 0;
/// @brief The first block of the card, and later what a block of the FAT was.
static u8 sBlock[BLOCK_SIZE] alignas(4);
static usb_drive_data_t* sData = nullptr;

static volatile u32 sRequest = 0;
static u8 sSentState = IPC_USB_STATE_OFF;
/// @brief Nothing of the PC gets to the card while this is false. Changed with the mutex held.
static volatile bool sIsActive = false;
static volatile bool sIsEjected = false;
/// @brief Of TinyUSB's own tud_mounted() the last connection is left after tud_disconnect().
static volatile bool sIsMounted = false;
static volatile bool sIsSuspended = false;
static bool sWasMounted = false;
/// @brief The DIRTY_* that the card already had when the PC got it.
static u32 sOldDirty = 0;
static u32 sLastWritten = 0;
static u32 sQuietFrames = 0;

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
    bool isRead = _DLDI_readSectors_ptr(0, 1, sBlock);
    rtos_unlockMutex(&gCardMutex);
    if (!isRead || sBlock[510] != 0x55 || sBlock[511] != 0xAA)
        return 0;

    // a card without a partition table starts with its file system
    if ((sBlock[0] == 0xEB || sBlock[0] == 0xE9) &&
        (memcmp(sBlock + 54, "FAT", 3) == 0 || memcmp(sBlock + 82, "FAT32   ", 8) == 0 ||
        memcmp(sBlock + 3, "EXFAT   ", 8) == 0))
    {
        if (memcmp(sBlock + 3, "EXFAT   ", 8) == 0)
            return readWord(sBlock + 72);
        u32 count = sBlock[19] | (sBlock[20] << 8);
        return count != 0 ? count : readWord(sBlock + 32);
    }

    u32 blockCount = 0;
    for (u32 entry = 0x1BE; entry < 0x1FE; entry += 16)
    {
        u32 end = readWord(sBlock + entry + 8) + readWord(sBlock + entry + 12);
        if (sBlock[entry + 4] != 0 && end > blockCount)
            blockCount = end;
    }
    return blockCount;
}

/// While something is written, Windows and Linux have a mark in the first block of the file
/// system, and some others in the FAT. It goes away on an eject, or with Windows also when
/// nothing was written for some seconds.
static u32 readDirty()
{
    if (sData->fatStart == 0)
        return 0;
    u32 dirty = 0;
    rtos_lockMutex(&gCardMutex);
    if (_DLDI_readSectors_ptr(sData->volumeStart, 1, sBlock) && (sBlock[sData->isFat32 ? 0x41 : 0x25] & 1))
        dirty |= DIRTY_BOOT;
    // here the bit is set when all is well
    if (_DLDI_readSectors_ptr(sData->fatStart, 1, sBlock) && !(sBlock[sData->isFat32 ? 7 : 3] & (sData->isFat32 ? 0x08 : 0x80)))
        dirty |= DIRTY_FAT;
    rtos_unlockMutex(&gCardMutex);
    return dirty;
}

/// An eject in the taskbar of Windows doesn't tell the drive anything, it only stops the port.
/// That looks the same as a pulled cable, so what counts is whether everything was written.
static bool isEverythingWritten()
{
    u32 dirty = readDirty();
    if (dirty & ~sOldDirty)
        return false;
    // a mark from before says nothing, it stays until the card is repaired
    return (sData->fatStart != 0 && !(sOldDirty & DIRTY_BOOT)) || sQuietFrames >= QUIET_FRAMES;
}

static void threadMain(void* arg)
{
    while (true)
        tud_task();
}

/// Follows the free space: what gets an entry in the FAT is taken, and what loses it is free.
/// To be asked before the blocks are written, with the mutex held.
static int getFreeChange(u32 block, const u8* data, u32 count)
{
    u32 entrySize = sData->isFat32 ? 4 : 2;
    u32 entriesPerBlock = BLOCK_SIZE / entrySize;
    int change = 0;
    for (u32 i = 0; i < count; i++)
    {
        // the second FAT is a copy
        u32 fatBlock = block + i - sData->fatStart;
        if (block + i < sData->fatStart || fatBlock >= sData->fatBlocks)
            continue;
        if (!_DLDI_readSectors_ptr(block + i, 1, sBlock))
            break;
        for (u32 j = 0; j < entriesPerBlock; j++)
        {
            u32 entry = fatBlock * entriesPerBlock + j;
            if (entry < 2 || entry >= sData->fatEntries)
                continue;
            const u8* before = sBlock + j * entrySize;
            const u8* after = data + i * BLOCK_SIZE + j * entrySize;
            bool wasFree = !(before[0] | before[1]);
            bool isFree = !(after[0] | after[1]);
            if (sData->isFat32)
            {
                // the upper four bits don't belong to the number
                wasFree = wasFree && !(before[2] | (before[3] & 0xF));
                isFree = isFree && !(after[2] | (after[3] & 0xF));
            }
            change += isFree - wasFree;
        }
    }
    return change;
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
    sIsMounted = false;
    sOldDirty = readDirty();
    sLastWritten = 0;
    sQuietFrames = 0;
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
    u32 request = sRequest;
    if (request != 0)
    {
        // the ARM9 waits for the answer before it asks for something else
        sRequest = 0;
        if (request == IPC_USB_STOP)
        {
            stop();
        }
        else if (!sIsActive)
        {
            sData = (usb_drive_data_t*)(request << 5);
            start();
        }
    }

    if (!sIsActive)
        return;
    u32 written = sData->writtenBlocks;
    sQuietFrames = written == sLastWritten ? sQuietFrames + 1 : 0;
    sLastWritten = written;

    bool isMounted = sIsMounted && !sIsSuspended;
    sWasMounted |= isMounted;
    u32 state = sSentState;
    if (sIsEjected)
        state = IPC_USB_STATE_EJECTED;
    else if (isMounted)
        state = IPC_USB_STATE_CONNECTED;
    else if (!sWasMounted)
        state = IPC_USB_STATE_WAITING;
    else if (sSentState == IPC_USB_STATE_CONNECTED || sSentState == IPC_USB_STATE_WAITING)
        state = isEverythingWritten() ? IPC_USB_STATE_EJECTED : IPC_USB_STATE_GONE;
    if (state != sSentState)
        sendState(state);
}

bool usbStorage_isActive()
{
    return sIsActive;
}

void usbStorage_shutDown()
{
    if (!sIsInitialized)
        return;
    // Not dcd_deinit(): after that command the DSpico's firmware hangs at the next reset of the
    // card, which is when a game starts. A reset turns the port off by itself.
    tud_disconnect();
    dcd_edpt_close_all(0);
    dcd_int_disable(0);
    rtos_lockMutex(&gCardMutex);
    card_romSetCmd(DSPICO_CMD_USB_COMMAND_CLEAR_EVENT_QUEUE);
    card_romStartXfer(DSPICO_USB_DEFAULT_COMMAND_SETTINGS, false);
    card_romWaitBusy();
    rtos_unlockMutex(&gCardMutex);
}

// ---------------- what TinyUSB calls for the PC ----------------

void tud_mount_cb()
{
    sIsEjected = false;
    sIsSuspended = false;
    sIsMounted = true;
}

void tud_umount_cb()
{
    sIsMounted = false;
}

void tud_suspend_cb(bool isWakeupAllowed)
{
    sIsSuspended = true;
}

void tud_resume_cb()
{
    sIsSuspended = false;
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
    if (isRead)
        sData->readBlocks = sData->readBlocks + size / BLOCK_SIZE;
    else if (sIsActive)
        sData->errorCount = sData->errorCount + 1;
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
    int change = sIsActive ? getFreeChange(block, buffer, size / BLOCK_SIZE) : 0;
    bool isWritten = sIsActive && _DLDI_writeSectors_ptr(block, size / BLOCK_SIZE, buffer);
    if (isWritten)
    {
        sData->writtenBlocks = sData->writtenBlocks + size / BLOCK_SIZE;
        sData->freeClusters = sData->freeClusters + change;
    }
    else if (sIsActive)
        sData->errorCount = sData->errorCount + 1;
    rtos_unlockMutex(&gCardMutex);
    return isWritten ? (int32_t)size : -1;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const command[16], void* buffer, uint16_t size)
{
    // SYNCHRONIZE CACHE: nothing is kept back here
    if (command[0] == 0x35)
        return 0;
    // everything else a drive needs is answered by TinyUSB
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
    return -1;
}
