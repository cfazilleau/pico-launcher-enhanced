#pragma once

/// @brief Sets up what the ARM9 asks for on IPC_CHANNEL_USB.
void usbStorage_init();

/// @brief Does what the ARM9 asked for and tells it when the state changes. Every frame,
///        on the main thread.
void usbStorage_update();

/// @brief Whether a PC can be using the SD card.
bool usbStorage_isActive();

/// @brief Turns the USB port off for good, before something else is started.
void usbStorage_shutDown();
