/***********************************************************************************************************************
pico/cyw43_arch.h for the USBWIFI builds: the network on a USB Wi-Fi adapter (usbwifi/), not a CYW43 on the board.

The PicoMite's network code (net/, misc/LoaderNet.c) was written for pico-sdk's cyw43_arch, and calls about thirty of
its functions. This header, ahead of the SDK's on the include path, gives it the same names, and net/USBWiFi.c does
them on the adapter: the poll, the join, the scan and the link's state. cyw43_state.netif is an ordinary lwIP interface
whose frames go over the USB. What only a chip on the board has (its pins, its PIO, its LED) does nothing here.
***********************************************************************************************************************/
#ifndef USBWIFI_CYW43_ARCH_H
#define USBWIFI_CYW43_ARCH_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "pico/error.h"
#include "pico/time.h"
#include "lwip/netif.h"
#include "lwip/dhcp.h"

#ifndef USBWIFI
#error "usbwifi/host is only for the USBWIFI builds"
#endif

#define CYW43_ITF_STA 0
#define CYW43_ITF_AP 1

#define CYW43_LINK_DOWN 0
#define CYW43_LINK_JOIN 1
#define CYW43_LINK_NOIP 2
#define CYW43_LINK_UP 3
#define CYW43_LINK_FAIL (-1)
#define CYW43_LINK_NONET (-2)
#define CYW43_LINK_BADAUTH (-3)

#define CYW43_AUTH_OPEN 0
#define CYW43_AUTH_WPA_TKIP_PSK 0x00200002
#define CYW43_AUTH_WPA2_AES_PSK 0x00400004
#define CYW43_AUTH_WPA2_MIXED_PSK 0x00400006
#define CYW43_AUTH_WPA3_SAE_AES_PSK 0x01000004
#define CYW43_AUTH_WPA3_WPA2_AES_PSK 0x01400004

#define CYW43_NO_POWERSAVE_MODE 0         // (the adapter keeps its radio awake: these are ignored)
#define CYW43_PERFORMANCE_PM 1
#define CYW43_DEFAULT_PM 2

#define CYW43_WL_GPIO_LED_PIN 0           // (the adapter's own LED shows its link)
#define CYW43_IOCTL_GET_VAR 0x20c         // (cyw43_ioctl: not passed on)
#define CYW43_IOCTL_SET_VAR 0x20f

#define CYW43_COUNTRY(A, B, REV) ((unsigned char)(A) | ((unsigned char)(B) << 8) | ((REV) << 16))
#define CYW43_COUNTRY_WORLDWIDE CYW43_COUNTRY('X', 'X', 0)

typedef struct _cyw43_t
{
    struct netif netif[2];                // [CYW43_ITF_STA] is the adapter's
    struct dhcp dhcp_client;
    int itf_state;                        // bit CYW43_ITF_STA: the station is on (cyw43_arch_enable_sta_mode)
} cyw43_t;
extern cyw43_t cyw43_state;

typedef struct _cyw43_wifi_scan_options_t
{
    uint32_t version;
    uint16_t action;
    uint16_t _;
    uint32_t ssid_len;
    uint8_t ssid[32];
    uint16_t channel_num;
    uint16_t channel_list[1];
} cyw43_wifi_scan_options_t;

typedef struct _cyw43_ev_scan_result_t
{
    uint8_t bssid[6];
    uint8_t ssid_len;
    uint8_t ssid[33];                     // (nul-terminated: net/WiFi.c's scan compares them as strings)
    uint16_t channel;
    uint8_t auth_mode;
    int16_t rssi;
} cyw43_ev_scan_result_t;

int cyw43_arch_init(void);
int cyw43_arch_init_with_country(uint32_t country);
void cyw43_arch_deinit(void);
void cyw43_arch_poll(void);
void cyw43_arch_enable_sta_mode(void);
void cyw43_arch_disable_sta_mode(void);
int cyw43_arch_wifi_connect_timeout_ms(const char *ssid, const char *pw, uint32_t auth, uint32_t timeout);
int cyw43_wifi_pm(cyw43_t *self, uint32_t pm);
int cyw43_wifi_link_status(cyw43_t *self, int itf);
int cyw43_tcpip_link_status(cyw43_t *self, int itf);
int cyw43_wifi_scan(cyw43_t *self, cyw43_wifi_scan_options_t *opts, void *env,
                    int (*result_cb)(void *, const cyw43_ev_scan_result_t *));
bool cyw43_wifi_scan_active(cyw43_t *self);
int cyw43_wifi_leave(cyw43_t *self, int itf);
int cyw43_wifi_get_rssi(cyw43_t *self, int32_t *rssi);
int cyw43_ioctl(cyw43_t *self, uint32_t cmd, size_t len, uint8_t *buf, uint32_t iface);
void cyw43_cb_process_ethernet(void *cb_data, int itf, size_t len, const uint8_t *buf);
static inline void cyw43_arch_gpio_put(unsigned wl_gpio, bool value)
{
    (void)wl_gpio, (void)value;
}
static inline bool cyw43_arch_gpio_get(unsigned wl_gpio)
{
    (void)wl_gpio;
    return false;
}
static inline void cyw43_arch_lwip_begin(void)
{
}
static inline void cyw43_arch_lwip_end(void)
{
}
static inline void cyw43_arch_lwip_check(void)
{
}
static inline void cyw43_set_pio_clkdiv_int_frac8(uint32_t i, uint8_t f)
{
    (void)i, (void)f;
}
static inline uint32_t cyw43_hal_ticks_ms(void)
{
    return to_ms_since_boot(get_absolute_time());
}

/* the adapter: net/USBWiFi.c */
bool usbwifi_here(void);                  // an adapter is plugged in and has answered
const char *usbwifi_version(void);        // its firmware's (MM.INFO, and the start-up)
#endif
