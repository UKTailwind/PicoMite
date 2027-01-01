/* ============================================================================
 * WiFi.c - WiFi / lwIP / web runtime, split out of PicoMite.c
 *
 * Compiled only for WEB variants (WEB_SOURCES). Holds ProcessWeb (the lwIP
 * poll pump, called from PicoMite.c's CheckAbort/routinechecks), WebConnect,
 * the deferred async-error helpers and the TLS/NTP time handling. The lwIP/
 * cyw43 callbacks and WiFi init glue stay in PicoMite.c. Interface in net/WiFi.h.
 * ============================================================================ */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "WiFi.h"
#if defined(PICOMITEHDMIBTH)
#include "BTAudio.h" // bt_audio_streaming(), for the heartbeat
#endif
#ifdef PICOMITEWEB
#include "lwipopts.h"
#include "pico/cyw43_arch.h"
#include "pico/cyw43_driver.h"
#include "lwip/pbuf.h"
#include "lwip/tcp.h"
#include "lwip/dns.h"
#include "lwip/udp.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tcp.h"
#ifdef PICOMITEWEB_TLS
#include "lwip/altcp_tls.h"
#include "mbedtls/platform_time.h"
#include "mbedtls/ssl.h"
#endif

    /* Deferred error for lwIP/cyw43 callbacks. See Hardware_Includes.h. */
    static volatile bool web_async_error_set = false;
    static char web_async_error_msg[STRINGSIZE];

    void web_async_set_error(const char *msg)
    {
        if (web_async_error_set)
            return; /* first error wins */
        strncpy(web_async_error_msg, msg, sizeof(web_async_error_msg) - 1);
        web_async_error_msg[sizeof(web_async_error_msg) - 1] = 0;
        web_async_error_set = true;
    }

    void web_async_check_error(void)
    {
        if (!web_async_error_set)
            return;
        web_async_error_set = false;
        /* Copy locally — error() longjmps and the buffer could be overwritten
           by a re-entered callback if it weren't cleared above first. */
        char msg[STRINGSIZE];
        strncpy(msg, web_async_error_msg, sizeof(msg) - 1);
        msg[sizeof(msg) - 1] = 0;
        error(msg);
    }

#ifdef PICOMITEWEB_TLS
    /* TimeOffsetToUptime (int64_t, declared in MM_Misc.h) is set by WEB NTP
       to the offset in seconds such that:
           unix_time_seconds = TimeOffsetToUptime + (time_us_64() - TimeSubSecondUs) / 1000000
       When zero (no NTP run), the formula reduces to uptime in seconds —
       usable for TLS session freshness but NOT for X.509 cert validity
       (every cert will look like it expired in 1970). For CA-verified TLS,
       run WEB NTP first. */

    /* Seconds-since-epoch — installed as mbedtls_time via
       MBEDTLS_PLATFORM_TIME_MACRO in mbedtls_config.h. Signature uses
       long long to match MBEDTLS_PLATFORM_TIME_TYPE_MACRO. */
    long long picomite_mbedtls_time(long long *tp)
    {
        long long t = (long long)TimeOffsetToUptime + (long long)((time_us_64() - TimeSubSecondUs) / 1000000);
        if (tp)
            *tp = t;
        return t;
    }

    /* Milliseconds — used by mbedtls SSL session freshness checks. */
    mbedtls_ms_time_t mbedtls_ms_time(void)
    {
        if (TimeOffsetToUptime != 0)
            return (mbedtls_ms_time_t)((int64_t)TimeOffsetToUptime * 1000 + (int64_t)((time_us_64() - TimeSubSecondUs) / 1000));
        return (mbedtls_ms_time_t)(time_us_64() / 1000);
    }

    /* Shared client TLS config — created lazily on first WEB OPEN TLS CLIENT.
       Public so MMTCPclient.c can hand it to altcp_tls_new(). lwIP's
       altcp_tls_create_config_client_common allocates its own entropy/DRBG
       context (altcp_tls_entropy_rng) on first call, so we don't need to
       provide one. mbedtls allocations are routed through lwIP's heap
       (MEM_SIZE in lwipopts.h, sized to fit a TLS session). */
    struct altcp_tls_config *picomite_tls_client_config = NULL;
    static bool picomite_tls_verify_required = false;

    void picomite_tls_init(void)
    {
        /* Retained for ABI compatibility / future hooks. */
    }

    /* Lazily create the shared client TLS config.
       Returns NULL on failure — caller must error() from main-thread context.
       If WEB TLS CA hasn't been run, the config has NO peer-certificate
       verification: handshake is encrypted but unauthenticated (MITM possible).
       After WEB TLS CA loads a bundle, the config requires verification. */
    struct altcp_tls_config *picomite_tls_get_client_config(void)
    {
#ifdef USBWIFI_HOST
        {
            extern bool usbwifi_tls_config_lost(struct altcp_tls_config *conf);
            if (usbwifi_tls_config_lost(picomite_tls_client_config)) // (net/USBWiFi.c: its certificates were on the adapter)
                error("Run WEB TLS CA again: the Wi-Fi adapter has started again");
        }
#endif
        if (picomite_tls_client_config == NULL)
        {
            if (picomite_tls_verify_required) // (its CA bundle went with the heap: picomite_tls_heap_wipe)
                error("Run WEB TLS CA again: RUN, NEW and LOAD clear it");
            picomite_tls_client_config = altcp_tls_create_config_client(NULL, 0);
        }
        return picomite_tls_client_config;
    }

    /* Replace the active client TLS config with one that verifies peer certs
       against the supplied PEM/DER CA bundle. ca_buf must be valid PEM
       (null-terminated, ca_len includes the terminator) or DER (binary).
       Returns 0 on success, non-zero on parse/setup failure. */
    int picomite_tls_set_ca(const unsigned char *ca_buf, size_t ca_len)
    {
        struct altcp_tls_config *new_cfg = altcp_tls_create_config_client(ca_buf, ca_len);
        if (new_cfg == NULL)
            return -1;
        /* Force REQUIRED — the lwIP default authmode is OPTIONAL which
           silently continues on verify failure. struct altcp_tls_config is
           private to altcp_tls_mbedtls.c; we rely on its first field being
           mbedtls_ssl_config (stable across lwIP versions) and cast through
           the struct pointer. If pico-sdk ever reorders that struct this
           will quietly mis-behave — first-field is the only available door. */
        mbedtls_ssl_conf_authmode((mbedtls_ssl_config *)new_cfg, MBEDTLS_SSL_VERIFY_REQUIRED);
        if (picomite_tls_client_config != NULL)
            altcp_tls_free_config(picomite_tls_client_config);
        picomite_tls_client_config = new_cfg;
        picomite_tls_verify_required = true;
        return 0;
    }

    /* Drop any loaded CA and revert to the no-verify default config. */
    void picomite_tls_clear_ca(void)
    {
        if (picomite_tls_client_config != NULL)
        {
            altcp_tls_free_config(picomite_tls_client_config);
            picomite_tls_client_config = NULL;
        }
        picomite_tls_verify_required = false;
    }

    bool picomite_tls_verify_is_required(void)
    {
        return picomite_tls_verify_required;
    }

    /* The heap's wipe (InitHeap: RUN, NEW, LOAD, CHAIN...). mbedTLS allocates in MMBasic's heap (net/mbedtls_config.h,
       MBEDTLS_PLATFORM_CALLOC_MACRO CallocMemory), so the shared client config, the CA bundle WEB TLS CA parsed into
       it, and every TLS session made with it would be left pointing at freed memory, and the next WEB TLS CA freed it
       again (15 Dec 2026, found by reading while porting the GIT command, whose TLS goes with the heap the same way).
       So they go first, while the heap is still there: a TLS client connection and an MQTT connection over TLS are
       closed, then the config freed. A CA bundle that was loaded stays required: the next TLS connection is refused
       until WEB TLS CA is run again (in the program: RUN wipes the heap), rather than made without the check. */
    void picomite_tls_heap_wipe(void)
    {
        if (TCP_CLIENT != NULL && TCP_CLIENT->tls)
            close_tcpclient();
#if LWIP_ALTCP && LWIP_ALTCP_TLS
        if (mqtt_tls_open())
            closeMQTT();
#endif
        if (picomite_tls_client_config != NULL)
        {
            altcp_tls_free_config(picomite_tls_client_config);
            picomite_tls_client_config = NULL;
        }
    }
