#include "common.h"
#include <algorithm>
#include <string.h>
#include "core/mini-printf.h"
#include "backlightIpc.h"
#include "usbDriveIpc.h"
#include "DsMenuFontData.h"
#include "DsMenuProcess.h"

// The page that shows the SD card to a PC as a USB drive, and what the PC does with it.

#define FRAMES_PER_SECOND   60
/// The PC pauses between files, that isn't the end yet.
#define IDLE_FRAMES         (2 * FRAMES_PER_SECOND)
#define ERROR_FRAMES        (10 * FRAMES_PER_SECOND)

#define COLOR_TO_CARD       0xE86000
#define COLOR_TO_PC         0x0A5FD0
#define COLOR_WARNING       0xB80018
#define COLOR_BOX           0x888888

void DsMenuProcess::OpenUsbDrive()
{
    if (_scanRunning)
    {
        PlaySound(DsMenuSound::Refuse);
        Say(DsText::Reading);
        return;
    }
    PlaySound(DsMenuSound::Open);
    if (_settingsChanged)
        SaveSettings();
    FinishSaving();
    _usbWasConnected = false;
    _usbState = IPC_USB_STATE_WAITING;
    _usbActivity = UsbActivity::Idle;
    _usbFrames = 0;
    _usbErrorFrames = 0;
    _usbSeconds = 0;
    _usbSpeed = 0;
    _usbLastErrors = 0;
    memset(_usbLastBlocks, 0, sizeof(_usbLastBlocks));
    memset(_usbSecondBlocks, 0, sizeof(_usbSecondBlocks));
    memset(_usbHistory, 0, sizeof(_usbHistory));
    memset(&_usbData, 0, sizeof(_usbData));
    _usbClusterBlocks = 0;

    // a card that doesn't have the number of its free clusters takes some seconds
    _usbPreparing = true;
    _usbPrepared = false;
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        FATFS* fileSystem;
        DWORD freeClusters;
        if (f_getfree("", &freeClusters, &fileSystem) == FR_OK &&
            (fileSystem->fs_type == FS_FAT32 || fileSystem->fs_type == FS_FAT16))
        {
            _usbData.volumeStart = fileSystem->volbase;
            _usbData.fatStart = fileSystem->fatbase;
            _usbData.fatBlocks = fileSystem->fsize;
            _usbData.fatEntries = fileSystem->n_fatent;
            _usbData.isFat32 = fileSystem->fs_type == FS_FAT32;
            _usbData.freeClusters = freeClusters;
            _usbClusterBlocks = fileSystem->csize;
        }
        _usbPrepared = true;
        return TaskResult<void>::Completed();
    });
    OpenPage(Page::UsbDrive);
}

void DsMenuProcess::UpdateUsbDrive()
{
    if (_usbPreparing)
    {
        if (!_usbPrepared)
            return;
        // Two sides that write to one file system would destroy it. So everything is saved, and
        // without the thread nothing here can get to the card.
        _ioTaskQueue.WaitForQueued();
        _ioTaskQueue.StopThread();
        usbDrive_start(_usbData);
        _usbPreparing = false;
        _pageChanged = true;
        _previewOutdated = true;
        return;
    }

    u32 state = usbDrive_getState();
    if (state == _usbState)
    {
        if (state == IPC_USB_STATE_CONNECTED)
            UpdateUsbTraffic();
        return;
    }
    _usbState = state;
    _usbActivity = UsbActivity::Idle;
    _usbIdleFrames = IDLE_FRAMES;
    _usbSpeed = 0;
    if (state == IPC_USB_STATE_CONNECTED)
    {
        _usbWasConnected = true;
        PlaySound(DsMenuSound::Open);
    }
    else if (_popupOpen)
    {
        // it was about the PC that had the card
        _popupOpen = false;
    }
    _pageChanged = true;
    _previewOutdated = true;
    if (state != IPC_USB_STATE_OFF)
        return;
    if (_usbWasConnected)
    {
        // the PC may have changed anything, so everything is read again from the beginning
        OpenPage(Page::Working);
        if (f_mount(&gFatFs, "fat:", 1) != FR_OK)
        {
            power_turnOff();
            return;
        }
        _ioTaskQueue.StartThread(1, _ioTaskThreadStack, sizeof(_ioTaskThreadStack));
        gProcessManager.Goto<DsMenuProcess>();
        return;
    }
    // no PC was there, so the card is as it was
    _ioTaskQueue.StartThread(1, _ioTaskThreadStack, sizeof(_ioTaskThreadStack));
    OpenPage(Page::Settings);
}

