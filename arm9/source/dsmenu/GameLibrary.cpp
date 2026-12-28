#include "common.h"
#include <memory>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "fat/File.h"
#include "fat/Directory.h"
#include "romBrowser/FileType/FileType.h"
#include "romBrowser/SaveFileName.h"
#include "GameLibrary.h"

#define INDEX_PATH          "/_pico/dsmenu.idx"
#define INDEX_MAGIC         0x314D5344 // DSM1
/// Paths longer than the loader takes can't be started, so they are left out.
#define MAX_PATH_LENGTH     255
#define MAX_ENTRIES         20000
#define MAX_DEPTH           8

struct GameLibrary::ScanJob
{
    const IFileTypeProvider* fileTypes;
    SaveLocation saveLocation;
    bool withHidden;
    FILINFO info;
    Directory directory;
    char path[MAX_PATH_LENGTH + 1];
};

struct IndexHeader
{
    u32 magic;
    u32 withHidden;
    u32 count;
    u32 textLength;
};

struct IndexEntry
{
    u32 pathOffset;
    u16 nameOffset;
    u16 folder;
    u16 saveSlots;
    u8 isFolder;
    u8 isHidden;
    u32 modified;
};

GameLibrary::~GameLibrary()
{
    free(_entries);
    free(_text);
}

/// Reads one letter of UTF-8 text as a small letter without its accent. Bytes of other
/// scripts stay as they are, which keeps their order.
static u8 readPlainLetter(const char*& text)
{
    // À to ÿ
    static const char plainLetters[] = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
    u8 letter = *text++;
    if (letter == 0xC3 && ((u8)*text & 0xC0) == 0x80)
        return plainLetters[*text++ & 0x3F];
    if (letter == 0xC5 && ((u8)*text == 0x92 || (u8)*text == 0x93)) // Œ, œ
    {
        text++;
        return 'o';
    }
    return letter >= 'A' && letter <= 'Z' ? letter + ('a' - 'A') : letter;
}

int GameLibrary::CompareNames(const char* a, const char* b)
{
    const char* nextA = a;
    const char* nextB = b;
    while (*nextA && *nextB)
    {
        int difference = readPlainLetter(nextA) - readPlainLetter(nextB);
        if (difference != 0)
            return difference;
    }
    if (*nextA || *nextB)
        return *nextA ? 1 : -1;
    return strcmp(a, b);
}

char GameLibrary::GetFirstLetter(const char* name)
{
    return readPlainLetter(name);
}

/// Regardless of case, for ASCII like FatFs's own name compares here.
u32 GameLibrary::HashName(const char* name, u32 length)
{
    u32 hash = 2166136261u;
    for (u32 i = 0; i < length; i++)
        hash = (hash ^ (u8)tolower(name[i])) * 16777619u;
    return hash;
}

bool GameLibrary::ReserveText(u32 length)
{
    if (_textLength + length <= _textCapacity)
        return true;
    u32 capacity = _textCapacity + 16 * 1024 + length;
    char* text = (char*)realloc(_text, capacity);
    if (!text)
        return false;
    _text = text;
    _textCapacity = capacity;
    return true;
}

LibraryEntry* GameLibrary::Add(const char* folderPath, const char* name)
{
    if (_count == _capacity)
    {
        u32 capacity = _capacity + 256;
        LibraryEntry* entries = (LibraryEntry*)realloc(_entries, capacity * sizeof(LibraryEntry));
        if (!entries)
            return nullptr;
        _entries = entries;
        _capacity = capacity;
    }
    u32 folderLength = strlen(folderPath);
    u32 nameLength = strlen(name);
    bool needsSlash = folderLength != 0 && folderPath[folderLength - 1] != '/';
    if (!ReserveText(folderLength + 1 + nameLength + 1))
        return nullptr;

    LibraryEntry* entry = &_entries[_count++];
    memset((void*)entry, 0, sizeof(LibraryEntry));
    entry->pathOffset = _textLength;
    entry->nameOffset = folderLength + (needsSlash ? 1 : 0);
    char* path = _text + _textLength;
    // may be the text itself, which ReserveText can move: folderPath is a copy
    memcpy(path, folderPath, folderLength);
    if (needsSlash)
        path[folderLength] = '/';
    memcpy(path + entry->nameOffset, name, nameLength + 1);
    _textLength += entry->nameOffset + nameLength + 1;
    return entry;
}

