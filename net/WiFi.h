/* ============================================================================
 * WiFi.h - interface to the WiFi / lwIP / web runtime (net/WiFi.c)
 *
 * Declares the functions PicoMite.c (and the MM* net command files) call into
 * after the WiFi/web split. Most shared state is already extern in
 * Hardware_Includes.h; only the extras referenced across this boundary go here.
 * ============================================================================ */
#ifndef WIFI_H
#define WIFI_H

#ifdef PICOMITEWEB

/* lwIP poll pump, called from PicoMite.c (CheckAbort / routinechecks). */
void ProcessWeb(int mode);

/* WiFi association + deferred async-error helpers (set from lwIP/cyw43
   callbacks that stay in PicoMite.c, checked from the main thread). */
void WebConnect(void);
void WebConnectBoot(void);
void web_async_set_error(const char *msg);
void web_async_check_error(void);
int wifi_country_from_string(const char *iso);

/* OPTION WIFI parser — sets the WiFi Option fields then triggers a soft reset.
   Called from core/MM_Misc.c (the OPTION command), defined in net/WiFi.c. */
void setwifi(unsigned char *tp);

#ifdef USBWIFI_HOST
/* The USB Wi-Fi adapter (net/USBWiFi.c): HDMIUSBWIFI's network, and the PC3 build's on a board without the radio chip
   (USBWIFI_DUAL). Looked for again 5 s after the start if it was not ready then (UsbWifiLook, net/WiFi.c). */
void UsbWifiLook(void);
int usbwifi_start(void);
#ifdef USBWIFI_DUAL
void usbwifi_take(uint32_t country); /* at the start: the adapter's state over the radio's pool, radioready 2 */
void usbwifi_look_at(uint64_t at);  /* (the look is made from the USB task: usbwifi_service, not the poll in RAM) */
#define USBWIFI_LOOK_AT(t) usbwifi_look_at(t)
bool usbwifi_looking(void); /* the look is still to come */
#define USBWIFI_LOOKING usbwifi_looking()
#else
extern volatile uint64_t UsbWifiLookAt; // when, by time_us_64(); 0: not to
#define USBWIFI_LOOKING (UsbWifiLookAt != 0)
#define USBWIFI_LOOK_DUE (UsbWifiLookAt && time_us_64() >= UsbWifiLookAt)
#define USBWIFI_LOOK_AT(t) (UsbWifiLookAt = (t))
#endif
#endif

#endif // PICOMITEWEB
#endif // WIFI_H
