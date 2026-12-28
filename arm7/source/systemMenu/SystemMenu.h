#pragma once

/// Starts the console's own menu, together with arm9/source/systemMenu.
void systemMenu_init();
/// @brief Does what the ARM9 asked for. Only on the main thread, since the firmware is on
///        the SPI bus. Doesn't return when the menu starts.
void systemMenu_update();
