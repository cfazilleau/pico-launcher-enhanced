#pragma once
#include "common.h"
#include "core/math/Rgb.h"

/// @brief Per-color overrides from the optional "colors" block of theme.json.
///
/// Every color role is derived from a single primaryColor seed, so the accent and
/// the background always share a hue, and Material darkens saturated hues in light
/// mode. A theme whose art needs something else can pin individual roles here.
/// The overrides are applied after the seed is derived, so a role left out keeps
/// its derived value and a theme.json without the block looks exactly as before.
struct ThemeColorOverrides
{
    // Same order as the fields of MaterialColorScheme.
    enum Role
    {
        Primary,
        OnPrimary,
        SecondaryContainer,
        OnSecondaryContainer,
        Tertiary,
        OnTertiary,
        TertiaryContainer,
        OnTertiaryContainer,
        SurfaceBright,
        InverseOnSurface,
        OnSurface,
        OnSurfaceVariant,
        MainIconBg,
        SurfaceContainerHighest,
        Scrim,
        Outline,
        RoleCount
    };

    Rgb<8, 8, 8> colors[RoleCount];
    u32 mask;

    constexpr ThemeColorOverrides()
        : colors(), mask(0) { }

    constexpr bool Has(Role role) const
    {
        return (mask & (1u << role)) != 0;
    }

    void Set(Role role, const Rgb<8, 8, 8>& color)
    {
        colors[role] = color;
        mask |= 1u << role;
    }
};
