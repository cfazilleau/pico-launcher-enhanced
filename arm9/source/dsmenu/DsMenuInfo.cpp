#include "common.h"
#include <algorithm>
#include <string.h>
#include <nds/system.h>
#include "core/mini-printf.h"
#include "core/StringUtil.h"
#include "fat/File.h"
#include "picoLoaderBootstrap.h"
#include "systemMenu/SystemGraphics.h"
#include "Version.h"
#include "DsMenuProcess.h"

// The page with what is needed to find out why something fails on a console, all on one
// screen for a photo. Nothing on it says whose console it is: no Wi-Fi address, no name.

#define LOG_PATH        "/_pico/launcher.log"
#define LINE_HEIGHT     11

extern u8 gDldiStub[];

void DsMenuProcess::OpenInfo()
{
    PlaySound(DsMenuSound::Open);
    _infoAsked++;
    _infoShown = false;
    _previewOutdated = true;
    OpenPage(Page::Info);
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        const auto file = std::make_unique<File>();
        _infoLoaderVersion = pload_readApiVersion();
        _infoLoaderIsEnhanced = false;
        if (file->Open("/_pico/picoLoader7.bin", FA_OPEN_EXISTING | FA_READ) == FR_OK)
        {
            u32 magic = 0;
            file->Seek(offsetof(pload_header7_t, enhanced));
            _infoLoaderIsEnhanced = file->ReadExact(&magic, sizeof(magic)) && magic == PLOAD_ENHANCED_MAGIC;
            file->Close();
        }

        _infoError[0] = 0;
        if (file->Open(LOG_PATH, FA_OPEN_EXISTING | FA_READ) == FR_OK)
        {
            char end[256];
            u32 length = 0;
            u32 size = file->GetSize();
            file->Seek(size - std::min<u32>(size, sizeof(end) - 1));
            if (file->Read(end, sizeof(end) - 1, length) != FR_OK)
                length = 0;
            while (length > 0 && (end[length - 1] == '\n' || end[length - 1] == '\r'))
                length--;
            end[length] = 0;
            const char* lastLine = strrchr(end, '\n');
            StringUtil::Copy(_infoError, lastLine ? lastLine + 1 : end, sizeof(_infoError));
            file->Close();
        }

        // last, since it takes some seconds on a card that doesn't have the number of its
        // free clusters
        FATFS* fileSystem;
        DWORD freeClusters;
        _infoCardSize = 0;
        if (f_getfree("", &freeClusters, &fileSystem) == FR_OK)
        {
            _infoCardSize = (u64)(fileSystem->n_fatent - 2) * fileSystem->csize / 2;
            _infoCardFree = (u64)freeClusters * fileSystem->csize / 2;
        }
        _infoRead = _infoRead + 1;
        return TaskResult<void>::Completed();
    });
}

void DsMenuProcess::DrawInfoLine(int line, DsText name, const char* text)
{
    char fitted[256];
    StringUtil::Copy(fitted, text, sizeof(fitted));
    Canvas::FitText(fitted, sizeof(fitted), 155);
    int y = 31 + line * LINE_HEIGHT;
    _canvas.Text(20, y, GetDsText(name), DsMenuArt::INK_DIM);
    _canvas.Text(82, y, fitted, DsMenuArt::INK);
}