/// Every frame while a PC has the card.
void DsMenuProcess::UpdateUsbTraffic()
{
    const usb_drive_data_t& data = usbDrive_getData();
    u32 blocks[2] = { data.writtenBlocks, data.readBlocks };
    bool isWriting = blocks[0] != _usbLastBlocks[0];
    bool isReading = blocks[1] != _usbLastBlocks[1];
    memcpy(_usbLastBlocks, blocks, sizeof(blocks));

    UsbActivity activity = _usbActivity == UsbActivity::Error ? UsbActivity::Idle : _usbActivity;
    if (isWriting || isReading)
    {
        _usbIdleFrames = 0;
        if (activity == UsbActivity::Idle)
            activity = isWriting ? UsbActivity::Writing : UsbActivity::Reading;
    }
    else if (_usbIdleFrames < IDLE_FRAMES)
    {
        _usbIdleFrames++;
    }

    _usbFrames++;
    if (_usbFrames % FRAMES_PER_SECOND == 0)
    {
        int written = (blocks[0] - _usbSecondBlocks[0]) / 2;
        int read = (blocks[1] - _usbSecondBlocks[1]) / 2;
        memcpy(_usbSecondBlocks, blocks, sizeof(blocks));
        // a copy to the card reads a bit too, and the other way around
        bool isMoreWritten = written >= read;
        _usbSpeed = written + read;
        if (_usbSpeed > 0)
            activity = isMoreWritten ? UsbActivity::Writing : UsbActivity::Reading;
        memmove(_usbHistory, _usbHistory + 1, sizeof(_usbHistory) - sizeof(_usbHistory[0]));
        int bar = std::min(_usbSpeed, 32767);
        _usbHistory[USB_HISTORY_LENGTH - 1] = isMoreWritten ? bar : -bar;
        _usbSeconds++;
    }

    if (_usbIdleFrames == IDLE_FRAMES)
        activity = UsbActivity::Idle;
    if (data.errorCount != _usbLastErrors)
    {
        _usbLastErrors = data.errorCount;
        _usbErrorFrames = ERROR_FRAMES;
        _pageChanged = true;
    }
    if (_usbErrorFrames > 0)
    {
        _usbErrorFrames--;
        activity = UsbActivity::Error;
    }

    if (activity != _usbActivity)
    {
        if (activity == UsbActivity::Error || _usbActivity == UsbActivity::Error)
            _previewOutdated = true;
        _usbActivity = activity;
        _pageChanged = true;
    }
    // while the page fades in or everything is drawn again anyway, there is nothing to add
    if (_pageOpening || _pageChanged)
        return;
    if (_usbFrames % FRAMES_PER_SECOND == 0)
        DrawUsbNumbers();
    // still ones don't change, and with an error the red cross is over them
    if (_usbFrames % 16 == 0 && (activity == UsbActivity::Writing || activity == UsbActivity::Reading))
        DrawUsbDots();
}

void DsMenuProcess::ShowUsbPreview()
{
    DsText line1 = DsText::UsbTip1, line2 = DsText::UsbTip2;
    if (_usbState == IPC_USB_STATE_ERROR || _usbActivity == UsbActivity::Error)
    {
        line1 = DsText::UsbTipError1;
        line2 = DsText::UsbTipError2;
    }
    else if (_usbState == IPC_USB_STATE_WAITING)
    {
        line1 = DsText::UsbTipCable1;
        line2 = DsText::UsbTipCable2;
    }
    else if (_usbState == IPC_USB_STATE_EJECTED)
    {
        line1 = DsText::UsbTipEjected1;
        line2 = DsText::UsbTipEjected2;
    }
    else if (_usbState == IPC_USB_STATE_GONE)
    {
        line1 = DsText::UsbTipGone1;
        line2 = DsText::UsbTipGone2;
    }
    _topScreen.ShowUsbPreview(GetDsText(DsText::UsbDrive), GetDsText(line1), GetDsText(line2));
}

/// A white box with a gray edge, for a part of the page.
static void drawBox(Canvas& canvas, int x, int y, int width, int height)
{
    canvas.Fill(x, y, width, height, 0xFFFFFF);
    canvas.Box(x, y, width, height, COLOR_BOX);
}

