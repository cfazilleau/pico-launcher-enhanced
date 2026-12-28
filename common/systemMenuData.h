#pragma once

#define SYSTEM_MENU_FIRMWARE_SIZE   0x40000
/// The KEY1 table in the ARM7 BIOS, which the menu's code is encrypted with.
#define SYSTEM_MENU_KEY_SIZE        0x1048

/// @brief What the two processors share to start the console's own menu, in main memory.
///        Both use the uncached mirror.
struct system_menu_data_t
{
    u8 firmware[SYSTEM_MENU_FIRMWARE_SIZE];
    u32 key[SYSTEM_MENU_KEY_SIZE / 4];
    /// @brief The part of the firmware to read. With an end of 0 it is all of it, and the key.
    u32 readStart;
    u32 readEnd;
    /// @brief Set by the ARM7 when that is read. It leaves this memory alone from then on,
    ///        until it gets the address again.
    vu32 readDone;
    /// @brief Set by the ARM9 when VRAM C and D belong to the ARM7, before it sends the
    ///        address for the second time.
    vu32 shouldStart;
    u32 arm7Address;
    u32 arm7Size;
};
