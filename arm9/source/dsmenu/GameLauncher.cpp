#include "common.h"
#include <string.h>
#include "core/Environment.h"
#include "core/StringUtil.h"
#include "core/mini-printf.h"
#include "fat/File.h"
#include "cheats/EmptyCheatRepository.h"
#include "cheats/PicoLoaderCheatDataFactory.h"
#include "cheats/UsrCheatRepositoryFactory.h"
#include "romBrowser/FileType/FileType.h"
#include "romBrowser/FileType/Nds/NdsFileType.h"
#include "romBrowser/FileType/Nds/NdsRomHeader.h"
#include "romBrowser/SaveFileName.h"
#include "picoLoaderBootstrap.h"
#include "rtcIpc.h"
#include "SaveCheats.h"
#include "TileCache.h"
#include "GameLauncher.h"

const char* GameLauncher::GetFileName() const
{
    return strrchr(_path, '/') + 1;
}

const ICheatRepository& GameLauncher::GetCheatRepository()
{
    if (!_cheatRepository)
    {
        _cheatRepository = UsrCheatRepositoryFactory().FromUsrCheatDat("/_pico/usrcheat.dat");
        if (!_cheatRepository)
            _cheatRepository = std::make_unique<EmptyCheatRepository>();
    }
    return *_cheatRepository;
}

void GameLauncher::Start(const char* path, u32 saveSlot, u16 saveSlots, bool isGame, bool clearCheats)
{
    StringUtil::Copy(_path, path, sizeof(_path));
    _saveSlot = saveSlot;
    _saveSlots = saveSlots;
    _isGame = isGame;
    _clearCheats = clearCheats;
    _refused = false;
    _taskDone = false;
    _state = State::Checking;
    _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
    {
        Check();
        _taskDone = true;
        return TaskResult<void>::Completed();
    });
}

bool GameLauncher::Update(DsText& error)
{
    if (!_taskDone)
        return true;
    if (_state == State::Checking)
    {
        if (_refused)
        {
            _state = State::Idle;
            error = _error;
            return false;
        }
        Record();
        _taskDone = false;
        _state = State::Preparing;
        _ioTaskQueue.Enqueue([this] (const vu8& cancelRequested)
        {
            Prepare();
            _taskDone = true;
            return TaskResult<void>::Completed();
        });
    }
    else if (_state == State::Preparing)
    {
        if (_refused)
        {
            _state = State::Idle;
            error = _error;
            return false;
        }
        _state = State::Ready;
    }
    return true;
}

/// Turns a launch away that can't go as asked, before anything about it is written.
void GameLauncher::Check()
{
    _savePath[0] = 0;
    _gameCode[0] = 0;
    const FileType* fileType = _fileTypes.GetFileType(GetFileName());
    if (!TileCache::FindFile(_path, _fileRef))
    {
        _refused = true;
        _error = DsText::ErrorGameGone;
        return;
    }
    if (fileType != &NdsFileType::sInstance)
        return;

    {
        const auto file = std::make_unique<File>();
        file->Open(_fileRef, FA_READ);
        if (file->Seek(0xC) == FR_OK && file->ReadExact(_gameCode, 4))
            _gameCode[4] = 0;
        else
            _gameCode[0] = 0;
    }
    if (!Environment::IsDsiMode() && NdsRomHeader::IsDsiOnly(_fileRef))
    {
        _refused = true;
        _error = DsText::ErrorNeedsDsi;
        return;
    }
    _refused = !FindSavePath();
}

/// Picks the save the loader uses. The main save can be left for the loader to name.
/// Another one the loader can't be pointed at turns the launch away: it would open the
/// main save instead.
bool GameLauncher::FindSavePath()
{
    bool headerUnreadable = false;
    if (!NdsRomHeader::UsesCardSave(_fileRef, &headerUnreadable))
    {
        _error = DsText::ErrorReadGame;
        return !headerUnreadable || _saveSlot == 0;
    }

    _error = DsText::ErrorSaveName;
    const auto saveFileName = std::make_unique<char[]>(sizeof(_savePath));
    if (!BuildSaveFileName(GetFileName(), _saveSlot, saveFileName.get(), sizeof(_savePath)))
        return _saveSlot == 0;

    u32 folderLength = GetFileName() - _path;
    if (_appSettingsService.GetAppSettings().saveLocation == SaveLocation::SavesFolder &&
        UseSavesFolder(folderLength, saveFileName.get()))
    {
        return true;
    }

    // The main save next to the game is what the loader picks on its own.
    _savePath[0] = 0;
    if (_saveSlot == 0)
        return true;
    if (folderLength + strlen(saveFileName.get()) + 1 > sizeof(_savePath))
        return false;
    memcpy(_savePath, _path, folderLength);
    strcpy(_savePath + folderLength, saveFileName.get());
    return true;
}

