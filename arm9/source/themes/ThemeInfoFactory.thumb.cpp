#include "common.h"
#include "common.h"
#include <memory>
#include "fat/File.h"
#include "json/ArduinoJson.h"
#include "core/mini-printf.h"
#include "core/math/Rgb.h"
#include "ThemeInfoFactory.h"

#pragma GCC optimize("Os")

// The optional "colors" block adds up to sixteen members and their strings.
#define JSON_RESERVED_SIZE  4096

#define KEY_TYPE            "type"
#define KEY_NAME            "name"
#define KEY_DESCRIPTION     "description"
#define KEY_AUTHOR          "author"
#define KEY_PRIMARY_COLOR   "primaryColor"
#define KEY_COLOR_R         "r"
#define KEY_COLOR_G         "g"
#define KEY_COLOR_B         "b"
#define KEY_DARK_THEME      "darkTheme"
#define KEY_COLORS          "colors"

static bool tryParseThemeType(const char* themeTypeString, ThemeType& themeType)
{
    if (!themeTypeString)
        return false;

    if (!strcasecmp(themeTypeString, "Material"))
        themeType = ThemeType::Material;
    else if (!strcasecmp(themeTypeString, "Custom"))
        themeType = ThemeType::Custom;
    else if (!strcasecmp(themeTypeString, "DsBios"))
        themeType = ThemeType::DsBios;
    else
        return false;

    return true;
}

// Same order as ThemeColorOverrides::Role.
static const char* const sColorRoleNames[ThemeColorOverrides::RoleCount] =
{
    "primary",
    "onPrimary",
    "secondaryContainer",
    "onSecondaryContainer",
    "tertiary",
    "onTertiary",
    "tertiaryContainer",
    "onTertiaryContainer",
    "surfaceBright",
    "inverseOnSurface",
    "onSurface",
    "onSurfaceVariant",
    "mainIconBg",
    "surfaceContainerHighest",
    "scrim",
    "outline",
};

static bool parseHexDigit(char c, u32& value)
{
    if (c >= '0' && c <= '9')
        value = c - '0';
    else if (c >= 'a' && c <= 'f')
        value = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F')
        value = c - 'A' + 10;
    else
        return false;

    return true;
}

// Accepts "#RRGGBB" or "RRGGBB". Anything else is rejected rather than guessed
// at, so a typo leaves the role on its derived color instead of turning it black.
static bool parseHexColor(const char* text, Rgb<8, 8, 8>& color)
{
    if (!text)
        return false;

    if (*text == '#')
        text++;

    u32 digits[6];
    for (int i = 0; i < 6; i++)
    {
        // a shorter string stops here at its terminating zero
        if (!parseHexDigit(text[i], digits[i]))
            return false;
    }

    if (text[6] != 0)
        return false;

    color = Rgb<8, 8, 8>(
        (digits[0] << 4) | digits[1],
        (digits[2] << 4) | digits[3],
        (digits[4] << 4) | digits[5]);
    return true;
}

static ThemeColorOverrides parseColorOverrides(const JsonObjectConst& json)
{
    ThemeColorOverrides overrides;
    if (json.isNull())
        return overrides;

    for (int i = 0; i < ThemeColorOverrides::RoleCount; i++)
    {
        Rgb<8, 8, 8> color;
        if (parseHexColor(json[sColorRoleNames[i]].as<const char*>(), color))
            overrides.Set((ThemeColorOverrides::Role)i, color);
    }

    return overrides;
}

static Rgb<8, 8, 8> parseColor(const JsonObjectConst& json, const Rgb<8, 8, 8>& defaultColor)
{
    if (json.isNull())
    {
        return defaultColor;
    }

    return Rgb<8, 8, 8>(
        json[KEY_COLOR_R] | 0,
        json[KEY_COLOR_G] | 0,
        json[KEY_COLOR_B] | 0
    );
}

static std::unique_ptr<ThemeInfo> fromJson(const TCHAR* folderName, const JsonDocument& json)
{
    ThemeType themeType;
    if (!tryParseThemeType(json[KEY_TYPE].as<const char*>(), themeType))
    {
        themeType = ThemeType::Custom;
    }
    return std::make_unique<ThemeInfo>(
        folderName,
        themeType,
        json[KEY_NAME] | "",
        json[KEY_DESCRIPTION] | "",
        json[KEY_AUTHOR] | "",
        parseColor(json[KEY_PRIMARY_COLOR], Rgb<8, 8, 8>(0xFF, 0xFF, 0xFF)),
        json[KEY_DARK_THEME] | false,
        parseColorOverrides(json[KEY_COLORS])
    );
}

std::unique_ptr<ThemeInfo> ThemeInfoFactory::CreateFromThemeFolder(const TCHAR* folderName) const
{
    TCHAR pathBuffer[128];
    mini_snprintf(pathBuffer, sizeof(pathBuffer), "/_pico/themes/%s/theme.json", folderName);

    const auto file = std::make_unique<File>();
    if (file->Open(pathBuffer, FA_READ | FA_OPEN_EXISTING) != FR_OK)
    {
        return nullptr;
    }

    u32 fileSize = file->GetSize();
    if (fileSize == 0)
    {
        return nullptr;
    }

    std::unique_ptr<u8[]> fileData(new(cache_align) u8[fileSize]);
    u8* fileDataPtr = fileData.get();

    u32 bytesRead = 0;
    if (file->Read(fileDataPtr, fileSize, bytesRead) != FR_OK)
    {
        return nullptr;
    }

    DynamicJsonDocument json(JSON_RESERVED_SIZE);
    if (deserializeJson(json, fileDataPtr, fileSize) != DeserializationError::Ok)
    {
        return nullptr;
    }

    return fromJson(folderName, json);
}
