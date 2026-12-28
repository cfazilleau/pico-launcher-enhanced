#include "common.h"
#include <string.h>
#include "core/mini-printf.h"
#include "fat/File.h"
#include "SaveCheats.h"

#define CHEATS_FOLDER   "/_pico/cheats"
#define FILE_ID         0x31435350 // PSC1
#define NOT_SET         0xFFFFFFFF
#define HASH_START      0x811C9DC5

static u32 addToHash(u32 hash, const void* data, u32 length)
{
    // FNV-1a
    for (u32 i = 0; i < length; i++)
        hash = (hash ^ ((const u8*)data)[i]) * 0x01000193;
    return hash;
}

/// False when the name is too long for a file of its own.
static bool getPath(const char* gamePath, char* path, u32 size)
{
    const char* fileName = strrchr(gamePath, '/') + 1;
    if (sizeof(CHEATS_FOLDER) + strlen(fileName) + 5 > size)
        return false;
    mini_snprintf(path, size, "%s/%s.bin", CHEATS_FOLDER, fileName);
    return true;
}

bool SaveCheats::Load(const char* gamePath)
{
    for (Slot& slot : _slots)
        slot = Slot();
    const auto path = std::make_unique<char[]>(256);
    if (!getPath(gamePath, path.get(), 256))
        return true;
    const auto file = std::make_unique<File>();
    FRESULT result = file->Open(path.get(), FA_READ);
    if (result != FR_OK)
        return result == FR_NO_FILE || result == FR_NO_PATH;
    // a file that was cut short counts as none, so that it can be written again
    u32 length = file->GetSize() / 4;
    if (length <= SLOT_COUNT)
        return true;
    const auto data = std::make_unique_for_overwrite<u32[]>(length);
    if (!file->ReadExact(data.get(), length * 4))
        return false;
    if (data[0] != FILE_ID)
        return true;
    u32 position = 1;
    for (Slot& slot : _slots)
    {
        if (position == length)
            break;
        u32 count = data[position++];
        if (count == NOT_SET)
            continue;
        if (count > length - position)
            break;
        slot.hashes = std::make_unique_for_overwrite<u32[]>(count);
        memcpy(slot.hashes.get(), &data[position], count * 4);
        slot.count = count;
        slot.isSet = true;
        position += count;
    }
    return true;
}

bool SaveCheats::Save(const char* gamePath) const
{
    const auto path = std::make_unique<char[]>(256);
    if (!getPath(gamePath, path.get(), 256))
        return false;
    FRESULT result = f_mkdir(CHEATS_FOLDER);
    if (result != FR_OK && result != FR_EXIST)
        return false;

    u32 length = 1 + SLOT_COUNT;
    for (const Slot& slot : _slots)
        length += slot.count;
    const auto data = std::make_unique_for_overwrite<u32[]>(length);
    u32* next = data.get();
    *next++ = FILE_ID;
    for (const Slot& slot : _slots)
    {
        *next++ = slot.isSet ? slot.count : NOT_SET;
        if (slot.count != 0)
            memcpy(next, slot.hashes.get(), slot.count * 4);
        next += slot.count;
    }

    const auto file = std::make_unique<File>();
    u32 written = 0;
    return file->Open(path.get(), FA_WRITE | FA_CREATE_ALWAYS) == FR_OK &&
        file->Write(data.get(), length * 4, written) == FR_OK && written == length * 4 &&
        file->Close() == FR_OK;
}

void SaveCheats::Clear(u32 slot)
{
    _slots[slot] = Slot();
    _slots[slot].isSet = true;
}

void SaveCheats::Store(u32 slot, const CheatEntry* cheats)
{
    Clear(slot);
    u32 count = CollectActive(cheats, HASH_START, nullptr, 0);
    _slots[slot].hashes = std::make_unique_for_overwrite<u32[]>(count);
    _slots[slot].count = CollectActive(cheats, HASH_START, _slots[slot].hashes.get(), 0);
}

void SaveCheats::Apply(u32 slot, const CheatEntry* cheats) const
{
    if (_slots[slot].isSet)
        ApplyTo(_slots[slot], cheats, HASH_START);
}

u32 SaveCheats::Count(u32 slot, const CheatEntry* cheats) const
{
    return CountIn(_slots[slot], cheats, HASH_START);
}

u32 SaveCheats::GetHash(u32 categoryHash, const CheatEntry& entry)
{
    // two categories can have a cheat with the same name
    u32 hash = addToHash(categoryHash, entry.GetName(), strlen(entry.GetName()) + 1);
    u32 length;
    const void* code = entry.GetCheatData(length);
    return addToHash(hash, code, length);
}

/// Without \p hashes it only counts.
u32 SaveCheats::CollectActive(const CheatEntry* category, u32 hash, u32* hashes, u32 count)
{
    u32 entryCount;
    const CheatEntry* entries = category->GetSubEntries(entryCount);
    for (u32 i = 0; i < entryCount; i++)
    {
        if (entries[i].IsCheatCategory())
        {
            count = CollectActive(&entries[i], GetHash(hash, entries[i]), hashes, count);
        }
        else if (entries[i].GetIsCheatActive())
        {
            if (hashes)
                hashes[count] = GetHash(hash, entries[i]);
            count++;
        }
    }
    return count;
}

void SaveCheats::ApplyTo(const Slot& slot, const CheatEntry* category, u32 hash)
{
    u32 entryCount;
    const CheatEntry* entries = category->GetSubEntries(entryCount);
    for (u32 i = 0; i < entryCount; i++)
    {
        // with none on there is no need to go through all the codes
        u32 entryHash = slot.count == 0 ? 0 : GetHash(hash, entries[i]);
        if (entries[i].IsCheatCategory())
            ApplyTo(slot, &entries[i], entryHash);
        else
            entries[i].SetIsCheatActive(Contains(slot, entryHash));
    }
}

u32 SaveCheats::CountIn(const Slot& slot, const CheatEntry* category, u32 hash)
{
    if (slot.isSet && slot.count == 0)
        return 0;
    u32 entryCount, count = 0;
    const CheatEntry* entries = category->GetSubEntries(entryCount);
    for (u32 i = 0; i < entryCount; i++)
    {
        u32 entryHash = slot.isSet ? GetHash(hash, entries[i]) : 0;
        if (entries[i].IsCheatCategory())
            count += CountIn(slot, &entries[i], entryHash);
        else
            count += slot.isSet ? Contains(slot, entryHash) : entries[i].GetIsCheatActive();
    }
    return count;
}

bool SaveCheats::Contains(const Slot& slot, u32 hash)
{
    for (u32 i = 0; i < slot.count; i++)
    {
        if (slot.hashes[i] == hash)
            return true;
    }
    return false;
}
