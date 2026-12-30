#pragma once

class Canvas;

/// @brief The pictures of the console's own menu, with the numbers they have there.
enum class SystemPicture
{
    Button = 0,                 // 80x32
    LettersTab = 2,             // 17x16
    KanaTab = 3,                // 17x16
    AccentsTab = 4,             // 17x16
    SignsTab = 5,               // 17x16
    DsCard = 16,                // 32x32
    WideTile = 32,              // 192x48
    PictoChat = 34,             // 97x48
    DsButton = 35,              // 24x24
    DownloadPlay = 36,          // 97x48
    Brightness = 37,            // 16x16
    TopBar = 67,                // 256x32
    BottomBar = 68,             // 256x32
    SelectorCorner = 76,        // 16x16
    SettingsIcon = 103,         // 48x48
    StatusBar = 116,            // 256x32
    StatusDivider = 117,        // 8x16
    BatteryLow = 118,           // 16x15
    GbaLowerScreen = 119,       // 15x16
    GbaUpperScreen = 120,       // 15x16
    Battery = 121,              // 16x15
    Preview = 122,              // 256x64
    AutoStart = 126,            // 15x16
    ManualStart = 127           // 15x16
};

/// @brief The pictures, letters and sounds of the console's own menu, read from the firmware of
///        the console the launcher runs on. None of them come with the launcher.
///
///        Only for the version of the menu that the places below are known for. With any
///        other one nothing is loaded, and the launcher draws its own.
class SystemGraphics
{
public:
    enum class Status
    {
        Loaded,
        /// @brief There is no DS menu in the console, as in a DSi or 3DS.
        NoMenu,
        /// @brief The menu is another version, or it was changed.
        OtherVersion,
        Failed
    };

    struct Letter
    {
        /// @brief The pixels to move to the right for the next letter.
        int advance;
        /// @brief How far the first row is above the top of the capitals.
        int above;
        int height;
        /// @brief The pixels, the leftmost one in the highest of 16 bits.
        u16 rows[13];
    };

    /// @brief Asks the ARM7 for them, which takes about 50 ms.
    static void StartLoading();
    /// @brief Waits for the ARM7 and unpacks them.
    static void FinishLoading();
    static void Unload();
    /// @brief The sounds, for SystemSounds, or nullptr. Whoever takes them frees them.
    static u8* TakeSounds();
    static Status GetStatus() { return sStatus; }
    /// @brief The checksum of the graphics that the menu has, to tell its versions apart.
    static u32 GetVersion() { return sVersion; }
    /// @brief The start of the console's firmware, which says what console it is, or nullptr
    ///        when there was no memory to read it.
    static const u8* GetFirmwareHeader() { return sHeaderRead ? sHeader : nullptr; }
    static constexpr u32 FIRMWARE_HEADER_SIZE = 0x40;
    static bool IsLoaded() { return sPictures != nullptr; }

    /// @brief Which of the console's 16 colors the pictures have.
    static void SetColor(u32 color) { sColor = color & 15; }
    /// @brief One of the 16 shades of that color, as
    ///        0xRRGGBB. They go from light to dark: 1 is for text, 8 the color itself.
    static u32 GetColor(int shade);
    /// @param palette One of the 16 palettes, or -1 for the one the picture has.
    /// @param width Leaves out what is further to the right than this.
    static void Draw(Canvas& canvas, int x, int y, SystemPicture picture, int palette = -1, int width = 256);
    /// @param isSmall For the letters of the status bar and the calendar, which are 7 high
    ///        and not 9.
    /// @return \c false when the menu doesn't have this letter.
    static bool FindLetter(u32 character, bool isSmall, Letter& letter);

private:
    static u8* sPictures;
    static u8* sLetters;
    static u8* sSounds;
    static Status sStatus;
    static u32 sVersion;
    static u32 sColor;
    static u8 sHeader[FIRMWARE_HEADER_SIZE];
    static bool sHeaderRead;
};
