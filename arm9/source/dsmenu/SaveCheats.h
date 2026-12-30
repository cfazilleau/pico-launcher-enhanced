#pragma once
#include <memory>
#include "cheats/CheatEntry.h"
#include "services/gamedata/IGameDataService.h"

/// @brief The cheats that are on for each save of a game. The cheat file has room for one
///        choice per game, so this is kept next to it, in /_pico/cheats/<file name>.bin.
///        Only on the io thread.
class SaveCheats
{
public:
    static constexpr u32 SLOT_COUNT = IGameDataService::kMaxSaveSlot + 1;

    /// @brief Reads the choices for a game. A save without one uses the cheat file's.
    /// @return \c false when they are there but can't be read.
    bool Load(const char* gamePath);
    bool Save(const char* gamePath) const;

    /// @brief Turns all cheats off for a save, for a new one.
    void Clear(u32 slot);
    /// @brief Takes over which of the cheats are on.
    void Store(u32 slot, const CheatEntry* cheats);
    /// @brief Turns on the cheats of the save, and the others off.
    void Apply(u32 slot, const CheatEntry* cheats) const;
    /// @brief How many of the cheats are on for the save. Needs them as the cheat file has them.
    u32 Count(u32 slot, const CheatEntry* cheats) const;

private:
    struct Slot
    {
        bool isSet = false;
        u32 count = 0;
        /// @brief Cheats go by a hash of their name and code, so that the choice outlives
        ///        an update of the cheat file.
        std::unique_ptr<u32[]> hashes;
    };

    Slot _slots[SLOT_COUNT];

    static u32 GetHash(u32 categoryHash, const CheatEntry& entry);
    static u32 CollectActive(const CheatEntry* category, u32 hash, u32* hashes, u32 count);
    static void ApplyTo(const Slot& slot, const CheatEntry* category, u32 hash);
    static u32 CountIn(const Slot& slot, const CheatEntry* category, u32 hash);
    static bool Contains(const Slot& slot, u32 hash);
};