#endif /* PICOMITEWEB_TLS */

    static const struct
    {
        const char *iso;
        uint32_t cyw43;
    } wifi_country_table[WIFI_COUNTRY_COUNT] = {
        [WIFI_COUNTRY_WORLDWIDE] = {"XX", CYW43_COUNTRY('X', 'X', 0)},
        [WIFI_COUNTRY_AUSTRALIA] = {"AU", CYW43_COUNTRY('A', 'U', 0)},
        [WIFI_COUNTRY_AUSTRIA] = {"AT", CYW43_COUNTRY('A', 'T', 0)},
        [WIFI_COUNTRY_BELGIUM] = {"BE", CYW43_COUNTRY('B', 'E', 0)},
        [WIFI_COUNTRY_BRAZIL] = {"BR", CYW43_COUNTRY('B', 'R', 0)},
        [WIFI_COUNTRY_CANADA] = {"CA", CYW43_COUNTRY('C', 'A', 0)},
        [WIFI_COUNTRY_CHILE] = {"CL", CYW43_COUNTRY('C', 'L', 0)},
        [WIFI_COUNTRY_CHINA] = {"CN", CYW43_COUNTRY('C', 'N', 0)},
        [WIFI_COUNTRY_COLOMBIA] = {"CO", CYW43_COUNTRY('C', 'O', 0)},
        [WIFI_COUNTRY_CZECH_REPUBLIC] = {"CZ", CYW43_COUNTRY('C', 'Z', 0)},
        [WIFI_COUNTRY_DENMARK] = {"DK", CYW43_COUNTRY('D', 'K', 0)},
        [WIFI_COUNTRY_ESTONIA] = {"EE", CYW43_COUNTRY('E', 'E', 0)},
        [WIFI_COUNTRY_FINLAND] = {"FI", CYW43_COUNTRY('F', 'I', 0)},
        [WIFI_COUNTRY_FRANCE] = {"FR", CYW43_COUNTRY('F', 'R', 0)},
        [WIFI_COUNTRY_GERMANY] = {"DE", CYW43_COUNTRY('D', 'E', 0)},
        [WIFI_COUNTRY_GREECE] = {"GR", CYW43_COUNTRY('G', 'R', 0)},
        [WIFI_COUNTRY_HONG_KONG] = {"HK", CYW43_COUNTRY('H', 'K', 0)},
        [WIFI_COUNTRY_HUNGARY] = {"HU", CYW43_COUNTRY('H', 'U', 0)},
        [WIFI_COUNTRY_ICELAND] = {"IS", CYW43_COUNTRY('I', 'S', 0)},
        [WIFI_COUNTRY_INDIA] = {"IN", CYW43_COUNTRY('I', 'N', 0)},
        [WIFI_COUNTRY_ISRAEL] = {"IL", CYW43_COUNTRY('I', 'L', 0)},
        [WIFI_COUNTRY_ITALY] = {"IT", CYW43_COUNTRY('I', 'T', 0)},
        [WIFI_COUNTRY_JAPAN] = {"JP", CYW43_COUNTRY('J', 'P', 0)},
        [WIFI_COUNTRY_KENYA] = {"KE", CYW43_COUNTRY('K', 'E', 0)},
        [WIFI_COUNTRY_LATVIA] = {"LV", CYW43_COUNTRY('L', 'V', 0)},
        [WIFI_COUNTRY_LIECHTENSTEIN] = {"LI", CYW43_COUNTRY('L', 'I', 0)},
        [WIFI_COUNTRY_LITHUANIA] = {"LT", CYW43_COUNTRY('L', 'T', 0)},
        [WIFI_COUNTRY_LUXEMBOURG] = {"LU", CYW43_COUNTRY('L', 'U', 0)},
        [WIFI_COUNTRY_MALAYSIA] = {"MY", CYW43_COUNTRY('M', 'Y', 0)},
        [WIFI_COUNTRY_MALTA] = {"MT", CYW43_COUNTRY('M', 'T', 0)},
        [WIFI_COUNTRY_MEXICO] = {"MX", CYW43_COUNTRY('M', 'X', 0)},
        [WIFI_COUNTRY_NETHERLANDS] = {"NL", CYW43_COUNTRY('N', 'L', 0)},
        [WIFI_COUNTRY_NEW_ZEALAND] = {"NZ", CYW43_COUNTRY('N', 'Z', 0)},
        [WIFI_COUNTRY_NIGERIA] = {"NG", CYW43_COUNTRY('N', 'G', 0)},
        [WIFI_COUNTRY_NORWAY] = {"NO", CYW43_COUNTRY('N', 'O', 0)},
        [WIFI_COUNTRY_PERU] = {"PE", CYW43_COUNTRY('P', 'E', 0)},
        [WIFI_COUNTRY_PHILIPPINES] = {"PH", CYW43_COUNTRY('P', 'H', 0)},
        [WIFI_COUNTRY_POLAND] = {"PL", CYW43_COUNTRY('P', 'L', 0)},
        [WIFI_COUNTRY_PORTUGAL] = {"PT", CYW43_COUNTRY('P', 'T', 0)},
        [WIFI_COUNTRY_SINGAPORE] = {"SG", CYW43_COUNTRY('S', 'G', 0)},
        [WIFI_COUNTRY_SLOVAKIA] = {"SK", CYW43_COUNTRY('S', 'K', 0)},
        [WIFI_COUNTRY_SLOVENIA] = {"SI", CYW43_COUNTRY('S', 'I', 0)},
        [WIFI_COUNTRY_SOUTH_AFRICA] = {"ZA", CYW43_COUNTRY('Z', 'A', 0)},
        [WIFI_COUNTRY_SOUTH_KOREA] = {"KR", CYW43_COUNTRY('K', 'R', 0)},
        [WIFI_COUNTRY_SPAIN] = {"ES", CYW43_COUNTRY('E', 'S', 0)},
        [WIFI_COUNTRY_SWEDEN] = {"SE", CYW43_COUNTRY('S', 'E', 0)},
        [WIFI_COUNTRY_SWITZERLAND] = {"CH", CYW43_COUNTRY('C', 'H', 0)},
        [WIFI_COUNTRY_TAIWAN] = {"TW", CYW43_COUNTRY('T', 'W', 0)},
        [WIFI_COUNTRY_THAILAND] = {"TH", CYW43_COUNTRY('T', 'H', 0)},
        [WIFI_COUNTRY_TURKEY] = {"TR", CYW43_COUNTRY('T', 'R', 0)},
        [WIFI_COUNTRY_UK] = {"GB", CYW43_COUNTRY('G', 'B', 0)},
        [WIFI_COUNTRY_USA] = {"US", CYW43_COUNTRY('U', 'S', 0)},
    };

    uint32_t wifi_country_to_cyw43(unsigned char idx)
    {
        if (idx >= WIFI_COUNTRY_COUNT)
            return CYW43_COUNTRY('X', 'X', 0);
        return wifi_country_table[idx].cyw43;
    }

    const char *wifi_country_to_string(unsigned char idx)
    {
        if (idx >= WIFI_COUNTRY_COUNT)
            return "XX";
        return wifi_country_table[idx].iso;
    }

    int wifi_country_from_string(const char *iso)
    {
        if (iso == NULL || iso[0] == 0)
            return WIFI_COUNTRY_WORLDWIDE;
        if (strcasecmp(iso, "WW") == 0)
            return WIFI_COUNTRY_WORLDWIDE;
        for (int i = 0; i < WIFI_COUNTRY_COUNT; i++)
        {
            if (strcasecmp(iso, wifi_country_table[i].iso) == 0)
                return i;
        }
        return -1;
    }

