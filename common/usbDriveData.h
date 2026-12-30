#pragma once

/// @brief What the two processors share while a PC has the SD card, in main memory. Both use
///        the uncached mirror. The ARM9 fills in the upper part, then only the ARM7 writes.
struct usb_drive_data_t
{
    /// @brief The first block of the file system.
    u32 volumeStart;
    /// @brief The first block of the FAT, and its size. With a size of 0 nothing follows
    ///        the free clusters.
    u32 fatStart;
    u32 fatBlocks;
    /// @brief The entries of the FAT that are in use, with the first two that are no clusters.
    u32 fatEntries;
    bool isFat32;

    vu32 freeClusters;
    /// @brief In blocks of 512 bytes.
    vu32 readBlocks;
    vu32 writtenBlocks;
    /// @brief How often the card failed to read or write.
    vu32 errorCount;
    /// @brief The ARM9 writes its cache back in lines of 32 bytes, so nothing else may be in
    ///        the last one.
    u32 unused[7];
};
