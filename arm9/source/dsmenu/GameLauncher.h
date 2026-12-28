#pragma once
#include <memory>
#include "core/task/TaskQueue.h"
#include "fat/FastFileRef.h"
#include "cheats/ICheatRepository.h"
#include "services/settings/IAppSettingsService.h"
#include "services/gamedata/IGameDataService.h"
#include "romBrowser/FileType/IFileTypeProvider.h"
#include "DsMenuText.h"

/// @brief Starts a game by its path: checks that it can go, notes it in the game data,
///        and hands it to Pico Loader. The rules for saves are those of
///        RomBrowserController, which starts games from the folder it is in.
class GameLauncher
{
public:
    GameLauncher(IAppSettingsService& appSettingsService, IGameDataService& gameDataService,
        const IFileTypeProvider& fileTypes, TaskQueueBase& ioTaskQueue)
        : _appSettingsService(appSettingsService), _gameDataService(gameDataService)
        , _fileTypes(fileTypes), _ioTaskQueue(ioTaskQueue) { }

    /// @brief Starts the check, which reads the card. Update says how it went.
    /// @param saveSlots The saves the game has, bit N for save N.
    /// @param isGame Whether it is one of the player's games, to note in the game data.
    /// @param clearCheats Whether to forget the cheats of a deleted save that had this slot.
    void Start(const char* path, u32 saveSlot, u16 saveSlots, bool isGame, bool clearCheats);
    bool IsStarting() const { return _state != State::Idle; }

    /// @brief Goes on with the launch.
    /// @param error Why the game can't start, only set when this returns \c false.
    /// @return \c false when the launch had to stop.
    bool Update(DsText& error);
    /// @brief Whether all is handed to the loader, so the launcher can close.
    bool IsReady() const { return _state == State::Ready; }

    /// @brief The cheats of the card, opened when they are first asked for. Only on the
    ///        io thread.
    const ICheatRepository& GetCheatRepository();

private:
    enum class State { Idle, Checking, Preparing, Ready };

    IAppSettingsService& _appSettingsService;
    IGameDataService& _gameDataService;
    const IFileTypeProvider& _fileTypes;
    TaskQueueBase& _ioTaskQueue;
    std::unique_ptr<ICheatRepository> _cheatRepository;

    State _state = State::Idle;
    char _path[256];
    char _savePath[256];
    char _gameCode[5];
    u32 _saveSlot = 0;
    u16 _saveSlots = 0;
    bool _isGame = false;
    bool _clearCheats = false;
    FastFileRef _fileRef;
    volatile bool _taskDone = false;
    bool _refused = false;
    DsText _error = DsText::ErrorReadGame;

    const char* GetFileName() const;
    void Check();
    bool FindSavePath();
    bool UseSavesFolder(u32 folderLength, const char* saveFileName);
    void Record();
    void Prepare();
};