#ifdef USBWIFI_HOST
    /* The USB Wi-Fi adapter is not waited for at the start (net/USBWiFi.c, cyw43_arch_init_with_country), so that a
       board without one starts at once: if it was not ready then, it is looked for once more 5 s later, from the poll
       (ProcessWeb, and CheckAbort while that is waiting), and the network is started as the boot would have started it.
       An adapter plugged in after that is used from the next start. (The PC3 build keeps the time with the adapter's
       state, over the radio chip's pool: no RAM of its own.) */
#ifndef USBWIFI_DUAL
    volatile uint64_t UsbWifiLookAt;
#endif
    void UsbWifiLook(void)
    {
        USBWIFI_LOOK_AT(0); // (once: not again from inside WebConnect's waits)
        if (usbwifi_start() == 0)
        {
            startupcomplete = 1;
            WebConnectBoot();
#if defined(PICOMITEWEBUSB)
            if (WifiJoining && !Option.RTC && OptionTimeZone() != TIMEZONE_OFF)
                WifiJoinNTP = 1; // no RTC configured: its clock by NTP once it has joined, as WEBUSBRP2350's boot does
#endif
        }
        else if (*Option.SSID && !CurrentLinePtr && !LoaderActive) // (not into a program's output)
            MMPrintString("WiFi adapter not found\r\n");
    }
#endif
    /* Joining OPTION WIFI's network (the boot, WEB CONNECT, a USB Wi-Fi adapter found late). A join is started
       (wj_start) and then looked at at each poll (wj_step) until it has joined with an address. On the way it can
       report a failure that is not one, as the radio's driver has it (cyw43-driver's cyw43_ctrl.c): at the edge of the
       cell an authentication that timed out is reported as a wrong password, and taken back when a later one succeeds,
       and a network not heard in time is reported as not there. pico-sdk's cyw43_arch_wifi_connect_timeout_ms ended
       the join at the first such report, and only a plain failure was tried again (three times). So here a network not
       found and a failure are joined again, a refusal must stand for 3 s, and three joins refused one after another
       are taken to be a wrong password; each join has 30 s.
       It is all done from the poll (ProcessWeb, WifiJoining), for as long as it takes. The boot starts it and goes on:
       until 23 December 2026 the boot waited for it, up to 30 s, and nothing ran meanwhile, so no USB device was found
       until it had joined (Peter: "The usb should enumerate immediately and the background join continues if needed").
       What does need the network waits for it where it asks (WifiJoinWait), in the first 30 s only: the first try. That
       is WEB CONNECT, the other WEB commands, a program's MM.INFO(IP ADDRESS), (WIFI STATUS) and (TCPIP STATUS), and a
       loadable program's net_poll, so a program run by OPTION AUTORUN finds the network there as it did when the boot
       waited. After the first try the wait between joins doubles each time, up to 30 s. WEB CONNECT starts it again; a
       program's own join (LoaderNetJoin) ends it (WifiJoinStop), and WEB SCAN holds it while it scans. */
    volatile int WifiJoining = 0; // 1: being joined; 2: joined, the boot's clock by NTP still to come
    int WifiJoinNTP = 0;          // the boot's: the clock by NTP once it has joined (PicoMite.c)
    static struct
    {
        uint64_t started;  // when the join under way was started
        uint64_t next;     // when the next is to be started; 0: one is under way
        uint64_t refused;  // when the one under way was first seen refused (CYW43_LINK_BADAUTH); 0: it has not been
        uint64_t first;    // when the first try ends; 0: it has
        uint8_t wait_s;    // the wait before the next join
        uint8_t refusals;  // joins one after another that were refused
        uint8_t waited;    // WifiJoinWait is waiting: 1 silently, 2 saying what it comes to
        uint8_t ours;      // OPTION WIFI's network has been joined: kept so (wj_watch)
        uint8_t again;     // the join under way is wj_watch's
        uint64_t lost;     // when it was first seen gone; 0: it is there
    } wj;