void DsMenuProcess::DrawInfo()
{
    static const char* const languages[8] =
    {
        "Japanese", "English", "French", "German", "Italian", "Spanish", "Chinese", "Korean"
    };
    static const char* const fileSystems[5] = { "?", "FAT12", "FAT16", "FAT32", "exFAT" };
    const char* unknown = GetDsText(DsText::InfoUnknown);

    DrawTitle(GetDsText(DsText::Info), GetDsText(DsText::BackHint), "");
    _canvas.Fill(16, 27, 224, 137, 0xFFFFFF);
    _canvas.Box(16, 27, 224, 137, 0x888888);

    char text[64];
    int line = 0;
    FormatLauncherVersion(text, sizeof(text), true);
    DrawInfoLine(line++, DsText::InfoLauncher, text);

    const u8* header = SystemGraphics::GetFirmwareHeader();
    StringUtil::Copy(text, unknown, sizeof(text));
    if (header)
    {
        switch (header[0x1D])
        {
            case 0xFF: StringUtil::Copy(text, "Nintendo DS", sizeof(text)); break;
            case 0x20: StringUtil::Copy(text, "DS Lite", sizeof(text)); break;
            case 0x43: StringUtil::Copy(text, "iQue DS", sizeof(text)); break;
            case 0x63: StringUtil::Copy(text, "iQue DS Lite", sizeof(text)); break;
            case 0x57: StringUtil::Copy(text, "DSi or 3DS", sizeof(text)); break;
            default: mini_snprintf(text, sizeof(text), "%s (%02X)", unknown, header[0x1D]); break;
        }
    }
    DrawInfoLine(line++, DsText::InfoConsole, text);

    mini_snprintf(text, sizeof(text), "%s, %s", isDSiMode() ? "DSi" : "DS", languages[PersonalData->language & 7]);
    DrawInfoLine(line++, DsText::InfoMode, text);

    // the name, the day it was made, and the checksums of its menu and start code, which a
    // changed firmware like FlashMe has others of
    StringUtil::Copy(text, unknown, sizeof(text));
    if (header)
    {
        char name[5] = {};
        for (int i = 0; i < 4; i++)
            name[i] = header[8 + i] > ' ' && header[8 + i] < 0x7F ? header[8 + i] : '?';
        mini_snprintf(text, sizeof(text), "%s 20%02X-%02X-%02X %02X%02X %02X%02X", name,
            header[0x1C], header[0x1B], header[0x1A], header[5], header[4], header[7], header[6]);
    }
    DrawInfoLine(line++, DsText::InfoFirmware, text);

    SystemGraphics::Status status = SystemGraphics::GetStatus();
    DsText menu = status == SystemGraphics::Status::Loaded ? DsText::InfoMenuUsed :
        status == SystemGraphics::Status::NoMenu ? DsText::InfoNone :
        status == SystemGraphics::Status::OtherVersion ? DsText::InfoMenuOther : DsText::InfoMenuFailed;
    mini_snprintf(text, sizeof(text), GetDsText(menu), SystemGraphics::GetVersion());
    DrawInfoLine(line++, DsText::InfoMenu, text);

    // the name in the driver that the card put into the launcher
    memcpy(text, gDldiStub + 0x10, 48);
    text[48] = 0;
    DrawInfoLine(line++, DsText::InfoCard, text);

    if (!_infoShown)
        strcpy(text, "...");
    else if (_infoCardSize == 0)
        StringUtil::Copy(text, unknown, sizeof(text));
    else
        mini_snprintf(text, sizeof(text), "%u MB, %s, %u B clusters", _infoCardSize / 1024,
            fileSystems[gFatFs.fs_type <= 4 ? gFatFs.fs_type : 0], gFatFs.csize * 512);
    DrawInfoLine(line++, DsText::InfoSd, text);
    if (_infoShown && _infoCardSize != 0)
        mini_snprintf(text, sizeof(text), "%u MB", _infoCardFree / 1024);
    DrawInfoLine(line++, DsText::InfoSdFree, text);

    if (!_infoShown)
        strcpy(text, "...");
    else if (_infoLoaderVersion == 0)
        StringUtil::Copy(text, GetDsText(DsText::InfoNotFound), sizeof(text));
    else
        mini_snprintf(text, sizeof(text), _infoLoaderIsEnhanced ? "Enhanced, API %u" : "API %u", _infoLoaderVersion);
    DrawInfoLine(line++, DsText::InfoLoader, text);

    const char* path = pload_getLauncherPath();
    DrawInfoLine(line++, DsText::InfoBootFile, path[0] ? path : unknown);

    u32 games = 0, folders = 0;
    for (u32 i = 0; _library && i < _library->GetCount(); i++)
    {
        if (_library->GetEntry(i).isFolder)
            folders++;
        else
            games++;
    }
    mini_snprintf(text, sizeof(text), "%u, and %u folders", games, folders);
    DrawInfoLine(line++, DsText::InfoGames, text);

    DrawInfoLine(line++, DsText::InfoError, !_infoShown ? "..." : _infoError[0] ? _infoError : GetDsText(DsText::InfoNone));
}