bool GameLibrary::Scan(const char* root, const IFileTypeProvider& fileTypes, SaveLocation saveLocation, bool withHidden)
{
    auto job = std::make_unique<ScanJob>();
    job->fileTypes = &fileTypes;
    job->saveLocation = saveLocation;
    job->withHidden = withHidden;

    if (!ScanFolder(*job, NO_ENTRY, root))
        return false;
    // each folder adds the ones in it at the end, so this reaches all of them
    // without a folder open for every level
    for (u32 i = 0; i < _count; i++)
    {
        if (!_entries[i].isFolder)
            continue;
        strcpy(job->path, GetPath(i));
        u32 depth = 0;
        for (const char* c = job->path; *c; c++)
            depth += *c == '/';
        // a folder that can't be read is shown empty
        if (depth <= MAX_DEPTH && !ScanFolder(*job, i, job->path))
            LOG_ERROR("Couldn't read folder %s\n", GetPath(i));
    }
    return true;
}

bool GameLibrary::ScanFolder(ScanJob& job, u32 folder, const char* path)
{
    if (job.directory.Open(path) != FR_OK)
        return false;

    u32 firstEntry = _count;
    u32 pathLength = strlen(path);
    bool parentHidden = folder != NO_ENTRY && _entries[folder].isHidden;
    bool isRoot = folder == NO_ENTRY;
    bool hasSavesFolder = false;
    bool hasSaves = false;
    bool result = true;
    while (true)
    {
        if (job.directory.Read(&job.info) != FR_OK)
        {
            result = false;
            break;
        }
        const char* name = job.info.fname;
        if (name[0] == 0)
            break;
        bool isFolder = job.info.fattrib & AM_DIR;
        if (isFolder && !strcasecmp(name, "saves"))
        {
            hasSavesFolder = true;
            continue;
        }
        u32 baseLength;
        if (!isFolder && ParseSaveFileName(name, baseLength) >= 0)
        {
            hasSaves = true;
            continue;
        }
        // the launcher itself is not a game to start
        if (isRoot && !strcasecmp(name, "_picoboot.nds"))
            continue;
        // the launcher's own files, and what computers leave on a card
        if (isRoot && isFolder && (!strcasecmp(name, "_pico") || !strcasecmp(name, "System Volume Information")))
            continue;
        if (!isFolder && job.fileTypes->GetFileType(name)->GetClassification() != FileTypeClassification::Game)
            continue;
        // names starting with _ are support files by the convention of the original launcher
        bool isHidden = parentHidden || name[0] == '.' || name[0] == '_' || (job.info.fattrib & AM_HID);
        if (isHidden && !job.withHidden)
            continue;
        if (pathLength + 1 + strlen(name) > MAX_PATH_LENGTH || _count >= MAX_ENTRIES)
        {
            LOG_ERROR("Left out of the list: %s\n", name);
            continue;
        }
        LibraryEntry* entry = Add(path, name);
        if (!entry)
        {
            result = false;
            break;
        }
        entry->folder = folder;
        entry->isFolder = isFolder;
        entry->isHidden = isHidden;
        entry->modified = ((u32)job.info.fdate << 16) | job.info.ftime;
        entry->fileRef = FastFileRef(job.directory.GetFatFsDirectory(), &job.info);
        entry->hasFileRef = true;
        if (!isFolder && job.fileTypes->GetFileType(name)->UsesLoaderSave())
        {
            const char* extension = strrchr(name, '.');
            entry->nameHash = HashName(name, extension ? extension - name : strlen(name));
        }
    }
    job.directory.Close();
    if (!result || firstEntry == _count)
        return result;

    if (hasSaves)
        ScanSaves(job, firstEntry, path);
    if (hasSavesFolder && job.saveLocation == SaveLocation::SavesFolder)
    {
        // path may be job.path, or the root
        u32 length = strlen(path);
        if (length + 1 + 5 <= MAX_PATH_LENGTH)
        {
            memmove(job.path, path, length + 1);
            if (job.path[length - 1] != '/')
                strcat(job.path, "/");
            strcat(job.path, "saves");
            ScanSaves(job, firstEntry, job.path);
        }
    }
    return true;
}

/// Notes the saves in a folder on the games from firstGame on, which are all in one folder.
bool GameLibrary::ScanSaves(ScanJob& job, u32 firstGame, const char* path)
{
    if (job.directory.Open(path) != FR_OK)
        return false;
    bool result = true;
    while (true)
    {
        if (job.directory.Read(&job.info) != FR_OK)
        {
            result = false;
            break;
        }
        const char* name = job.info.fname;
        if (name[0] == 0)
            break;
        u32 baseLength;
        int slot;
        if ((job.info.fattrib & AM_DIR) || (slot = ParseSaveFileName(name, baseLength)) < 0)
            continue;
        u32 hash = HashName(name, baseLength);
        for (u32 i = firstGame; i < _count; i++)
        {
            LibraryEntry& game = _entries[i];
            if (game.nameHash == hash && !strncasecmp(GetName(i), name, baseLength) && GetName(i)[baseLength] == '.')
                game.saveSlots |= 1 << slot;
        }
    }
    job.directory.Close();
    return result;
}