#define WJ_JOIN_US 30000000u   // a join's time
#define WJ_REFUSED_US 3000000u // how long a refusal must stand to end a join
#define WJ_WAIT_MAX_S 30
#define WJ_LOST_US 10000000u // the network gone for this long is joined again
#ifndef WJ_FIRST_US // the first try (a test build's may be shorter: -DWJ_FIRST_US=1000000)
#define WJ_FIRST_US 30000000u
#endif

    static void wj_start(void)
    {
        /* A timeout of 0 starts a join and returns: pico-sdk's loop returns PICO_ERROR_TIMEOUT at its first look, and
           a USB Wi-Fi adapter's stand-in (net/USBWiFi.c) once it has sent the join. So the one call serves both. */
        int r = cyw43_arch_wifi_connect_timeout_ms((char *)Option.SSID, (char *)(*Option.PASSWORD ? Option.PASSWORD : NULL),
                                                   *Option.PASSWORD ? CYW43_AUTH_WPA2_MIXED_PSK : CYW43_AUTH_OPEN, 0);
        wj.started = time_us_64();
        wj.refused = 0;
        wj.next = (r == PICO_ERROR_TIMEOUT || r == PICO_OK) ? 0 : wj.started + 1000000; // (not started: in 1 s)
    }

    // the join under way has failed (why: a CYW43_LINK_ status): the next after the wait, 1 s during the first try
    static void wj_again(int why)
    {
        LastWifiErr = why < 0 ? why : CYW43_LINK_FAIL;
        wj.next = time_us_64() + (uint64_t)wj.wait_s * 1000000u;
        if (!wj.first && wj.wait_s < WJ_WAIT_MAX_S)
            wj.wait_s = wj.wait_s * 2 > WJ_WAIT_MAX_S ? WJ_WAIT_MAX_S : wj.wait_s * 2;
    }

    // 1: joined, with an address; -1: the password is wrong (three joins refused); 0: still being joined
    static int wj_step(void)
    {
        uint64_t now = time_us_64();
        int s = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
        if (s == CYW43_LINK_UP)
            return 1; // (one given up as too slow may join after all, in the wait before the next)
        if (wj.next)
        {
            if (now >= wj.next)
                wj_start();
            return 0;
        }
        if (s == CYW43_LINK_BADAUTH)
        {
            if (!wj.refused)
                wj.refused = now;
            else if (now - wj.refused >= WJ_REFUSED_US)
            {
                if (++wj.refusals >= 3 && !wj.again)
                {
                    LastWifiErr = CYW43_LINK_BADAUTH;
                    return -1;
                }
                wj_again(s);
            }
            return 0;
        }
        wj.refused = 0; // (taken back: a later authentication succeeded)
        if (s == CYW43_LINK_NONET || s == CYW43_LINK_FAIL || now - wj.started >= WJ_JOIN_US)
        {
            wj.refusals = 0;
            wj_again(s);
        }
        return 0;
    }

    /* Joined, with an address: the servers (TCP and telnet, TFTP, UDP) started, which is only ever done here. say: the
       line that says so, %s the address; NULL: a program is running, and neither that nor the servers' own lines
       ("Starting TCP server at...") go into its output */
    static void WebJoined(const char *say)
    {
        bool quiet = optionsuppressstatus;
        WIFIconnected = 1;
        LastWifiErr = 0;
        if (!say)
            optionsuppressstatus = 1;
        if (say)
        {
            char buff[STRINGSIZE] = {0};
            sprintf(buff, say, ip4addr_ntoa(netif_ip4_addr(netif_list)));
            MMPrintString(buff);
        }
        cyw43_wifi_pm(&cyw43_state, CYW43_NO_POWERSAVE_MODE);
        open_tcp_server();
        if (!Option.disabletftp)
            cmd_tftp_server_init();
        if (Option.UDP_PORT)
            open_udp_server();
        optionsuppressstatus = quiet;
    }

    /* ProcessWeb's, after each poll of the radio while WifiJoining: the join goes on. With nobody waiting for it, what
       it comes to is said at the prompt only, as a USB keyboard's connection is, not into a program's output. The boot's
       clock by NTP, which may take 5 s, is for the prompt too, or for a program that has asked for the network. */
    void WifiJoinService(void)
    {
        static int busy; // (printing polls the network again: putConsole)
        if (busy || WebScanActive)
            return;
        busy = 1;
        bool notice = !CurrentLinePtr && !LoaderActive && !wj.waited;
        if (WifiJoining == 2)
        {
#if defined(PICOMITEPICOCALC) || defined(PICOMITEWEBUSB)
            if (notice || wj.waited)
            {
                extern void BootNTP(void);
                WifiJoining = 0;
                BootNTP(); // (net/MMntp.c)
            }
#else
            WifiJoining = 0;
#endif
        }
        else
        {
            int r = wj_step();
            if (r)
            {
                WifiJoining = 0;
                if (r > 0 && wj.again)
                { // (wj_watch's: the servers are still there, and nothing is said)
                    wj.again = 0;
                    LastWifiErr = 0;
                    cyw43_wifi_pm(&cyw43_state, CYW43_NO_POWERSAVE_MODE);
                }
                else if (r > 0)
                {
                    wj.ours = 1;
                    WebJoined(wj.waited == 2 ? "Connected %s\r\n" : notice ? "\r\nWiFi connected %s\r\n" : NULL);
                    if (notice)
                        MMPrintString("> "); // (after the servers' lines)
                    if (WifiJoinNTP)
                        WifiJoining = 2;
                }
                else if (wj.waited == 2)
                    MMPrintString("failed to connect: wrong password\r\n");
                else if (notice)
                    MMPrintString("\r\nWiFi not connected: wrong password\r\n> ");
                WifiJoinNTP = 0;
            }
            else if (wj.first && time_us_64() >= wj.first)
            {
                wj.first = 0;
                if (notice)
                    MMPrintString("\r\nWiFi not connected yet: still trying\r\n> ");
            }
        }
        busy = 0;
    }

    /* The network gone after it had been joined: a router that restarts, as many do at night, or a USB Wi-Fi adapter whose
       join after it came back failed (it is asked for one: net/USBWiFi.c, adapter_back). Until 30 December 2026 nothing
       joined it again but WEB CONNECT, and a program such as the radio app waited for it for ever. It is joined as at the
       boot, for as long as it takes, but nothing waits for it or is told of it, a refusal does not end it (a router that
       is starting may refuse), and the servers go on. A program that joins or leaves a network itself ends it
       (WifiJoinStop). From ProcessWeb, every ms. */
    static void __attribute__((noinline)) wj_watch(uint64_t now) // (not in ProcessWeb, which is in RAM)
    {
        // (the radio chip's own try to join again that is refused leaves the link up and the address as they were: its status, < 0, tells)
        if (!wj.ours || WifiJoining || WebScanActive ||
            (cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP && cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA) >= 0))
            wj.lost = 0;
        else if (!wj.lost)
            wj.lost = now;
        else if (now - wj.lost > WJ_LOST_US)
        {
            wj.lost = 0;
            wj.first = 0;
            wj.wait_s = 1;
            wj.refusals = 0;
            wj.again = 1;
            wj_start();
            WifiJoining = 1;
        }
    }

    // the first try is going on: the PC3's Bluetooth, on the same radio, leaves it the air (bluetooth/BTController.c)
    bool WifiJoinFirst(void)
    {
        return WifiJoining == 1 && wj.first;
    }

    // there is something to wait for: the first try, or a USB Wi-Fi adapter still to be looked for (UsbWifiLook, 5 s from
    // the start), whose join follows
    static bool wj_coming(void)
    {
#ifdef USBWIFI_HOST
        if (USBWIFI_LOOKING)
            return true;
#endif
        return WifiJoining == 2 || WifiJoinFirst();
    }

    /* The network is asked for: the first try waited for, if it is going on (say: what it comes to is printed). USB,
       Bluetooth and the consoles run meanwhile, and a Ctrl-C ends it; the join goes on whatever ends the wait. */
    void WifiJoinWait(int say)
    {
        if (WebInCallback || !wj_coming())
            return;
        uint8_t was = wj.waited;
        wj.waited = say ? 2 : 1;
        while (!MMAbort && wj_coming())
        {
            ProcessWeb(1);
            ProcessBT();
            routinechecks();
            NetYield();
        }
        wj.waited = was;
        if (say && WifiJoining == 1 && !wj.first)
            MMPrintString("failed to connect: trying again in the background\r\n");
        if (MMAbort)
            CheckAbort(); // (to the prompt; a loadable program's is its own to see)
    }

    // the join ended: a program joins a network of its own (misc/LoaderNet.c)
    void WifiJoinStop(void)
    {
        if (WifiJoining == 1 && !wj.next)
            cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA); // (the join under way)
        WifiJoining = 0;
        WifiJoinNTP = 0;
        wj.ours = wj.again = 0;
    }

    // the join started, and not waited for (say: "connecting to WiFi..." is printed)
    static void wj_connect(int say)
    {
        WifiJoining = 0; // (one going on is started again here)
        wj.ours = wj.again = 0;
        WifiJoinNTP = 0;
        if (*Option.SSID)
        {
            if (*Option.ipaddress)
            {
                cyw43_arch_enable_sta_mode();
                dhcp_stop(cyw43_state.netif);
                ip4_addr_t ipaddr = {0}, gateway = {0}, mask = {0}; // (ip4addr_aton leaves a bad one unset)
                ip4addr_aton(Option.ipaddress, &ipaddr);
                ip4addr_aton(Option.gateway, &gateway);
                ip4addr_aton(Option.mask, &mask);
                netif_set_addr(cyw43_state.netif, &ipaddr, &mask, &gateway);
            }
            else
                cyw43_arch_enable_sta_mode();
            if (*Option.hostname)
            {
                if (say)
                    MMPrintString(Option.hostname);
                netif_set_hostname(cyw43_state.netif, Option.hostname);
            }
            cyw43_wifi_pm(&cyw43_state, CYW43_NO_POWERSAVE_MODE);
            if (say)
                MMPrintString(" connecting to WiFi...\r\n");
            WIFIconnected = 0;
            LastWifiErr = 0;
            wj.wait_s = 1;
            wj.refusals = 0;
            wj.first = time_us_64() + WJ_FIRST_US;
            wj_start();
            WifiJoining = 1;
        }
        else
        {
            cyw43_arch_enable_sta_mode();
            cyw43_wifi_pm(&cyw43_state, CYW43_NO_POWERSAVE_MODE);
        }
    }

    // the boot's, and a USB Wi-Fi adapter's found after it (while a program may be running)
    void WebConnectBoot(void)
    {
        wj_connect(!CurrentLinePtr && !LoaderActive);
    }

    // WEB CONNECT's: the first try waited for
    void WebConnect(void)
    {
        wj.waited = 0; // (an error that ended a wait left it set)
        wj_connect(1);
        WifiJoinWait(1);
    }

    /* Runs the network: polls the WiFi chip (in lwIP's poll mode nothing moves
       otherwise) and does the TCP server's housekeeping. With no connection
       there is nothing to do, unless WEB SCAN is waiting for its results.
       The poll keeps the cadence it was tuned to: at most once per 100 calls
       or once per ms. The housekeeping works to seconds (the server's response
       timeout) and to 5 ms (the telnet flush), so it runs once per ms rather
       than after every statement. The heartbeat LED is WebHeartbeat's job.
       Not from a callback of the poll (WebInCallback): one that prints got
       here from putConsole and polled again, entering lwIP in the middle of
       its own callback. A TFTP client's next request was then read while the
       last transfer's "TFTP transfer complete" was being printed, and refused
       ("Only one connection at a time is supported"). */
    volatile int WebInCallback = 0;
    extern void __real_cyw43_arch_poll(void);
