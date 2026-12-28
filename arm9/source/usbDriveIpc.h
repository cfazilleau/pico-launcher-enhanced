#pragma once
#include "ipcChannels.h"

/// @brief Whether the card is a DSpico, the only one with a USB port that a program can use.
bool usbDrive_isSupported();

/// @brief Shows the SD card to a PC as a USB drive. Nothing may be read from the card or
///        written to it from here on, until the state is IPC_USB_STATE_OFF.
void usbDrive_start();

/// @brief Takes the card away from the PC. The state says when that is done. What the PC
///        has changed isn't known to the file system here, so then only a restart is safe.
void usbDrive_stop();

/// @brief One of IPC_USB_STATE_*.
u32 usbDrive_getState();