/// "<folder>/saves/<save>", with the folder made and a save next to the game moved in.
/// False when it can't be used, so the save stays next to the game: the steps and the
/// reasons are those of RomBrowserController::SetSavesFolderPath.
bool GameLauncher::UseSavesFolder(u32 folderLength, const char* saveFileName)
{
    if (folderLength + 6 + strlen(saveFileName) + 1 > sizeof(_savePath))
        return false;
    memcpy(_savePath, _path, folderLength);
    strcpy(_savePath + folderLength, "saves");

    const auto info = std::make_unique<FILINFO>();
    FRESULT result = f_mkdir(_savePath);
    if (result == FR_EXIST)
    {
        if (f_stat(_savePath, info.get()) != FR_OK || !(info->fattrib & AM_DIR))
            return false;
    }
    else if (result != FR_OK)
    {
        return false;
    }

    strcat(_savePath, "/");
    strcat(_savePath, saveFileName);
    if (f_stat(_savePath, info.get()) == FR_OK)
        return true;
    const auto oldPath = std::make_unique<char[]>(sizeof(_savePath));
    memcpy(oldPath.get(), _path, folderLength);
    strcpy(oldPath.get() + folderLength, saveFileName);
    if (f_stat(oldPath.get(), info.get()) != FR_OK)
        return true; // a new game: the loader creates the save in the folder
    result = f_rename(oldPath.get(), _savePath);
    return result == FR_OK || result == FR_EXIST;
}

/// Notes the launch in the game data, in the order IGameDataService asks for.
void GameLauncher::Record()
{
    const AppSettings& settings = _appSettingsService.GetAppSettings();
    const FileType* fileType = _fileTypes.GetFileType(GetFileName());
    const char* gameCode = _gameCode[0] ? _gameCode : nullptr;
    pload_setGameLanguage(PLOAD_GAME_LANGUAGE_AUTO);
    pload_setCountPlayTime(settings.launchTracking && _isGame);
    pload_setExitComboKeys(settings.exitComboKeys);
    if (!_isGame)
        return;

    char now[20];
    rtc_datetime_t dateTime;
    rtc_readDateTime(&dateTime);
    // the clock holds BCD values, which %x shows as decimal digits
    mini_snprintf(now, sizeof(now), "20%02x-%02x-%02x %02x:%02x", dateTime.date.year, dateTime.date.month,
        dateTime.date.monthDay, dateTime.time.hour, dateTime.time.minute);

    bool changed = false;
    if (fileType->UsesLoaderSave())
    {
        const GameDataEntry* entry = _gameDataService.GetEntry(GetFileName());
        if (entry)
            pload_setGameLanguage((PicoLoaderGameLanguage)entry->gameLanguage);
        u32 lastSaveSlot = entry ? entry->saveSlot : 0;
        if (_saveSlot != 0 || (_saveSlots & ~1u) || _gameDataService.GetSaveInfo(GetFileName(), 0))
        {
            bool newSave = _saveSlot != 0 && !(_saveSlots & (1 << _saveSlot));
            changed = _gameDataService.RecordSaveLaunch(GetFileName(), _saveSlot, newSave,
                settings.launchTracking ? now : nullptr, gameCode);
        }
        if (lastSaveSlot != _saveSlot)
            changed |= _gameDataService.SetSaveSlot(GetFileName(), _saveSlot, gameCode);
    }
    if (settings.launchTracking)
    {
        _gameDataService.RecordLaunch(GetFileName(), gameCode, _path, now);
        changed = true;
    }
    if (changed)
        _gameDataService.SaveAsync(&_ioTaskQueue);
}

void GameLauncher::Prepare()
{
    if (_isGame)
    {
        _appSettingsService.GetAppSettings().lastUsedFilePath = _path;
        _appSettingsService.Save();
    }

    auto loadParams = pload_getLoadParams();
    loadParams->savePath[0] = 0;
    loadParams->arguments[0] = 0;
    loadParams->argumentsLength = 0;
    const FileType* fileType = _fileTypes.GetFileType(GetFileName());
    if (!fileType->TrySetLaunchParameters(loadParams, _path))
    {
        _refused = true;
        _error = DsText::ErrorReadGame;
        return;
    }
    if (fileType->UsesLoaderSave())
        strcpy(loadParams->savePath, _savePath);
    auto cheats = GetCheatRepository().GetCheatsForGame(_fileRef);
    if (cheats)
    {
        const auto saveCheats = std::make_unique<SaveCheats>();
        bool isLoaded = saveCheats->Load(_path);
        if (_clearCheats)
        {
            saveCheats->Clear(_saveSlot);
            if (isLoaded)
                saveCheats->Save(_path);
        }
        saveCheats->Apply(_saveSlot, cheats.get());
    }
    pload_setCheatData(PicoLoaderCheatDataFactory().CreateCheatData(cheats));
}