bool GameLibrary::ReadIndex(const char* root, bool withHidden)
{
    const auto file = std::make_unique<File>();
    IndexHeader header;
    if (file->Open(INDEX_PATH, FA_READ | FA_OPEN_EXISTING) != FR_OK ||
        !file->ReadExact(&header, sizeof(header)) ||
        header.magic != INDEX_MAGIC || header.withHidden != withHidden ||
        header.count > MAX_ENTRIES ||
        header.textLength > header.count * (MAX_PATH_LENGTH + 1) ||
        file->GetSize() != sizeof(header) + header.count * sizeof(IndexEntry) + header.textLength)
    {
        return false;
    }

    std::unique_ptr<u8[]> indexEntries(new(cache_align) u8[header.count * sizeof(IndexEntry) + 32]);
    _entries = (LibraryEntry*)calloc(header.count + 1, sizeof(LibraryEntry));
    _text = (char*)malloc(header.textLength + 1);
    if (!indexEntries || !_entries || !_text ||
        !file->ReadExact(indexEntries.get(), header.count * sizeof(IndexEntry)) ||
        !file->ReadExact(_text, header.textLength))
    {
        return false;
    }
    _text[header.textLength] = 0;
    _textLength = header.textLength;

    u32 rootLength = strlen(root);
    const IndexEntry* source = (const IndexEntry*)indexEntries.get();
    for (u32 i = 0; i < header.count; i++, source++)
    {
        // a damaged index must not lead outside the text, nor to a card in another drive
        if (source->pathOffset >= header.textLength ||
            strlen(_text + source->pathOffset) > MAX_PATH_LENGTH ||
            source->nameOffset > strlen(_text + source->pathOffset) ||
            strncmp(_text + source->pathOffset, root, rootLength) != 0 ||
            (source->folder != NO_ENTRY && source->folder >= i))
        {
            return false;
        }
        LibraryEntry& entry = _entries[i];
        entry.pathOffset = source->pathOffset;
        entry.nameOffset = source->nameOffset;
        entry.folder = source->folder;
        entry.saveSlots = source->saveSlots;
        entry.isFolder = source->isFolder;
        entry.isHidden = source->isHidden;
        entry.modified = source->modified;
        _count = i + 1;
    }
    return true;
}

void GameLibrary::WriteIndex(bool withHidden) const
{
    std::unique_ptr<u8[]> data(new(cache_align) u8[_count * sizeof(IndexEntry) + 32]);
    if (!data)
        return;
    IndexEntry* entries = (IndexEntry*)data.get();
    for (u32 i = 0; i < _count; i++)
    {
        const LibraryEntry& entry = _entries[i];
        entries[i] = { entry.pathOffset, entry.nameOffset, entry.folder, entry.saveSlots,
            entry.isFolder, entry.isHidden, entry.modified };
    }
    const auto file = std::make_unique<File>();
    IndexHeader header = { INDEX_MAGIC, withHidden, _count, _textLength };
    u32 written;
    if (file->Open(INDEX_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
    {
        LOG_ERROR("Couldn't write %s\n", INDEX_PATH);
        return;
    }
    // a file cut short by an error has the wrong size, and is not read then
    file->Write(&header, sizeof(header), written);
    file->Write(entries, _count * sizeof(IndexEntry), written);
    file->Write(_text, _textLength, written);
}

bool GameLibrary::IsSameAs(const GameLibrary& other) const
{
    if (_count != other._count || _textLength != other._textLength || memcmp(_text, other._text, _textLength) != 0)
        return false;
    for (u32 i = 0; i < _count; i++)
    {
        if (_entries[i].saveSlots != other._entries[i].saveSlots ||
            _entries[i].isFolder != other._entries[i].isFolder ||
            _entries[i].isHidden != other._entries[i].isHidden ||
            _entries[i].modified != other._entries[i].modified)
        {
            return false;
        }
    }
    return true;
}

u32 GameLibrary::Find(const char* path) const
{
    for (u32 i = 0; i < _count; i++)
    {
        if (!strcasecmp(GetPath(i), path))
            return i;
    }
    return NO_ENTRY;
}

u32 GameLibrary::CountGamesIn(u32 folder) const
{
    u32 count = 0;
    for (u32 i = 0; i < _count; i++)
        count += !_entries[i].isFolder && _entries[i].folder == folder;
    return count;
}