#ifdef USBWIFI_DUAL
    extern void uw_cyw43_arch_poll(void); /* (net/USBWiFi.c: the USB Wi-Fi adapter's, radioready 2) */
#endif
    void __wrap_cyw43_arch_poll(void) /* every poll (CMakeLists.txt: --wrap) */
    {
        int was = WebInCallback; /* a callback that waits (tcp_server_send_data) polls again */
        WebInCallback = 1;
#ifdef USBWIFI_DUAL
        if (radioready == 2)
            uw_cyw43_arch_poll();
        else
#endif
            __real_cyw43_arch_poll();
        WebInCallback = was;
    }
    /* A packet handed to lwIP, the same: the driver passes on what comes while
       it waits for the answer to a command too (the heartbeat LED, say),
       outside any poll, where a poll would take that answer from it. */
    extern void __real_cyw43_cb_process_ethernet(void *cb_data, int itf, size_t len, const uint8_t *buf);
    void __wrap_cyw43_cb_process_ethernet(void *cb_data, int itf, size_t len, const uint8_t *buf)
    {
        int was = WebInCallback;
        WebInCallback = 1;
        __real_cyw43_cb_process_ethernet(cb_data, itf, len, buf);
        WebInCallback = was;
    }
    void __not_in_flash_func(ProcessWeb)(int mode)
    {
        static uint64_t flushtimer = 0;
        static uint64_t lastusec = 0;
        static uint64_t nexthousekeeping = 0;
        static int testcount = 0;
#ifdef USBWIFI
        if (USBWIFI_LOOK_DUE)
            UsbWifiLook(); // (the adapter was not ready at the start; the PC3 build's: net/USBWiFi.c, usbwifi_service)
#endif
        if (!startupcomplete || WebInCallback || !(WIFIconnected || WebScanActive || WifiJoining))
            return;
        uint64_t timenow = time_us_64();
        if (testcount == 0 || timenow > lastusec)
        {
            lastusec = timenow + 1000;
            testcount = 0;
            cyw43_arch_poll();
            if (WifiJoining)
                WifiJoinService(); // (above)
        }
        if (WifiJoining && !WIFIconnected)
        {
            testcount = 1; // (as WEB SCAN's, below: the next poll at the next millisecond)
            return;
        }
        if (WebScanActive)
        {
            /* WEB SCAN: only the poll, so that nothing stops the scan with
               an error before it has put the radio back (see cmd_web). The
               next poll at the next millisecond: testcount was left at 0 here,
               so the scan's wait loop polled on every one of its thousands of
               calls a millisecond (the Colour Maximite 2's, 19 December 2026,
               where a USB Wi-Fi adapter's acknowledgements crowded the USB that
               a Bluetooth dongle shares). */
            testcount = 1;
            return;
        }
        if (!LoaderActive)
            web_async_check_error(); /* (a loadable program has none of the connections it is about: it waits for the
                                        BASIC program that ran it) */
        testcount++;
        if (testcount == 100)
            testcount = 0;
        if (timenow < nexthousekeeping)
            return;
        nexthousekeeping = timenow + 1000;
        wj_watch(timenow);
        timenow = time_us_64(); /* again: the poll's callbacks (accept, sent) stamp pcbopentime later than the
                                   time taken above, and timenow - pcbopentime would wrap, closing that connection */
        TCP_SERVER_T *state = (TCP_SERVER_T *)TCPstate;
        if (!state)
            return;
        int t = 0;
        uint32_t unanswered = 0; // bit i: the request on connection i + 1 was given up
        for (int i = 0; i < MaxPcb; i++)
        {
            if (state->client_pcb[i] == NULL)
            {
                t++;
            }
            else if (state->client_pcb[i] == PCB_TIMED_OUT)
            {
                if ((int64_t)(timenow - state->pcbopentime[i]) > 1000 * (int64_t)Option.ServerResponceTime + 20000000 && !state->keepalive[i])
                {
                    state->client_pcb[i] = NULL;
                    //                    printf("PCB %d should be closed by now\r\n", i);
                }
            }
            else
            {
                if ((int64_t)(timenow - state->pcbopentime[i]) > 1000 * (int64_t)Option.ServerResponceTime && !state->keepalive[i])
                {
                    bool noanswer = state->buffer_recv[i] && !LoaderActive; /* (one that came before a loadable program
                                                                               was run is only closed: BASIC cannot answer it) */
                    tcp_server_close(state, i);
                    state->client_pcb[i] = PCB_TIMED_OUT; // kept from reuse for a while (tcp_server_close clears it)
                    if (noanswer)
                        unanswered |= 1u << i;
                }
            }
        }
        /* A warning, not an error: an error ended the program, and with it the server, for one request (28 December
           2026). Printed only now: printing polls the network (SerialConsolePutC), and a connection accepted meanwhile
           is stamped later than timenow, so the loop above would have closed it at once. */
        for (int i = 0; unanswered; i++, unanswered >>= 1)
        {
            if (unanswered & 1)
            {
                char w[64];
                snprintf(w, sizeof(w), "Warning: No response to request from connection no. %d\r\n", i + 1);
                MMPrintString(w);
            }
        }
        if (!mode)
            return;
        if (state->telnet_pcb_no != 99)
        {
            if (timenow > flushtimer)
            {
                TelnetPutC(0, -1);
                flushtimer = timenow + 5000;
            }
        }
    }

    /* The heartbeat LED is on the WiFi chip (each change is an SPI
       transaction), so it is driven from the main loop: routinechecks calls
       this every 100 us or so, connected or not. It blinks every 0.5 s with a
       connection and every 1 s without. */
    void __not_in_flash_func(WebHeartbeat)(uint64_t timenow)
    {
        static int lastonoff = 0;
        static uint64_t lastheartmsec = 0;
        /* Not from inside an lwIP callback (MMTCPclient's receive calls
           routinechecks): a toggle is a chip ioctl, during which the driver
           delivers received packets to lwIP and re-enters the callback. The
           blink just comes on the next call from the main loop. */
        if (WebInCallback)
            return;
#ifdef PICOMITEPC3
        if (!radioready) /* the chip is up in every OPTION RADIO setting; the WiFi need not be (2, the WiFi a USB
                            adapter on a board without the chip: its LED calls do nothing, net/USBWiFi.c) */
            return;
#else
        if (!startupcomplete)
            return;
#endif
#if defined(PICOMITEHDMIBTH)
        /* PC3: the one heartbeat for both radios (bt_keyboard_poll's blink is
           compiled out under PICOMITEWEB).  While a Bluetooth speaker streams the
           LED is left alone: a toggle is a CYW43 control call under the
           async-context lock, and one can wait out the 500 ms ioctl timeout and
           stall the encoder (239 and 505 ms measured on HDMIBTH). */
        if (bt_audio_streaming())
            return;
#endif
        if (Option.NoHeartbeat)
        {
            if (lastonoff != 2)
            {
                if (cyw43_arch_gpio_get(CYW43_WL_GPIO_LED_PIN))
                    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0);
                lastonoff = 2;
            }
        }
        else
        {
            if (lastonoff == 2)
                lastonoff = 0;
            if (timenow - lastheartmsec > (WIFIconnected ? 500000 : 1000000))
            {
                lastheartmsec = timenow;
                if (lastonoff)
                    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);
                else
                    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0);
                lastonoff ^= 1;
            }
        }
    }


