/* usb_descriptors.c: the USB Wi-Fi adapter's descriptors. One configuration, one CDC-NCM function (TinyUSB's
   TUD_CDC_NCM_DESCRIPTOR), and the vendor requests of usbwifi_protocol.h on endpoint 0.

   VID:PID 1209:0001 is pid.codes' test ID, for development only: a released adapter needs its own. The host driver
   knows the adapter by its NCM function and its answer to USBWIFI_REQ_INFO, not by these. */
#include <string.h>
#include "tusb.h"
#include "pico/unique_id.h"

enum { STRID_LANGID = 0, STRID_MANUFACTURER, STRID_PRODUCT, STRID_SERIAL, STRID_INTERFACE, STRID_MAC };
enum { ITF_NUM_CDC = 0, ITF_NUM_CDC_DATA, ITF_NUM_TOTAL };

#define EPNUM_NET_NOTIF 0x81
#define EPNUM_NET_OUT 0x02
#define EPNUM_NET_IN 0x82

static const tusb_desc_device_t desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC, // (an interface association: the NCM function's two interfaces)
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x1209,
    .idProduct = 0x0001,
    .bcdDevice = 0x0001,
    .iManufacturer = STRID_MANUFACTURER,
    .iProduct = STRID_PRODUCT,
    .iSerialNumber = STRID_SERIAL,
    .bNumConfigurations = 1,
};

const uint8_t *tud_descriptor_device_cb(void)
{
    return (const uint8_t *)&desc_device;
}

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_NCM_DESC_LEN)
static const uint8_t desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0, 250), // (500 mA: the radio's peaks)
    TUD_CDC_NCM_DESCRIPTOR(ITF_NUM_CDC, STRID_INTERFACE, STRID_MAC, EPNUM_NET_NOTIF, 64, EPNUM_NET_OUT, EPNUM_NET_IN,
                           CFG_TUD_NET_ENDPOINT_SIZE, CFG_TUD_NET_MTU),
};

const uint8_t *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return desc_configuration;
}

static const char *const strings[] = {
    [STRID_MANUFACTURER] = "MMBasic",
    [STRID_PRODUCT] = "MMBasic USB Wi-Fi adapter",
    [STRID_INTERFACE] = "Wi-Fi",
};

static uint16_t desc_str[1 + 32];

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    char buf[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    const char *s;
    unsigned n = 0;
    if (index == STRID_LANGID)
    {
        desc_str[1] = 0x0409;
        n = 1;
    }
    else
    {
        if (index == STRID_SERIAL)
        {
            pico_get_unique_board_id_string(buf, sizeof(buf));
            s = buf;
        }
        else if (index == STRID_MAC)
        { // the radio's address, as twelve hex digits: the host's interface takes it as its own
            for (int i = 0; i < 6; i++)
            {
                buf[2 * i] = "0123456789ABCDEF"[tud_network_mac_address[i] >> 4];
                buf[2 * i + 1] = "0123456789ABCDEF"[tud_network_mac_address[i] & 15];
            }
            buf[12] = 0;
            s = buf;
        }
        else if (index < sizeof(strings) / sizeof(strings[0]) && strings[index])
            s = strings[index];
        else
            return NULL;
        for (; s[n] && n < 32; n++)
            desc_str[1 + n] = (uint8_t)s[n];
    }
    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return desc_str;
}
