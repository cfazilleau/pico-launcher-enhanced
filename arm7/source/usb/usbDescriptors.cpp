#include "common.h"
#include <string.h>
#include "tusb.h"

// How the DSpico introduces itself to a PC. The numbers are the ones of the mass-storage
// example of https://github.com/LNH-team/dspico-usb-examples.

enum { STRING_LANGUAGE, STRING_MANUFACTURER, STRING_PRODUCT, STRING_SERIAL, STRING_INTERFACE, STRING_COUNT };

static const tusb_desc_device_t sDevice =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0110,
    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = 0xCafe,
    .idProduct          = 0x4002,
    .bcdDevice          = 0x0100,
    .iManufacturer      = STRING_MANUFACTURER,
    .iProduct           = STRING_PRODUCT,
    .iSerialNumber      = STRING_SERIAL,
    .bNumConfigurations = 1
};

static const u8 sConfiguration[] =
{
    // number, interfaces, string, length, attributes, milliamperes
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN, 0x00, 100),
    // interface, string, endpoint out, endpoint in, endpoint size
    TUD_MSC_DESCRIPTOR(0, STRING_INTERFACE, 0x01, 0x81, 64)
};

static const char* const sStrings[STRING_COUNT] = { nullptr, "LNH", "DSpico", "0123456789ABCDEF", "DSpico MSC" };

uint8_t const* tud_descriptor_device_cb()
{
    return (const u8*)&sDevice;
}

uint8_t const* tud_descriptor_configuration_cb(uint8_t index)
{
    return sConfiguration;
}

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t language)
{
    static u16 sDescriptor[32];
    if (index >= STRING_COUNT)
        return nullptr;
    u32 length = 1;
    if (index == STRING_LANGUAGE)
    {
        sDescriptor[1] = 0x0409; // English
    }
    else
    {
        length = strlen(sStrings[index]);
        for (u32 i = 0; i < length; i++)
            sDescriptor[1 + i] = sStrings[index][i];
    }
    sDescriptor[0] = (TUSB_DESC_STRING << 8) | (2 * length + 2);
    return sDescriptor;
}
