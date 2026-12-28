#pragma once

/// @brief A character of the DS menu font.
struct DsMenuGlyph
{
    u16 character;
    /// @brief The pixels to move to the right for the next character.
    u16 advance;
    /// @brief The pixels, the leftmost one in the highest bit. Capitals start on row 4.
    u16 rows[13];
};

/// @brief The characters of the DS menu font, sorted.
extern const DsMenuGlyph gDsMenuGlyphs[];
extern const u32 gDsMenuGlyphCount;
