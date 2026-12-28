#pragma once
#include <memory>
#include "systemMenuData.h"

/// @brief Starts the console's own menu without turning it off. Its code is read from the
///        console itself. The BIOS has no way back into it, so this does what the BIOS does
///        when the console is turned on: decrypt and unpack the two parts of the menu's
///        code, and jump to them.
///
///        The format is described in GBATEK, "DS Firmware Header" and "DS Encryption by
///        Gamecode/Idcode (KEY1)".
class SystemMenu
{
public:
    /// @brief What to open. The values are what the menu's own code calls the two apps.
    enum class App { Menu = 0, PictoChat = 2, DownloadPlay = 3 };

    /// @brief Asks the ARM7 for the firmware. It takes about half a second.
    /// @return \c false when there isn't enough memory.
    bool StartReading();
    bool IsRead() const { return _data->readDone; }

    /// @brief Unpacks the menu's code, and has it open an app right away. Only on the io
    ///        thread. When the code isn't the expected one, the menu itself opens.
    /// @return \c false when this console's menu can't be started, such as that of a DSi.
    bool Unpack(App app);

    /// @brief Goes to the menu, after a successful Unpack. Never returns.
    void Start();

private:
    std::unique_ptr<u8[]> _dataBuffer;
    /// @brief _dataBuffer without the cache.
    system_menu_data_t* _data = nullptr;
    std::unique_ptr<u32[]> _key;
    std::unique_ptr<u8[]> _arm9Code;
    std::unique_ptr<u8[]> _arm7Code;
    u32 _arm9Address = 0, _arm9Size = 0;
    u32 _arm7Address = 0, _arm7Size = 0;

    const u8* _in = nullptr;
    u32 _inLeft = 0;
    u32 _block[2];
    u32 _blockPosition = 0;

    u32 ReadHeader(u32 offset) const;
    void Crypt(u32* block, bool encrypt) const;
    void ApplyKeycode(u32* keycode);
    int NextByte();
    u32 UnpackPart(u32 offset, u8* out, u32 outSize);
    void OpenAppDirectly(App app);
};