/* ---- WEB command handler + WiFi scan (cmd_web), moved from misc/Custom.c ---- */
/* ---- OPTION WIFI parser (setwifi), moved from core/MM_Misc.c ---- */
void setwifi(unsigned char *tp)
{
    getcsargs(&tp, 13);
    if (!(argc == 3 || argc == 5 || argc == 7 || argc == 11 || argc == 13))
        SyntaxError();
    ;
    if (CurrentLinePtr)
        StandardError(10);
    char *ssid = GetTempStrMemory();
    char *password = GetTempStrMemory();
    char *hostname = GetTempStrMemory();
    char *ipaddress = GetTempStrMemory();
    char *mask = GetTempStrMemory();
    char *gateway = GetTempStrMemory();
    strcpy(ssid, (char *)getCstring(argv[0]));
    strcpy(password, (char *)getCstring(argv[2]));
    if (strlen(ssid) > MAXKEYLEN - 1)
        error("SSID too long, max 63 chars");
    if (strlen(password) > MAXKEYLEN - 1)
        error("Password too long, max 63 chars");
    if (argc == 11 || argc == 13)
    {
        strcpy(ipaddress, (char *)getCstring(argv[6]));
        strcpy(mask, (char *)getCstring(argv[8]));
        strcpy(gateway, (char *)getCstring(argv[10]));
        /* The options hold 15 characters each, and ip4addr_aton() accepts anything after a space
           ("192.168.1.10 x"): a longer string ran into the options after it, which were then saved
           (reported by Gerad, 7.00.00 review H5). */
        ip4_addr_t ipaddr;
        if (strlen(ipaddress) >= sizeof(Option.ipaddress) || !ip4addr_aton(ipaddress, &ipaddr))
            error("Invalid IP address");
        if (strlen(mask) >= sizeof(Option.mask) || !ip4addr_aton(mask, &ipaddr))
            error("Invalid mask address");
        if (strlen(gateway) >= sizeof(Option.gateway) || !ip4addr_aton(gateway, &ipaddr))
            error("Invalid gateway address");
    }
    if (argc >= 5 && *argv[4])
    {
        strcpy(hostname, (char *)getCstring(argv[4]));
        /* Option.hostname is 28 bytes, and Option.ipaddress follows it: 28 to 31 characters, which this
           allowed, wiped or broke the static address, and that was saved (Gerad, 7.00.00 review H4) */
        if (strlen(hostname) >= sizeof(Option.hostname))
            error("Hostname too long, max % chars", (int)sizeof(Option.hostname) - 1);
    }
    else
    {
        strcpy(hostname, "PICO");
        strcat(hostname, id_out);
    }
    int country_idx = -1;
    if (argc == 7 || argc == 13)
    {
        const char *country_str = (const char *)getCstring(argv[argc == 7 ? 6 : 12]);
        country_idx = wifi_country_from_string(country_str);
        if (country_idx < 0)
            error("Invalid WiFi country code");
    }
    strcpy((char *)Option.SSID, ssid);
    strcpy((char *)Option.PASSWORD, password);
    if (argc == 11 || argc == 13)
    {
        strcpy(Option.ipaddress, ipaddress);
        strcpy(Option.mask, mask);
        strcpy(Option.gateway, gateway);
    }
    else
    {
        memset(Option.ipaddress, 0, 16);
        memset(Option.mask, 0, 16);
        memset(Option.gateway, 0, 16);
    }
    strcpy(Option.hostname, hostname);
    if (country_idx >= 0)
        Option.wifi_country_code = (unsigned char)country_idx;
    SaveOptions();
}

