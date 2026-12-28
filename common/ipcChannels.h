#pragma once

#define IPC_CHANNEL_DSI_SD  16
#define IPC_CHANNEL_DLDI    17
#define IPC_CHANNEL_LOADER  18
#define IPC_CHANNEL_SOUND   19
#define IPC_CHANNEL_RTC     20
#define IPC_CHANNEL_PMIC    21
// The ARM9 sends the address of a system_menu_data_t, shifted right by 5.
#define IPC_CHANNEL_SYSTEM_MENU 22
// The ARM9 sends the address of a usb_drive_data_t, shifted right by 5, to show the SD card
// to a PC, or IPC_USB_STOP. The ARM7 answers with a state each time it changes.
#define IPC_CHANNEL_USB     23

#define IPC_USB_STOP            1

#define IPC_USB_STATE_OFF       0
#define IPC_USB_STATE_WAITING   1
// A PC has the card.
#define IPC_USB_STATE_CONNECTED 2
// The PC had it, and went away in the middle of something.
#define IPC_USB_STATE_GONE      3
#define IPC_USB_STATE_ERROR     4
// The PC is done with it: ejected, or gone with everything written.
#define IPC_USB_STATE_EJECTED   5

// On IPC_CHANNEL_PMIC the ARM9 sends a backlight level (0..3), or this bit
// alone to ask for the state of the console; the ARM7 answers with the state
// bits on the same channel.
#define IPC_PMIC_ASK_STATE          (1 << 7)
// Turns the console off.
#define IPC_PMIC_POWER_OFF          (1 << 6)

// In the answer: the console has backlight levels at all, and its battery is low.
#define IPC_PMIC_STATE_HAS_LEVELS   (1 << 0)
#define IPC_PMIC_STATE_BATTERY_LOW  (1 << 1)
