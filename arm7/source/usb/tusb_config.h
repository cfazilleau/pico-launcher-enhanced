#pragma once

// The settings of TinyUSB: a USB drive and nothing else, on the DSpico. The same as in the
// mass-storage example of https://github.com/LNH-team/dspico-usb-examples.
#define CFG_TUSB_MCU            OPT_MCU_DSPICO
#define TUP_DCD_ENDPOINT_MAX    16
#define CFG_TUSB_OS             OPT_OS_CUSTOM
#define CFG_TUSB_DEBUG          0

#define CFG_TUD_ENABLED         1
#define CFG_TUD_MAX_SPEED       OPT_MODE_DEFAULT_SPEED
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN      __attribute__((aligned(4)))
#define CFG_TUD_ENDPOINT0_SIZE  64

#define CFG_TUD_MSC             1
#define CFG_TUD_MSC_EP_BUFSIZE  8192
