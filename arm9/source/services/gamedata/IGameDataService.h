#pragma once
#include "GameDataEntry.h"

class TaskQueueBase;

class IGameDataService
{
public:
    virtual ~IGameDataService() = 0;

    /// @brief Returns the entry for the given rom file, or nullptr when none
    ///        exists. An entry belongs to ONE file and is resolved by file name
    ///        only - deliberately: the browser filter walks a raw directory
    ///        listing and has no game codes to offer, so any lookup that could
    ///        also match by code would answer differently there than here and
    ///        the two views would disagree (that was issue #7). Read-only, and
    ///        never allocates: the empty-folder probe calls this from the IO
    ///        thread. The pointer is only valid until the next mutation
    ///        (compare GetVersion to detect those).
    virtual const GameDataEntry* GetEntry(const char* fileName) const = 0;

    /// @brief Marks resolve the entry by file name, so they follow the file and
    ///        never leak onto another copy of the same game. \p gameCode is
    ///        stored on the entry as metadata only and is NEVER used to find
    ///        it. When fullPath is given it is stored too, so lists that
    ///        navigate to a game (favorites, recents) work for games that were
    ///        marked but never launched.
    virtual void ToggleFavorite(const char* fileName, const char* gameCode = nullptr,
        const char* fullPath = nullptr) = 0;
    virtual void ToggleCompleted(const char* fileName, const char* gameCode = nullptr,
        const char* fullPath = nullptr) = 0;

    /// @brief Stores fullPath on an EXISTING flagged entry that has none yet,
    ///        so favorites/completed marks made before path recording become
    ///        navigable from the panels. Only touches entries with favorite
    ///        or completed set and an empty path. Returns true when it wrote
    ///        (the caller should then save).
    virtual bool BackfillPath(const char* fileName, const char* fullPath) = 0;

    /// @brief Whether any favorite/completed entry still lacks a path. Cheap
    ///        gate so the per-folder backfill scan is skipped once every mark
    ///        is navigable (the steady state on a large library).
    virtual bool HasUnpathedFlaggedEntry() const = 0;
    virtual void RecordLaunch(const char* fileName, const char* gameCode,
        const char* fullPath, const char* lastPlayedDateTime) = 0;

    /// @brief Stores the save slot picked for the given rom file, by file name
    ///        like the marks. Slot 0 is the regular save, so picking it for a
    ///        game without an entry creates none, and an entry left holding only
    ///        defaults is pruned on the next write as usual. Slots above
    ///        kMaxSaveSlot are ignored, and so are file names too long to
    ///        store. Returns true when it wrote (the caller should then save).
    virtual bool SetSaveSlot(const char* fileName, u32 saveSlot, const char* gameCode = nullptr) = 0;

    /// @brief The name, last start and marks of one of the game's saves, or nullptr when
    ///        none of its saves has any. Valid until the next mutation.
    virtual const GameSaveInfo* GetSaveInfo(const char* fileName, u32 saveSlot) const = 0;

    /// @brief Names one of the game's saves, or takes its name away with "". It is only
    ///        shown, the file keeps its own. The caller should then save.
    /// @param name At most GameSaveInfo::kMaxNameBytes long.
    virtual void SetSaveName(const char* fileName, u32 saveSlot, const char* name) = 0;

    /// @brief The marks of one save. Those of slot 0 are the game's, as ToggleFavorite and
    ///        ToggleCompleted set them. The caller should then save.
    virtual void ToggleSaveFavorite(const char* fileName, u32 saveSlot, const char* gameCode = nullptr) = 0;
    virtual void ToggleSaveCompleted(const char* fileName, u32 saveSlot, const char* gameCode = nullptr) = 0;

    /// @brief Forgets the name, date and marks of a deleted save. The marks of slot 0 stay,
    ///        since they are the game's. The caller should then save.
    virtual void ClearSaveInfo(const char* fileName, u32 saveSlot) = 0;

    /// @brief Notes the save a game is starting on. Call it before SetSaveSlot and
    ///        RecordLaunch: the first time a game's saves get dates, the save of the
    ///        last launch takes the game's lastPlayed. A new save drops the name and
    ///        date of the deleted save that had its slot. \p lastPlayedDateTime is
    ///        nullptr when launches are not tracked, and then no date is written.
    ///        Returns true when it wrote (the caller should then save).
    virtual bool RecordSaveLaunch(const char* fileName, u32 saveSlot, bool newSave,
        const char* lastPlayedDateTime, const char* gameCode = nullptr) = 0;

    /// @brief Stores the language picked for the given rom file, by file name like
    ///        the save slot. PLOAD_GAME_LANGUAGE_AUTO, the console's, creates no
    ///        entry. Returns true when it wrote (the caller should then save).
    virtual bool SetGameLanguage(const char* fileName, PicoLoaderGameLanguage gameLanguage,
        const char* gameCode = nullptr) = 0;

    /// @brief Drops the entry for a deleted rom file. By file name, matching how
    ///        marks are stored.
    virtual void RemoveEntry(const char* fileName) = 0;

    /// @brief Moves the entry of a renamed or moved rom file along with it, with
    ///        all its marks, times and saves. An entry left over from another file
    ///        with the new name is dropped.
    /// @param newPath The full path the file has now.
    /// @return True when it wrote (the caller should then save).
    virtual bool RenameEntry(const char* fileName, const char* newFileName, const char* newPath) = 0;

    /// @brief Changes the start of the stored paths, for a renamed or moved folder.
    /// @param oldFolder The path the folder had, without a slash at the end.
    /// @return True when it wrote (the caller should then save).
    virtual bool RenameFolder(const char* oldFolder, const char* newFolder) = 0;

    /// @brief Closes the session opened by the last RecordLaunch and credits its
    ///        game with \p playSeconds, which is 0 after a power-off.
    /// @return True when there was a session to close (the caller should save).
    virtual bool CloseOpenSession(u32 playSeconds) = 0;

    /// @brief Unordered access to all entries, for building derived lists
    ///        (e.g. recents). Indices are only valid until the next mutation.
    virtual u32 GetEntryCount() const = 0;
    virtual const GameDataEntry& GetEntryByIndex(u32 index) const = 0;

    /// @brief Incremented on every mutation; cheap to poll for UI refresh.
    virtual u32 GetVersion() const = 0;

    /// @brief Serializes on the calling thread (so concurrent mutations can't
    ///        invalidate the data being written) and enqueues the SD write on
    ///        the given task queue. Refuses to write when the data file existed
    ///        at boot but could not be loaded, since a full overwrite would
    ///        then destroy data this run never saw. While an earlier save is
    ///        still being written this one waits for SavePendingAsync: two
    ///        copies of a large file do not fit in memory.
    virtual void SaveAsync(TaskQueueBase* ioTaskQueue) = 0;

    /// @brief Starts the save SaveAsync left waiting, once the one before it is
    ///        written. Called every frame, and before the launcher exits.
    virtual void SavePendingAsync(TaskQueueBase* ioTaskQueue) = 0;

    /// @brief Reads the file again, after something else had the card. Not while a save is
    ///        being written.
    virtual void Reload() = 0;

    /// @brief The highest save slot. One digit after .sav, so the save names
    ///        stay .sav1 to .sav9.
    static constexpr u32 kMaxSaveSlot = 9;
};

inline IGameDataService::~IGameDataService() { }