void DsMenuProcess::DrawUsbDrive()
{
    DrawTitle(GetDsText(DsText::UsbDrive), GetDsText(DsText::BackHint), "");

    DsText title = DsText::UsbWaiting, info = DsText::UsbWaitingInfo;
    u32 infoColor = DsMenuArt::INK_DIM;
    bool isError = _usbState == IPC_USB_STATE_ERROR || _usbActivity == UsbActivity::Error;
    char text[64];
    text[0] = 0;
    if (_usbPreparing)
    {
        title = DsText::UsbPreparing;
        info = DsText::UsbPreparingInfo;
    }
    else if (isError)
    {
        title = DsText::UsbCardError;
        infoColor = COLOR_WARNING;
        info = _usbState == IPC_USB_STATE_ERROR ? DsText::UsbNoCard :
            _usbLastErrors == 1 ? DsText::UsbErrorOnce : DsText::UsbErrorTimes;
        mini_snprintf(text, sizeof(text), GetDsText(info), _usbLastErrors);
    }
    else if (_usbState == IPC_USB_STATE_CONNECTED && _usbActivity == UsbActivity::Idle)
    {
        title = DsText::UsbIdle;
        info = DsText::UsbIdleInfo;
    }
    else if (_usbState == IPC_USB_STATE_CONNECTED)
    {
        title = _usbActivity == UsbActivity::Writing ? DsText::UsbWriting : DsText::UsbReading;
        info = DsText::UsbBusyInfo;
        infoColor = COLOR_WARNING;
    }
    else if (_usbState == IPC_USB_STATE_EJECTED)
    {
        title = DsText::UsbEjected;
        info = DsText::UsbEjectedInfo;
    }
    else if (_usbState == IPC_USB_STATE_GONE)
    {
        title = DsText::UsbGone;
        info = DsText::UsbGoneInfo;
        infoColor = COLOR_WARNING;
    }

    drawBox(_canvas, 16, 28, 224, 40);
    DsMenuArt::MemoryCard(_canvas, 23, 36, isError ? COLOR_WARNING : COLOR_TO_PC);
    DsMenuArt::Computer(_canvas, 84, 36, _usbState == IPC_USB_STATE_CONNECTED);
    DrawUsbDots();
    if (isError || _usbState == IPC_USB_STATE_GONE)
    {
        for (int i = 0; i < 9; i++)
        {
            _canvas.Fill(59 + i, 43 + i, 2, 2, COLOR_WARNING);
            _canvas.Fill(67 - i, 43 + i, 2, 2, COLOR_WARNING);
        }
    }
    _canvas.Text(121, 38, GetDsText(title), DsMenuArt::INK);
    _canvas.Text(121, 51, text[0] ? text : GetDsText(info), infoColor);

    if (_usbWasConnected)
    {
        DrawUsbNumbers();
        return;
    }
    if (_usbState == IPC_USB_STATE_ERROR)
        return;
    static const DsText steps[3][2] =
    {
        { DsText::UsbStep1A, DsText::UsbStep1B },
        { DsText::UsbStep2A, DsText::UsbStep2B },
        { DsText::UsbStep3A, DsText::UsbStep3B }
    };
    drawBox(_canvas, 16, 73, 224, 91);
    for (int i = 0; i < 3; i++)
    {
        int y = 80 + i * 28;
        const char number[2] = { (char)('1' + i), 0 };
        _canvas.Fill(23, y - 1, 13, 13, COLOR_TO_PC);
        _canvas.TextCentered(30, y + 2, number, 0xFFFFFF);
        _canvas.Text(43, y, GetDsText(steps[i][0]), DsMenuArt::INK);
        _canvas.Text(43, y + 12, GetDsText(steps[i][1]), DsMenuArt::INK);
    }
}

/// The dots between the card and the PC, which move with the data.
void DsMenuProcess::DrawUsbDots()
{
    int step = _usbFrames / 16 % 3;
    for (int i = 0; i < 5; i++)
    {
        u32 color = _usbState == IPC_USB_STATE_CONNECTED ? 0xB8B8B8 : 0xE0E0E0;
        if (_usbActivity == UsbActivity::Writing && (i + step) % 3 == 0)
            color = COLOR_TO_CARD;
        else if (_usbActivity == UsbActivity::Reading && (i + 3 - step) % 3 == 0)
            color = COLOR_TO_PC;
        _canvas.Fill(48 + i * 7, 46, 4, 4, color);
    }
}

