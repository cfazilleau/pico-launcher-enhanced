#include "common.h"
#include "core/mini-printf.h"
#include "material/MaterialColorSchemeFactory.h"
#include "Theme.h"

Theme::Theme(const TCHAR* folderName, const Rgb<8, 8, 8>& primaryColor, bool darkMode,
    const ThemeColorOverrides& colorOverrides)
    : _folderName(folderName)
{
    MaterialColorSchemeFactory::FromPrimaryColor(primaryColor, darkMode, _materialColorScheme);
    // Every theme type runs through this constructor, so one call covers them all.
    ApplyColorOverrides(colorOverrides);
}

void Theme::ApplyColorOverrides(const ThemeColorOverrides& overrides)
{
    if (overrides.mask == 0)
    {
        return;
    }

    // The fields are listed directly because MaterialColorScheme::GetColor
    // only maps some of the roles.
    Rgb<8, 8, 8>* const fields[ThemeColorOverrides::RoleCount] =
    {
        &_materialColorScheme.primary,
        &_materialColorScheme.onPrimary,
        &_materialColorScheme.secondaryContainer,
        &_materialColorScheme.onSecondaryContainer,
        &_materialColorScheme.tertiary,
        &_materialColorScheme.onTertiary,
        &_materialColorScheme.tertiaryContainer,
        &_materialColorScheme.onTertiaryContainer,
        &_materialColorScheme.surfaceBright,
        &_materialColorScheme.inverseOnSurface,
        &_materialColorScheme.onSurface,
        &_materialColorScheme.onSurfaceVariant,
        &_materialColorScheme.mainIconBg,
        &_materialColorScheme.surfaceContainerHighest,
        &_materialColorScheme.scrim,
        &_materialColorScheme.outline,
    };

    for (int i = 0; i < ThemeColorOverrides::RoleCount; i++)
    {
        if (overrides.Has((ThemeColorOverrides::Role)i))
        {
            *fields[i] = overrides.colors[i];
        }
    }
}

bool Theme::OpenThemeFile(File& file, const TCHAR* subPath) const
{
    TCHAR pathBuffer[128];
    mini_snprintf(pathBuffer, sizeof(pathBuffer), "/_pico/themes/%s/%s", _folderName.GetString(), subPath);
    return file.Open(pathBuffer, FA_OPEN_EXISTING | FA_READ) == FR_OK;
}
