#pragma once
#include "fat/ff.h"
#include "fat/FastFileRef.h"
#include "romBrowser/FileType/IFileTypeProvider.h"
#include "services/settings/SaveLocation.h"

/// @brief A game or folder on the card.
struct LibraryEntry
{
    /// @brief Where the path starts in the library's text, and the name in the path.
    u32 pathOffset;
    u16 nameOffset;
    /// @brief The folder it is in, NO_ENTRY for the root of the card.
    u16 folder;
    /// @brief Bit N when save N is there, for games whose save the loader keeps.
    u16 saveSlots;
    bool isFolder;
    bool isHidden;
    /// @brief The date it was last written, the higher the later.
    u32 modified;
    u32 nameHash;
    /// @brief Not set for a list that was read from the index, until the card is scanned.
    FastFileRef fileRef;
    bool hasFileRef;
};

/// @brief Every game on the card, with the folders they are in. Made on the io thread,
///        and not changed after that, except by RemoveSave.
class GameLibrary
{
public:
    static constexpr u16 NO_ENTRY = 0xFFFF;

    GameLibrary() { }
    ~GameLibrary();
    GameLibrary(const GameLibrary&) = delete;
    GameLibrary& operator=(const GameLibrary&) = delete;

    /// @brief Reads all folders of the card.
    /// @param root The root folder with the drive, like "fat:/".
    /// @return \c false when the card can't be read, or there is no memory for the list.
    bool Scan(const char* root, const IFileTypeProvider& fileTypes, SaveLocation saveLocation, bool withHidden);

    /// @brief Reads the list the last scan left on the card, to have something to show
    ///        before the new scan is done.
    bool ReadIndex(const char* root, bool withHidden);
    void WriteIndex(bool withHidden) const;
    /// @brief Whether both hold the same games and folders with the same saves.
    bool IsSameAs(const GameLibrary& other) const;

    /// @brief For a save that was deleted, without another scan.
    void RemoveSave(u32 index, u32 slot) { _entries[index].saveSlots &= ~(1 << slot); }
    u32 GetCount() const { return _count; }
    const LibraryEntry& GetEntry(u32 index) const { return _entries[index]; }
    const char* GetPath(u32 index) const { return _text + _entries[index].pathOffset; }
    const char* GetName(u32 index) const { return GetPath(index) + _entries[index].nameOffset; }
    /// @brief The entry with this path, regardless of case, or NO_ENTRY.
    u32 Find(const char* path) const;
    u32 CountGamesIn(u32 folder) const;

    /// @brief The order of two names, where an accent doesn't matter: é is with e.
    static int CompareNames(const char* a, const char* b);
    /// @brief The first letter of a name in that order, as a small letter without accent.
    static char GetFirstLetter(const char* name);

    static u32 HashName(const char* name, u32 length);

private:
    LibraryEntry* _entries = nullptr;
    u32 _count = 0;
    u32 _capacity = 0;
    char* _text = nullptr;
    u32 _textLength = 0;
    u32 _textCapacity = 0;

    struct ScanJob;

    LibraryEntry* Add(const char* folderPath, const char* name);
    bool ReserveText(u32 length);
    bool ScanFolder(ScanJob& job, u32 folder, const char* path);
    bool ScanSaves(ScanJob& job, u32 firstGame, const char* path);
};