#ifdef PICOMITEPC3
/* The radio chip's Bluetooth/WiFi coexistence mode (btc_mode, a bit mask:
   0 off, 1 time-division - the chip's default, 3 Bluetooth pre-empts WiFi;
   see BTAudio.c).  set: write *v; else read it into *v.  The driver's ioctl
   is a blocking exchange with the chip: main thread only. */
static int btc_mode_rw(int set, uint32_t *v)
{
        uint8_t buf[16];
        memset(buf, 0, sizeof(buf));
        memcpy(buf, "btc_mode", 9);
        if (set)
                memcpy(buf + 9, v, 4);
        int rc = cyw43_ioctl(&cyw43_state, set ? CYW43_IOCTL_SET_VAR : CYW43_IOCTL_GET_VAR, 13, buf, CYW43_ITF_STA);
        if (!set && rc == 0)
                memcpy(v, buf, 4);
        return rc;
}
#endif
char *scan_dest = NULL;
volatile char *scan_dups = NULL;
volatile int scan_size;
static int scan_result(void *env, const cyw43_ev_scan_result_t *result)
{
        if (result)
        {
                Timer4 = 5000;
                char buff[STRINGSIZE] = {0};
                //        int found=0;
                if (scan_dups == NULL)
                        return 0;
                /* Each access point once (the scan hears one again on each channel and in each probe's answer), by its
                   MAC, not by its network's name: by the name, a network with a repeater showed only whichever of the
                   two answered first, which could be the weaker, and every network that hides its name showed as one
                   (23 December 2026). Up to 100, the MACs in the first 6 of each 32 bytes. */
                for (int i = 0; i < scan_dups[32 * 100]; i++)
                {
                        if (memcmp(result->bssid, (const char *)&scan_dups[32 * i], 6) == 0)
                                return 0;
                }
                if (scan_dups[32 * 100] < 100)
                {
                        memcpy((char *)&scan_dups[32 * scan_dups[32 * 100]], result->bssid, 6);
                        scan_dups[32 * 100]++;
                }
                char ssid[33] = {0}; // (a name of 32 characters has no zero after it)
                memcpy(ssid, result->ssid, 32);
                CleanText(ssid);
                sprintf(buff, "ssid: %-32s rssi: %4d chan: %3d mac: %02x:%02x:%02x:%02x:%02x:%02x sec: %u\r\n",
                        ssid, result->rssi, result->channel,
                        result->bssid[0], result->bssid[1], result->bssid[2], result->bssid[3], result->bssid[4], result->bssid[5],
                        result->auth_mode);
                if (scan_dest != NULL)
                {
                        // >= not >: the accumulated list is nul-terminated, so one byte
                        // of the (dims[0]-base)*8 payload capacity is reserved for the nul
                        if (strlen((char *)&scan_dest[8]) + strlen(buff) >= (size_t)scan_size)
                        {
                                FreeMemorySafe((void **)&scan_dups);
                                scan_dest = NULL;
                                web_async_set_error("Array too small");
                                return 0;
                        }
                        if (scan_dest[8] == 0)
                                strcpy(&scan_dest[8], buff);
                        else
                                strcat(&scan_dest[8], buff);
                }
                else
                        MMPrintString(buff);
        }
        return 0;
}
/*  @endcond */
#ifdef USE_THREADS
static void cmd_web_body(void);
/* WEB: the network is the running thread's for the command, so that one thread at a time is in its code and its
   waits can let the others run (Thread.c, ThreadNetEnter; NetYield in the waits). With no thread, the command. */