/// "36.2 MB" or "12.40 GB".
static void formatSize(char* text, u32 size, u32 kilobytes)
{
    if (kilobytes < 1000 * 1024)
        mini_snprintf(text, size, "%u.%u MB", kilobytes / 1024, kilobytes % 1024 * 10 / 1024);
    else
        mini_snprintf(text, size, "%u.%02u GB", kilobytes / (1024 * 1024), kilobytes / 1024 % 1024 * 100 / 1024);
}

void DsMenuProcess::DrawUsbNumbers()
{
    // a bar for each second
    drawBox(_canvas, 16, 73, 151, 54);
    _canvas.Text(20, 78, GetDsText(DsText::UsbTopSpeed), DsMenuArt::INK_DIM);
    _canvas.TextRight(163, 78, GetDsText(DsText::UsbGraphTime), DsMenuArt::INK_DIM);
    for (int x = 19; x < 164; x += 4)
    {
        _canvas.Fill(x, 89, 2, 1, 0xC8C8C8);
        _canvas.Fill(x, 106, 2, 1, 0xD8D8D8);
    }
    for (int i = 0; i < USB_HISTORY_LENGTH; i++)
    {
        int speed = _usbHistory[i];
        int height = std::min((std::abs(speed) * 35 + 1023) / 1024, 35);
        if (height > 0)
            _canvas.Fill(21 + i * 3, 124 - height, 2, height, speed > 0 ? COLOR_TO_CARD : COLOR_TO_PC);
    }
    _canvas.Fill(19, 124, 145, 1, COLOR_BOX);

    drawBox(_canvas, 171, 73, 69, 54);
    _canvas.TextCentered(206, 78, GetDsText(DsText::UsbSpeed), DsMenuArt::INK_DIM);
    _canvas.TextCentered(206, 114, GetDsText(DsText::UsbSpeedUnit), DsMenuArt::INK_DIM);
    // the digits of the drawn font at twice their size, 5 wide with the space after them
    char text[32];
    mini_snprintf(text, sizeof(text), "%u", _usbSpeed);
    u32 color = _usbSpeed == 0 ? DsMenuArt::INK_FAINT :
        _usbHistory[USB_HISTORY_LENGTH - 1] > 0 ? COLOR_TO_CARD : COLOR_TO_PC;
    int x = 207 - strlen(text) * 5;
    for (const char* digit = text; *digit; digit++, x += 10)
    {
        const u16* rows = gDsMenuGlyphs[*digit - ' '].rows;
        for (int row = 4; row < 12; row++)
        {
            for (int column = 0; column < 5; column++)
            {
                if (rows[row] & (0x8000 >> column))
                    _canvas.Fill(x + column * 2, 93 + (row - 4) * 2, 2, 2, color);
            }
        }
    }

    const usb_drive_data_t& data = usbDrive_getData();
    drawBox(_canvas, 16, 132, 224, 32);
    _canvas.Fill(141, 136, 1, 24, 0xD0D0D0);
    _canvas.Fill(22, 138, 7, 7, COLOR_TO_CARD);
    _canvas.Text(33, 138, GetDsText(DsText::UsbToCard), DsMenuArt::INK);
    formatSize(text, sizeof(text), data.writtenBlocks / 2);
    _canvas.TextRight(137, 138, text, DsMenuArt::INK);
    _canvas.Fill(22, 151, 7, 7, COLOR_TO_PC);
    _canvas.Text(33, 151, GetDsText(DsText::UsbToPc), DsMenuArt::INK);
    formatSize(text, sizeof(text), data.readBlocks / 2);
    _canvas.TextRight(137, 151, text, DsMenuArt::INK);

    _canvas.Text(147, 138, GetDsText(DsText::UsbTime), DsMenuArt::INK);
    if (_usbSeconds < 3600)
        mini_snprintf(text, sizeof(text), "%02u:%02u", _usbSeconds / 60, _usbSeconds % 60);
    else
        mini_snprintf(text, sizeof(text), "%u:%02u:%02u", _usbSeconds / 3600, _usbSeconds / 60 % 60, _usbSeconds % 60);
    _canvas.TextRight(235, 138, text, DsMenuArt::INK);
    _canvas.Text(147, 151, GetDsText(DsText::UsbFree), DsMenuArt::INK);
    if (_usbClusterBlocks == 0)
        strcpy(text, "-");
    else
        formatSize(text, sizeof(text), data.freeClusters * _usbClusterBlocks / 2);
    _canvas.TextRight(235, 151, text, DsMenuArt::INK);
}