void cmd_web(void)
{
        if (!ThreadNetEnter(0))
                return; // (an interrupt first: the statement runs again after it)
        cmd_web_body();
        ThreadNetLeave(0);
}
static void cmd_web_body(void)
#else
void cmd_web(void)
#endif
{
        unsigned char *tp;
        if (!startupcomplete)
                WifiJoinWait(!CurrentLinePtr); // (a USB Wi-Fi adapter not looked for yet)
        if (!startupcomplete) // the radio didn't start at boot: nothing here can reach it
        {
#if defined(PICOMITEPC3) || defined(PICOMITEPICOCALC)
                if (!PC3_WIFI_ON)
                        error("WiFi is off (OPTION RADIO)");
#endif
                error("WiFi radio not running");
        }
#ifdef PICOMITEPC3
        /* WEB IOVAR GET name$ [, index] and WEB IOVAR SET name$, value [, value2]:
           the radio firmware's variables through the driver's ioctl, for the
           Bluetooth/WiFi coexistence experiment (btc_mode, btc_params <index>
           <value>, btc_flags <index> <value>).  A GET with an index sends the
           index and prints what comes back; a SET with two values sends both.
           The ioctl's return code is printed.  An experiment, not for a release. */
        tp = checkstring(cmdline, (unsigned char *)"IOVAR");
        if (tp)
        {
                unsigned char *p;
                int set = 0;
                if ((p = checkstring(tp, (unsigned char *)"SET")))
                        set = 1;
                else if (!(p = checkstring(tp, (unsigned char *)"GET")))
                        SyntaxError();
                getcsargs(&p, 5);
                if (argc < 1 || (set && argc < 3))
                        SyntaxError();
                char *name = (char *)getCstring(argv[0]);
                uint8_t buf[72];
                size_t n = strlen(name) + 1, len = n;
                if (n > 48)
                        error("Name too long");
                memset(buf, 0, sizeof(buf));
                memcpy(buf, name, n);
                if (argc >= 3)
                {
                        uint32_t v = (uint32_t)getinteger(argv[2]);
                        memcpy(buf + len, &v, 4);
                        len += 4;
                }
                if (argc >= 5)
                {
                        uint32_t v = (uint32_t)getinteger(argv[4]);
                        memcpy(buf + len, &v, 4);
                        len += 4;
                }
                if (!set && argc < 3)
                        len += 4; // room for the value
                /* cyw43_ll_ioctl takes the WLC command shifted left with the
                   set/get bit: WLC_GET_VAR is 262, WLC_SET_VAR 263 */
                int rc = cyw43_ioctl(&cyw43_state, set ? ((263 << 1) | 1) : (262 << 1), len, buf, CYW43_ITF_STA);
                char s[96];
                if (set)
                        sprintf(s, "%s set, rc %d\r\n", name, rc);
                else
                {
                        uint32_t v;
                        memcpy(&v, buf, 4);
                        sprintf(s, "%s = %lu (&H%lX), rc %d\r\n", name, (unsigned long)v, (unsigned long)v, rc);
                }
                MMPrintString(s);
                return;
        }
#endif
        tp = checkstring(cmdline, (unsigned char *)"CONNECT");
        if (tp)
        {
                if (*tp && *tp != '\'') // (a ' comment is no argument: issue #113)
                {
                        setwifi(tp);
                        WebConnect();
                }
                else
                {
                        // rejoin unless joined: CYW43_LINK_DOWN is 0, so '< 0' missed a link that was down but had
                        // not failed (#163, as the CMM2 since 18 Nov)
                        if (cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA) != CYW43_LINK_JOIN || !WIFIconnected)
                        {
                                WebConnect();
                        }
                }
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"SCAN");
        if (tp)
        {
                void *ptr1 = NULL;
                if (*tp && *tp != '\'') // (a ' comment is no argument: issue #113)
                {
                        ptr1 = findvar(tp, V_FIND | V_EMPTY_OK);
                        CHECK_STRUCT_MEMBER_ARRAY(); // Struct member arrays not supported here
                        if (VREC(g_VarIndex)->type & T_INT)
                        {
                                if (!DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), 1)))
                                        StandardError(6);
                                if (!DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)))
                                { // Not an array
                                        StandardError(35);
                                }
                                if (DimElements(RAW_DIM((*VREC(g_VarIndex)), 0)) < 2)
                                        error("Array too small"); // element 0 holds the length, the text starts at element 1
                                scan_size = (DimUpper(RAW_DIM((*VREC(g_VarIndex)), 0)) - g_OptionBase) * 8;
                                scan_dest = (char *)ptr1;
                                scan_dest[8] = 0;
                        }
                        else
                                StandardError(35);
                }
                scan_dups = GetMemory(32 * 100 + 1);
                /* The banner first: printing it after the scan had started let
                   the first results, which the console's output can poll in,
                   come out ahead of it. */
                MMPrintString("\nPerforming wifi scan\r\n");
#ifdef PICOMITEPC3
                /* A Bluetooth speaker's stream stopped first, as RUN stops it
                   (Peter, 19 December 2026: "The web scan should do the same as
                   run and stop any ongoing stream"; bluetooth/BTAudio.c). */
                {
                        extern void bt_audio_stream_stop(void);
                        bt_audio_stream_stop();
                }
                /* With Bluetooth on, the chip shares the radio between it and
                   WiFi (btc_mode 1), and the scan reported networks at rssi 0,
                   found fewer and read them weaker than with Bluetooth off.
                   Coexistence is off for the scan, so WiFi has the radio as on
                   a WebMite, and the mode it had is put back after it.  A
                   Bluetooth link waits meanwhile (a speaker's stream stops). */
                uint32_t btc_saved = 1, btc_off = 0;
                int btc_changed = PC3_BT_ON && btc_mode_rw(0, &btc_saved) == 0 && btc_mode_rw(1, &btc_off) == 0;
#endif
                if (WifiJoining == 1)
                { /* the join going on from the poll (WebConnect) gives the radio up to the scan, and is started again
                     after it (WifiJoinService waits while WebScanActive) */
                        if (!wj.next)
                                cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
                        wj.next = time_us_64() + 1000000;
                }
                WebScanActive = 1; // ProcessWeb must poll for the results even with no connection
                cyw43_wifi_scan_options_t scan_options = {0};
                int err = cyw43_wifi_scan(&cyw43_state, &scan_options, NULL, scan_result);
                if (err != 0)
                {
                        char buff[STRINGSIZE] = {0};
                        sprintf(buff, "Failed to start scan: %d\r\n", err);
                        MMPrintString(buff);
                }
                /* Until the scan says it has finished (cyw43_wifi_scan_active),
                   500 ms at least, as before, and 5 s at most (19 December 2026,
                   the Colour Maximite 2's): through the USB Wi-Fi adapter the
                   results are fetched while the scan sweeps the channels, which
                   takes about a second, so a scan slowed at all (a Bluetooth
                   speaker on a dongle beside it) listed nothing. */
                Timer4 = 5000;
                while (Timer4 && (Timer4 > 4500 || cyw43_wifi_scan_active(&cyw43_state)))
                        if (startupcomplete)
                                { ProcessWeb(0); NetYield(); }
                WebScanActive = 0;
#ifdef PICOMITEPC3
                if (btc_changed)
                        btc_mode_rw(1, &btc_saved);
#endif
                if (scan_dest)
                {
                        uint64_t *p = (uint64_t *)scan_dest;
                        *p = strlen(&scan_dest[8]);
                }
                scan_dest = NULL;
                FreeMemorySafe((void **)&scan_dups);
                web_async_check_error(); // (one held back while the scan ran)
                return;
        }
        WifiJoinWait(!CurrentLinePtr); // (the boot's join, if its first try is still going on)
        if (!(WIFIconnected && cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP))
                error("WIFI not connected");
        tp = checkstring(cmdline, (unsigned char *)"NTP");
        if (tp)
        {
                cmd_ntp(tp);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"PING");
        if (tp)
        {
                cmd_ping(tp);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"UDP");
        if (tp)
        {
                cmd_udp(tp);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"TFTP"); // the client: WEB TFTP GET / PUT (MMtftpclient.c)
        if (tp)
        {
                cmd_tftp_client(tp);
                return;
        }
        if (cmd_mqtt())
                return;
        if (cmd_tcpclient())
                return;
        if (cmd_tcpserver())
                return;
#ifdef PICOMITEWEB_TLS
        if (cmd_tls())
                return;
#endif
        SyntaxError();
        ;
}

#endif // PICOMITEWEB
