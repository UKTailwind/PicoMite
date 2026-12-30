/***********************************************************************************************************************
PicoMite MMBasic

USBWiFi.c

<COPYRIGHT HOLDERS>  Geoff Graham, Peter Mather
Copyright (c) 2021, <COPYRIGHT HOLDERS> All rights reserved.
Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
1.	Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2.	Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
    in the documentation and/or other materials provided with the distribution.
3.	The name MMBasic be used when referring to the interpreter in any documentation and promotional material and the original copyright message be displayed
    on the console at startup (additional copyright messages may be added).
4.	All advertising materials mentioning features or use of this software must display the following acknowledgement: This product includes software developed
    by the <copyright holder>.
5.	Neither the name of the <copyright holder> nor the names of its contributors may be used to endorse or promote products derived from this software
    without specific prior written permission.
THIS SOFTWARE IS PROVIDED BY <COPYRIGHT HOLDERS> AS IS AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDERS> BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

************************************************************************************************************************/
/***********************************************************************************************************************
USBWiFi.c - the network on a USB Wi-Fi adapter, for the USBWIFI builds (a Pico Computer without a radio of its own).

The adapter (usbwifi/dongle: a Pico W or Pico 2 W) runs lwIP and the Wi-Fi (usbwifi/README.md): IP, ARP, DHCP, DNS, TCP and
UDP, with TCP's windows and buffers in its RAM, not the PicoMite's. It is a USB network card (CDC-NCM), and each frame
between it and the PicoMite is one socket message (EtherType USBWIFI_ETHERTYPE, usbwifi_protocol.h). Joining, scanning
and the link's status are vendor requests on endpoint 0.

Here:
- a TinyUSB application class driver (input/USBXInput.c's list) for the adapter's NCM function;
- lwIP's tcp_*, udp_*, raw_*, dns_* and dhcp_* calls, and netif_set_addr, done by messages to the adapter. lwIP's own
  buffers (pbuf), timers and altcp work on top of them unchanged, as do MQTT and TFTP;
- lwIP's altcp_tls calls and the two mbedTLS ones the network code makes (the server's name, and the check of its
  certificate): TLS is on the adapter too, so a TLS connection here is a TCP one that the adapter makes TLS, with the
  server's name, the configuration's certificates (WEB TLS CA) and the time. Its data comes and goes in clear;
- the cyw43_arch functions the network code calls (usbwifi/host/pico/cyw43_arch.h), done on the adapter.

Everything is done on the main thread, from cyw43_arch_poll() (ProcessWeb and the waits) and the USB task: TinyUSB's
callbacks only note what has happened, and lwIP's callbacks into the network code run from the poll.
***********************************************************************************************************************/
#ifdef USBWIFI_DUAL
#include "usbwifi_names.h" // (first: every stand-in's prototype renamed with it)
#endif
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "tusb.h"
#include "host/usbh_pvt.h"
#include "pico/cyw43_arch.h"
#include "lwip/init.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/raw.h"
#include "lwip/dns.h"
#include "lwip/dhcp.h"
#include "lwip/memp.h"
#ifdef USBWIFI_DUAL
#include "lwip/priv/memp_priv.h" // (usbwifi_take: the PBUF_POOL's free list)
#include "pico/lwip_nosys.h"
#endif
#include "lwip/timeouts.h"
#include "lwip/sys.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tcp.h"
#include "lwip/altcp_tls.h"
#include "mbedtls/ssl.h"
#include "../usbwifi/usbwifi_protocol.h"

#ifndef CYW43_HOST_NAME
#define CYW43_HOST_NAME "PicoMite"
#endif

#ifndef USBWIFI_DUAL
cyw43_t cyw43_state;
#endif

#define FILLER_LEN 14 // (a frame the adapter leaves: uw_send)
#define NTB_SIZE 2048 // (the adapter's NTBs, each way: usbwifi/dongle/tusb_config.h)
#define NTH16_SIG 0x484D434Eu // "NCMH"
#define NDP16_SIG 0x304D434Eu // "NCM0"

/* The adapter's state, all of it: every variable of this file is a field of uw_vars_t, named by a macro below, and there
   are no others. In HDMIUSBWIFI it is a static. In the PC3 build (USBWIFI_DUAL) it lies over the start of lwIP's
   PBUF_POOL, the pool that the radio chip's frames come in, which nothing uses on a board without the chip (a Pico
   Computer 2, the RP2350pc), so that the adapter takes no RAM of its own (Peter, 18 December 2026: "You must be able to
   use ram that would normally be for the onboard radio for this build and not allocate any more ram"). There it is laid
   down by usbwifi_take (below), at the start, only on such a board, and nothing here touches it before that (radioready
   is 2 from then on). */
typedef struct
{
#ifdef USBWIFI_DUAL
    uint64_t look_at; // when the adapter is looked for again (UsbWifiLook, net/WiFi.c): 0 not to
#endif
    CFG_TUSB_MEM_ALIGN uint8_t ntb_in[NTB_SIZE];
    CFG_TUSB_MEM_ALIGN uint8_t ntb_out[NTB_SIZE];
    CFG_TUSB_MEM_ALIGN uint8_t notif[16];
    CFG_TUSB_MEM_ALIGN uint16_t mac_str[1 + 12];
    CFG_TUSB_MEM_ALIGN tusb_control_request_t vendor_rq; // (vendor's: the transfer keeps a pointer to it)
    CFG_TUSB_MEM_ALIGN tusb_control_request_t ask_rq[2]; // (ask's: one each for the status and the results, both may be under way)
    struct
    {
        uint8_t daddr; // 0: none
        uint8_t itf_comm, itf_data, data_alt;
        uint8_t ep_notif, ep_in, ep_out, mac_idx;
        uint16_t notif_size;
    } ad;
    volatile bool ready;     // the adapter is set up and has answered (USBWIFI_REQ_INFO)
    volatile bool link_up;   // its Wi-Fi link, from its notifications
    volatile bool link_seen; // link_up has changed and lwIP has not been told
    volatile bool in_ready;  // ntb_in holds an NTB: not read again until its frames are with lwIP
    volatile bool out_busy;  // ntb_out is on its way
    volatile bool tls_lost;  // the adapter has started again, or been told to (UW_RESET): its TLS configurations gone
    volatile bool came_back; // an adapter has come after one had gone: set up again as the last was (adapter_back)
    volatile bool went;      // the adapter has gone: its connections ended (adapter_went)
    bool ever_ready;         // an adapter has been set up since the PicoMite started
    uint16_t in_len, ntb_seq; // (ntb_seq: the NTBs sent, numbered)
    uint32_t errors;
    usbwifi_info_t info;
    int8_t join_result; // (cyw43_wifi_link_status's, from the adapter)
    volatile xfer_result_t ctl_result; // (control's)
    // the adapter's state, read in the background (below)
    usbwifi_status_t status;
    uint32_t status_ms, status_count; // (when the last was asked for; answers so far)
    volatile bool status_busy, results_busy, results_new;
    usbwifi_results_t results;
    int (*scan_cb)(void *, const cyw43_ev_scan_result_t *);
    void *scan_env;
    bool scan_on;
    int scan_given;
    uint32_t results_ms;
    // the adapter's frames (below)
    uint32_t rx_expect, ack_sent, nak_at, nak_us;
    uint8_t rx_epoch;
    uint32_t frames_bad, frames_gap; // (CRC or length wrong; one or more missing)
    // the sockets (below)
    struct
    {
        uint8_t kind;
        void *p;
    } socks[UW_SOCKS];
    uint8_t next_sock;
    struct altcp_tls_config *tls_cfgs[UW_TLS_CONFIGS];
    int poll_depth; // (cyw43_arch_poll's: a wait for the adapter is not done from inside it)
    uint32_t poll_last_ms; // (cyw43_arch_poll's)
    struct
    {
        dns_found_callback found;
        void *arg;
        char name[64];
    } dns_wait[4];
    ip_addr_t dns_server;
    uint8_t ip_cfg[16]; // the last given (all 0: DHCP), for an adapter that comes back
    bool ip_cfg_given;
    bool sta_on;
    uint32_t join_count;
    usbwifi_join_t last_join; // the last network joined, for an adapter that comes back (it is in RAM only)
    bool join_wanted;
    bool join_seen;  // the last join has been seen to join (cyw43_tcpip_link_status)
    bool ip_cfg_due; // a static address to give again once the link is up
    uint32_t country_code;
} uw_vars_t;

#ifdef USBWIFI_DUAL
extern u8_t memp_memory_PBUF_POOL_base[]; // (lwIP's memp.c: the pool, by the linker's address of it, 4-byte aligned)
#define UW ((uw_vars_t *)(((uintptr_t)memp_memory_PBUF_POOL_base + 7) & ~(uintptr_t)7))
#define ADAPTER_MODE (radioready == 2) // usbwifi_take has laid the state down: the WiFi is the adapter
#define SCAN_STATE(v) (cyw43_state.wifi_scan_state = (v)) // (the radio's own cyw43_wifi_scan_active, cyw43.h, reads it)
#else
#define SCAN_STATE(v) ((void)0)
static uw_vars_t uw_vars;
#define UW (&uw_vars)
#define ADAPTER_MODE 1
#endif

// the state to start with (usbwifi_init, or usbwifi_take): all 0 but these
static void uw_vars_clear(void)
{
    memset(UW, 0, sizeof(uw_vars_t));
    UW->join_result = CYW43_LINK_DOWN;
    UW->nak_at = 0xFFFFFFFF;
    UW->next_sock = 1;
    UW->country_code = CYW43_COUNTRY_WORLDWIDE;
}

#define ntb_in (UW->ntb_in)
#define ntb_out (UW->ntb_out)
#define notif (UW->notif)
#define mac_str (UW->mac_str)
#define vendor_rq (UW->vendor_rq)
#define ask_rq (UW->ask_rq)
#define ad (UW->ad)
#define ready (UW->ready)
#define link_up (UW->link_up)
#define link_seen (UW->link_seen)
#define in_ready (UW->in_ready)
#define out_busy (UW->out_busy)
#define tls_lost (UW->tls_lost)
#define came_back (UW->came_back)
#define went (UW->went)
#define ever_ready (UW->ever_ready)
#define in_len (UW->in_len)
#define ntb_seq (UW->ntb_seq)
#define errors (UW->errors)
#define info (UW->info)
#define join_result (UW->join_result)
#define ctl_result (UW->ctl_result)
#define status (UW->status)
#define status_ms (UW->status_ms)
#define status_count (UW->status_count)
#define status_busy (UW->status_busy)
#define results_busy (UW->results_busy)
#define results_new (UW->results_new)
#define results (UW->results)
#define scan_cb (UW->scan_cb)
#define scan_env (UW->scan_env)
#define scan_on (UW->scan_on)
#define scan_given (UW->scan_given)
#define results_ms (UW->results_ms)
#define rx_expect (UW->rx_expect)
#define ack_sent (UW->ack_sent)
#define nak_at (UW->nak_at)
#define nak_us (UW->nak_us)
#define rx_epoch (UW->rx_epoch)
#define frames_bad (UW->frames_bad)
#define frames_gap (UW->frames_gap)
#define socks (UW->socks)
#define next_sock (UW->next_sock)
#define tls_cfgs (UW->tls_cfgs)
#define poll_depth (UW->poll_depth)
#define poll_last_ms (UW->poll_last_ms)
#define dns_wait (UW->dns_wait)
#define dns_server (UW->dns_server)
#define ip_cfg (UW->ip_cfg)
#define ip_cfg_given (UW->ip_cfg_given)
#define sta_on (UW->sta_on)
#define join_count (UW->join_count)
#define last_join (UW->last_join)
#define join_wanted (UW->join_wanted)
#define join_seen (UW->join_seen)
#define ip_cfg_due (UW->ip_cfg_due)
#define country_code (UW->country_code)

static void uw_restart(bool reset); // (below: the frames' numbering starts again)
int usbwifi_start(void);           // (below; net/WiFi.h)

static void in_listen(void)
{
    if (!ad.daddr || in_ready || !usbh_edpt_claim(ad.daddr, ad.ep_in))
        return;
    if (!usbh_edpt_xfer(ad.daddr, ad.ep_in, ntb_in, NTB_SIZE))
        usbh_edpt_release(ad.daddr, ad.ep_in);
}

static void notif_listen(void)
{
    if (!ad.daddr || !usbh_edpt_claim(ad.daddr, ad.ep_notif))
        return;
    if (!usbh_edpt_xfer(ad.daddr, ad.ep_notif, notif, ad.notif_size > sizeof(notif) ? sizeof(notif) : ad.notif_size))
        usbh_edpt_release(ad.daddr, ad.ep_notif);
}

/* ---- the class driver ---- */
bool usbwifi_init(void)
{
#ifdef USBWIFI_DUAL
    return true; // (the state is not laid down yet: usbwifi_take does it)
#else
    static bool set;
    if (!set)
        uw_vars_clear(), set = true;
    memset(&ad, 0, sizeof(ad));
    return true;
#endif
}

bool usbwifi_deinit(void)
{
    return true;
}

// the NCM function: its communication interface (class 2, subclass 0x0D), the functional descriptors with the MAC
// address's string, the notification endpoint, then the data interface's two settings, the second with the bulk pair
uint16_t usbwifi_open(uint8_t rhport, uint8_t daddr, const tusb_desc_interface_t *itf, uint16_t max_len)
{
    (void)rhport;
    if (!ADAPTER_MODE || itf->bInterfaceClass != TUSB_CLASS_CDC || itf->bInterfaceSubClass != 0x0D || ad.daddr)
        return 0; // (in the PC3 build, a board with the radio chip, or one that has not yet started: not taken)
    uint16_t len = tu_desc_len(itf);
    const uint8_t *p = tu_desc_next(itf);
    const tusb_desc_endpoint_t *e_notif = NULL, *e_in = NULL, *e_out = NULL;
    uint8_t itf_data = 0xFF, alt = 0, mac_idx = 0;
    while (len < max_len && tu_desc_len(p))
    {
        if (tu_desc_type(p) == TUSB_DESC_INTERFACE)
        {
            const tusb_desc_interface_t *d = (const tusb_desc_interface_t *)p;
            if (d->bInterfaceClass != TUSB_CLASS_CDC_DATA)
                break; // (the next function's)
            itf_data = d->bInterfaceNumber;
            alt = d->bAlternateSetting;
        }
        else if (tu_desc_type(p) == TUSB_DESC_CS_INTERFACE && p[2] == 0x0F && tu_desc_len(p) >= 4)
            mac_idx = p[3]; // the Ethernet Networking functional descriptor: iMACAddress
        else if (tu_desc_type(p) == TUSB_DESC_ENDPOINT)
        {
            const tusb_desc_endpoint_t *ep = (const tusb_desc_endpoint_t *)p;
            bool in = tu_edpt_dir(ep->bEndpointAddress) == TUSB_DIR_IN;
            if (ep->bmAttributes.xfer == TUSB_XFER_INTERRUPT && in)
                e_notif = ep;
            else if (ep->bmAttributes.xfer == TUSB_XFER_BULK && in)
                e_in = ep;
            else if (ep->bmAttributes.xfer == TUSB_XFER_BULK)
                e_out = ep;
        }
        len += tu_desc_len(p);
        p = tu_desc_next(p);
    }
    if (!e_notif || !e_in || !e_out || !mac_idx || itf_data == 0xFF)
        return 0;
    if (!tuh_edpt_open(daddr, e_notif) || !tuh_edpt_open(daddr, e_in) || !tuh_edpt_open(daddr, e_out))
        return 0;
    ad.itf_comm = itf->bInterfaceNumber;
    ad.itf_data = itf_data;
    ad.data_alt = alt;
    ad.mac_idx = mac_idx;
    ad.ep_notif = e_notif->bEndpointAddress;
    ad.notif_size = tu_edpt_packet_size(e_notif);
    ad.ep_in = e_in->bEndpointAddress;
    ad.ep_out = e_out->bEndpointAddress;
    ad.daddr = daddr;
    return len;
}

/* Set up, as control transfers that each start the next when it ends: the data interface's setting with the bulk
   pair (SET_INTERFACE), the MAC address's string, then USBWIFI_REQ_INFO, which says it is an adapter of ours. Then the
   endpoints are read. usbh_driver_set_config_complete() lets TinyUSB go on to the next interface. */
static void set_done(tuh_xfer_t *x);

static bool vendor(uint8_t req, bool in, void *buf, uint16_t len, tuh_xfer_cb_t cb)
{
    vendor_rq.bmRequestType = in ? 0xC0 : 0x40;
    vendor_rq.bRequest = req;
    vendor_rq.wValue = vendor_rq.wIndex = 0;
    vendor_rq.wLength = len;
    tuh_xfer_t x = {.daddr = ad.daddr, .ep_addr = 0, .setup = &vendor_rq, .buffer = buf, .complete_cb = cb, .user_data = req};
    return tuh_control_xfer(&x);
}

static void set_done(tuh_xfer_t *x)
{
    uint8_t daddr = x->daddr;
    if (daddr != ad.daddr)
        return;
    switch (x->user_data)
    {
    case 0x101: // the data interface's setting: then the MAC address
        if (x->result == XFER_RESULT_SUCCESS &&
            tuh_descriptor_get_string(daddr, ad.mac_idx, 0x0409, mac_str, sizeof(mac_str), set_done, 0x102))
            return;
        break;
    case 0x102: // the MAC address, as twelve hex digits in UTF-16: then the adapter's own answer
        if (x->result == XFER_RESULT_SUCCESS)
        {
            uint8_t *mac = cyw43_state.netif[CYW43_ITF_STA].hwaddr;
            for (int i = 0; i < 12; i++)
            {
                int c = mac_str[1 + i] & 0xFF, v = c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
                mac[i / 2] = (uint8_t)(i & 1 ? mac[i / 2] | v : v << 4);
            }
            if (vendor(USBWIFI_REQ_INFO, true, &info, sizeof(info), set_done))
                return;
        }
        break;
    case USBWIFI_REQ_INFO:
        if (x->result == XFER_RESULT_SUCCESS && info.proto == USBWIFI_PROTO) // (another: a firmware of another version, not used)
        {
            info.version[sizeof(info.version) - 1] = 0;
            uw_restart(false);
            if (ever_ready)
                came_back = true; // (a restart, a replug or another adapter: not the first, which the start sets up)
            ever_ready = true;
            ready = tls_lost = true;
            /* Not notif_listen(): an interrupt endpoint being polled corrupts the bulk IN on an RP2350 (18 December
               2026: [USB DATA_SEQ n @182], and a TLS record refused by curl.app as its MAC failed). The controller's
               poll at the start of a frame ends a bulk IN with no data and no token sent, using up a data toggle
               the adapter never saw (hcd_rp2040.c, epx_in_start), so a 64-byte packet of an NTB is lost or taken
               twice. The link comes from the status (USBWIFI_REQ_STATUS) and the adapter's NETIF messages. */
            in_listen();
        }
        else
            errors++;
        break;
    }
    usbh_driver_set_config_complete(daddr, ad.itf_comm);
}

bool usbwifi_set_config(uint8_t daddr, uint8_t itf_num)
{
    if (!ADAPTER_MODE || daddr != ad.daddr || itf_num != ad.itf_comm || !tuh_interface_set(daddr, ad.itf_data, ad.data_alt, set_done, 0x101))
        usbh_driver_set_config_complete(daddr, itf_num);
    return true;
}

bool usbwifi_xfer_cb(uint8_t daddr, uint8_t ep_addr, xfer_result_t result, uint32_t n)
{
    if (!ADAPTER_MODE || daddr != ad.daddr)
        return false;
    if (ep_addr == ad.ep_out)
    {
        if (result != XFER_RESULT_SUCCESS)
            errors++;
        out_busy = false;
    }
    else if (ep_addr == ad.ep_in)
    {
        if (result == XFER_RESULT_SUCCESS && n >= 12)
            in_len = (uint16_t)n, in_ready = true; // (its frames are taken by cyw43_arch_poll)
        else
        {
            if (result != XFER_RESULT_SUCCESS)
                errors++;
            in_listen();
        }
    }
    else if (ep_addr == ad.ep_notif)
    {
        // NETWORK_CONNECTION (0x00): wValue 1 the link is up, 0 down. (CONNECTION_SPEED_CHANGE, 0x2A, is not wanted.)
        if (result == XFER_RESULT_SUCCESS && n >= 8 && notif[0] == 0xA1 && notif[1] == 0x00)
        {
            bool up = notif[2] != 0;
            if (up != link_up)
                link_up = up, link_seen = true;
        }
        notif_listen();
    }
    return true;
}

void usbwifi_close(uint8_t daddr)
{
    if (!ADAPTER_MODE || daddr != ad.daddr) // (TinyUSB tells every driver of every device that goes)
        return;
    memset(&ad, 0, sizeof(ad));
    ready = in_ready = out_busy = false;
    if (scan_on)
        scan_on = false, SCAN_STATE(2);
    went = true; // (the poll ends what was open on it: not from inside the USB task)
    if (link_up)
        link_up = false, link_seen = true;
}

bool usbwifi_here(void)
{
    return ADAPTER_MODE && ready;
}

const char *usbwifi_version(void)
{
    return ADAPTER_MODE && ready ? info.version : "";
}

/* tuh_task(), not from inside itself: one of its callbacks can print, and printing polls the network */
#ifndef USBBLUETOOTH
void USBTask(void)
{
    static bool in_task;
    if (in_task)
        return;
    in_task = true;
    tuh_task();
    in_task = false;
}
#endif

// a control transfer of the adapter's, waited for (the USB task runs meanwhile): the bytes moved, or -1
static int control(uint8_t req, bool in, void *buf, uint16_t len, uint32_t ms)
{
    if (!ready)
        return -1;
    ctl_result = XFER_RESULT_INVALID;
    tusb_control_request_t rq = {.bmRequestType = in ? 0xC0 : 0x40, .bRequest = req, .wValue = 0, .wIndex = 0,
                                 .wLength = len};
    tuh_xfer_t x = {.daddr = ad.daddr, .ep_addr = 0, .setup = &rq, .buffer = buf, .complete_cb = NULL,
                    .user_data = (uintptr_t)&ctl_result};
    if (!tuh_control_xfer(&x) || ctl_result != XFER_RESULT_SUCCESS)
        return -1;
    (void)ms;
    return (int)x.actual_len;
}

/* ---- the adapter's state, read in the background ----
   Its status (the link and the signal) every second, and a scan's results every 150 ms while it runs, each as a
   control transfer that the poll starts and whose callback keeps the answer: never waited for, so never from inside
   the USB task. */

static void got_status(tuh_xfer_t *x)
{
    if (x->result == XFER_RESULT_SUCCESS && x->actual_len == sizeof(status))
        status_count++;
    status_busy = false;
}

static void got_results(tuh_xfer_t *x)
{
    if (x->result == XFER_RESULT_SUCCESS && x->actual_len >= 2)
        results_new = true;
    results_busy = false;
}

static bool ask(uint8_t req, void *buf, uint16_t len, tuh_xfer_cb_t cb)
{
    tusb_control_request_t *r = &ask_rq[req == USBWIFI_REQ_RESULTS];
    *r = (tusb_control_request_t){.bmRequestType = 0xC0, .bRequest = req, .wValue = 0, .wIndex = 0, .wLength = len};
    tuh_xfer_t x = {.daddr = ad.daddr, .ep_addr = 0, .setup = r, .buffer = buf, .complete_cb = cb, .user_data = req};
    return tuh_control_xfer(&x);
}

static void background(void)
{
    uint32_t now = time_us_32();
    if (!ready)
        return;
    if (!status_busy && now - status_ms > 1000000)
    {
        status_ms = now;
        status_busy = ask(USBWIFI_REQ_STATUS, &status, sizeof(status), got_status);
    }
    if (scan_on && !results_busy && now - results_ms > 150000)
    {
        results_ms = now;
        results_busy = ask(USBWIFI_REQ_RESULTS, &results, sizeof(results), got_results);
    }
    if (results_new)
    { // the networks found since the last, to the caller's callback (WEB SCAN's, which waits while they come)
        results_new = false;
        for (; scan_given < results.count && scan_given < USBWIFI_MAX_RESULTS; scan_given++)
        {
            const usbwifi_net_t *r = &results.net[scan_given];
            cyw43_ev_scan_result_t e = {0};
            memcpy(e.bssid, r->bssid, 6);
            e.ssid_len = r->ssid_len > 32 ? 32 : r->ssid_len;
            memcpy(e.ssid, r->ssid, e.ssid_len);
            e.channel = r->channel;
            e.auth_mode = r->auth;
            e.rssi = r->rssi;
            if (scan_cb)
                scan_cb(scan_env, &e);
        }
        if (!results.scanning)
            scan_on = false, SCAN_STATE(2);
    }
}

/* ---- the messages ----
   One message a frame: 14 bytes of Ethernet header (only its type, USBWIFI_ETHERTYPE, matters), then the type, the
   socket and the message's fields. An NTB carries one frame each way: from the adapter it may carry several. */
static uint16_t le16(const uint8_t *p)
{
    return p[0] | p[1] << 8;
}

static void uw_message(const uint8_t *m, uint16_t len); // (below)
static bool uw_send(uint8_t type, uint8_t sock, const void *hdr, uint16_t hlen, const void *data, uint16_t dlen,
                    const struct pbuf *p, uint16_t poff);

/* The adapter's frames (usbwifi_protocol.h): each taken only if its CRC is right and it is the next in its queue, so that a
   USB packet of an NTB lost or taken twice (an RP2350 host's DATA_SEQ) loses nothing: what was taken is acknowledged every
   millisecond (UW_ACK), and the rest asked for again as soon as one is wrong or missing. rx_epoch is the last UW_RESET's. */

/* A message that the next poll can send as well (an ACK, a window update): sent only if the last one has gone, never
   waited for. While the adapter does a TLS handshake's arithmetic it takes nothing from the USB, for up to a second or
   more, and waiting for it here (uw_send) stopped the main loop for that long, the poll's ACKs being sent every
   millisecond: a Bluetooth speaker's stream, fed from the main loop, lost 1.4 s at a time (18 December 2026, a Pico
   Computer 3 without its radio chip, the radio app playing an HTTPS station through a USB dongle). */
static bool uw_send_now(uint8_t type, uint8_t sock, const void *hdr, uint16_t hlen)
{
    if (out_busy)
        USBTask();
    if (out_busy)
        return false;
    return uw_send(type, sock, hdr, hlen, NULL, 0, NULL, 0);
}

static void uw_ack(bool again)
{
    uint8_t b[6];
    memcpy(b, &rx_expect, 4);
    b[4] = again;
    b[5] = rx_epoch;
    if (uw_send_now(UW_ACK, 0, b, 6))
        ack_sent = rx_expect;
}

static void uw_lost(void) // (asked again once for each place, and again 20 ms on)
{
    uint32_t now = time_us_32();
    if (nak_at != rx_expect || now - nak_us > 20000)
    {
        nak_at = rx_expect;
        nak_us = now;
        uw_ack(true);
    }
}

static void uw_frame(const uint8_t *f, uint16_t n)
{
    uint32_t crc, seq;
    if (n < USBWIFI_FRAME_HEAD + 2 + USBWIFI_FRAME_TAIL || (memcpy(&crc, f + n - 4, 4), usbwifi_crc32(f, n - 4) != crc))
    {
        frames_bad++;
        uw_lost();
        return;
    }
    memcpy(&seq, f, 4);
    if (f[4] != rx_epoch)
        return; // (from before the last reset)
    if (seq != rx_expect)
    {
        if ((int32_t)(seq - rx_expect) > 0)
        {
            frames_gap++;
            uw_lost();
        }
        return; // (one before it is missing, or it was taken already)
    }
    uint16_t len = n - USBWIFI_FRAME_HEAD - USBWIFI_FRAME_TAIL;
    rx_expect = seq + 2 + len;
    uw_message(f + USBWIFI_FRAME_HEAD, len);
}

static void uw_restart(bool reset) // (the adapter has come: its queue starts at 0, epoch 0; or a UW_RESET is to go)
{
    rx_expect = ack_sent = 0;
    nak_at = 0xFFFFFFFF;
    rx_epoch = reset ? (uint8_t)(rx_epoch % 255 + 1) : 0;
}
void __wrap_cyw43_arch_poll(void);                        // (net/WiFi.c's: the poll, with WebInCallback set)

// the messages of the NTB that has come
// one NTB, at b with len bytes from it in the buffer: its length, or 0 if it is not one
static uint16_t take_one_ntb(const uint8_t *b, uint16_t blen)
{
    if ((uint32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24) != NTH16_SIG || le16(b + 8) > blen)
    {
        errors++;
        uw_lost();
        return 0;
    }
    uint16_t ndp = le16(b + 10);
    while (ndp >= 12 && ndp + 8u <= blen)
    {
        const uint8_t *d = b + ndp;
        if ((uint32_t)(d[0] | d[1] << 8 | d[2] << 16 | (uint32_t)d[3] << 24) != NDP16_SIG)
        {
            errors++;
            uw_lost();
            return 0;
        }
        uint16_t dlen = le16(d + 4), next = le16(d + 6);
        for (uint16_t i = 8; i + 4u <= dlen && ndp + i + 4u <= blen; i += 4)
        {
            uint16_t at = le16(d + i), n = le16(d + i + 2);
            if (at == 0 || n == 0)
                break;
            if (at + (uint32_t)n <= blen && n > 14 && (b[at + 12] << 8 | b[at + 13]) == USBWIFI_ETHERTYPE)
                uw_frame(b + at + 14, n - 14);
        }
        ndp = next;
    }
    return le16(b + 8);
}

// the NTBs in ntb_in: normally one, but one that ends on a whole packet and whose ZLP was missed has the next after it
static void take_ntb(void)
{
    uint16_t off = 0;
    while (off + 12u <= in_len)
    {
        uint16_t used = take_one_ntb(ntb_in + off, in_len - off);
        if (used < 12)
            break;
        off += used;
        if (off + 12u <= in_len && le16(ntb_in + off) != (NTH16_SIG & 0xFFFF))
            break;
    }
}

// a message to the adapter: its type and socket, hdr's bytes, then data's (from a pbuf if p, from poff on). The last one
// sent is waited for first, as there is one buffer: for up to 3 s, as the adapter takes nothing while it does the
// arithmetic of a TLS handshake. false if the adapter is not there or the USB has stopped.
static bool uw_send(uint8_t type, uint8_t sock, const void *hdr, uint16_t hlen, const void *data, uint16_t dlen,
                    const struct pbuf *p, uint16_t poff)
{
    uint32_t t0 = time_us_32();
    while (out_busy)
    {
        USBTask();
        if (!ready || time_us_32() - t0 > 3000000)
        {
            errors++;
            return false;
        }
    }
    if (!ready)
        return false;
    /* NTH16, then the NDP16 (its header, two entries and the terminator), then the frame, then a short frame that is
       nothing (FILLER_LEN: the adapter takes only frames of more than 14 bytes). The filler is there because the
       adapter's TinyUSB (class/net/ncm_device.c) puts a block back in its free list as soon as it has handed over the
       block's last frame, before the adapter has done with it; with two blocks to receive into, the next block but one
       from here could be written over the message while it was being acted on (18 Dec 2026, a Colour Maximite 2: a TLS
       connection's port read as 256, the ACK that came after it, and an HTTPS request refused as a bad one). The
       message is never the last frame now, so its block is kept until the adapter asks for the next frame. */
    const uint16_t at = 12 + 20;
    uint16_t flen = 14 + 2 + hlen + dlen, filler = (at + flen + 3) & ~3u, total = filler + FILLER_LEN;
    if (total % 64 == 0)
        total++; // (a block that fills its last packet has no short packet to end it: a byte of padding)
    uint8_t *b = ntb_out;
    memset(b, 0, at + 14);
    memset(b + at + flen, 0, total - (at + flen));
    memcpy(b, "NCMH", 4);
    b[4] = 12;
    b[6] = (uint8_t)ntb_seq;
    b[7] = ntb_seq++ >> 8;
    b[8] = (uint8_t)total;
    b[9] = total >> 8;
    b[10] = 12;
    memcpy(b + 12, "NCM0", 4);
    b[16] = 20;
    b[20] = (uint8_t)at;
    b[21] = at >> 8;
    b[22] = (uint8_t)flen;
    b[23] = flen >> 8;
    b[24] = (uint8_t)filler;
    b[25] = filler >> 8;
    b[26] = FILLER_LEN; // (b[27..31]: 0, the terminator)
    uint8_t *f = b + at; // the frame: to the adapter's address, from ours (the same), of our type
    memcpy(f, cyw43_state.netif[CYW43_ITF_STA].hwaddr, 6);
    memcpy(f + 6, cyw43_state.netif[CYW43_ITF_STA].hwaddr, 6);
    f[12] = USBWIFI_ETHERTYPE >> 8;
    f[13] = USBWIFI_ETHERTYPE & 0xFF;
    f[14] = type;
    f[15] = sock;
    if (hlen)
        memcpy(f + 16, hdr, hlen);
    if (p)
        pbuf_copy_partial(p, f + 16 + hlen, dlen, poff);
    else if (dlen)
        memcpy(f + 16 + hlen, data, dlen);
    if (!usbh_edpt_claim(ad.daddr, ad.ep_out))
        return false;
    out_busy = true;
    if (!usbh_edpt_xfer(ad.daddr, ad.ep_out, b, total))
    {
        out_busy = false;
        usbh_edpt_release(ad.daddr, ad.ep_out);
        return false;
    }
    return true;
}

static void put_ip(uint8_t *b, const ip_addr_t *a)
{
    uint32_t v = ip4_addr_get_u32(ip_2_ip4(a));
    memcpy(b, &v, 4);
}

static void get_ip(ip_addr_t *a, const uint8_t *b)
{
    uint32_t v;
    memcpy(&v, b, 4);
    ip_addr_set_ip4_u32(a, v);
}

/* ---- the sockets: lwIP's pcbs, each with its number on the adapter ---- */
typedef struct
{
    struct tcp_pcb pcb; // (first: the pointer the network code holds is this)
    uint8_t sock;
    uint8_t listening;
    uint8_t fin; // the other end has closed, and the program has not yet been told (it refused data before it)
    uint16_t recved; // what the program has taken and the adapter has not been told (TCP_RECVED)
    uint8_t tls;     // the TLS configuration it is to be made with (altcp_tls_new), or 0
    char *sni;       // the server's name for it (mbedtls_ssl_set_hostname), or NULL
    tcp_accept_fn accept;
    uint32_t poll_ms;
    uint8_t backlog; // (a listener's: given again to an adapter that has come back)
} uw_tcp_t;

typedef struct
{
    struct udp_pcb pcb;
    uint8_t sock, opened;
} uw_udp_t;

typedef struct
{
    struct raw_pcb pcb;
    uint8_t sock;
} uw_raw_t;

enum
{
    K_FREE,
    K_TCP,
    K_UDP,
    K_RAW
};

static int sock_new(uint8_t kind, void *p)
{
    for (int i = 0; i < 31; i++, next_sock = next_sock % 31 + 1) // (in turn, so that a number is not used again at once)
        if (socks[next_sock].kind == K_FREE)
        {
            int s = next_sock;
            next_sock = next_sock % 31 + 1;
            socks[s].kind = kind;
            socks[s].p = p;
            return s;
        }
    return 0;
}

static uw_tcp_t *tcp_of(int s)
{
    return s > 0 && s < UW_SOCKS && socks[s].kind == K_TCP ? socks[s].p : NULL;
}

static void tcp_free(uw_tcp_t *t)
{
    if (t->sock && socks[t->sock].p == t)
        socks[t->sock].kind = K_FREE, socks[t->sock].p = NULL;
    if (t->pcb.refused_data)
        pbuf_free(t->pcb.refused_data);
    if (t->sni)
        mem_free(t->sni);
    mem_free(t);
}

// the error callback, as lwIP gives it: the pcb has gone (it is freed first)
static void tcp_gone(uw_tcp_t *t, err_t err)
{
    tcp_err_fn errf = t->pcb.errf;
    void *arg = t->pcb.callback_arg;
    tcp_free(t);
    if (errf)
        errf(arg, err);
}

struct tcp_pcb *tcp_new_ip_type(u8_t type)
{
    (void)type;
    uw_tcp_t *t = mem_calloc(1, sizeof(uw_tcp_t));
    if (t == NULL)
        return NULL;
    t->pcb.state = CLOSED;
    t->pcb.mss = TCP_MSS;
    t->pcb.prio = TCP_PRIO_NORMAL;
    t->pcb.pollinterval = 4;
    return &t->pcb;
}

struct tcp_pcb *tcp_new(void)
{
    return tcp_new_ip_type(IPADDR_TYPE_V4);
}

void tcp_arg(struct tcp_pcb *pcb, void *arg)
{
    if (pcb)
        pcb->callback_arg = arg;
}
void tcp_recv(struct tcp_pcb *pcb, tcp_recv_fn recv)
{
    if (pcb)
        pcb->recv = recv;
}
void tcp_sent(struct tcp_pcb *pcb, tcp_sent_fn sent)
{
    if (pcb)
        pcb->sent = sent;
}
void tcp_err(struct tcp_pcb *pcb, tcp_err_fn err)
{
    if (pcb)
        pcb->errf = err;
}
void tcp_poll(struct tcp_pcb *pcb, tcp_poll_fn poll, u8_t interval)
{
    if (pcb)
        pcb->poll = poll, pcb->pollinterval = interval;
}
void tcp_accept(struct tcp_pcb *pcb, tcp_accept_fn accept)
{
    if (pcb)
        ((uw_tcp_t *)pcb)->accept = accept;
}
void tcp_setprio(struct tcp_pcb *pcb, u8_t prio)
{
    if (pcb)
        pcb->prio = prio;
}

err_t tcp_bind(struct tcp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port)
{
    (void)ipaddr;
    pcb->local_port = port;
    return ERR_OK;
}

struct tcp_pcb *tcp_listen_with_backlog_and_err(struct tcp_pcb *pcb, u8_t backlog, err_t *err)
{
    uw_tcp_t *t = (uw_tcp_t *)pcb;
    int s = sock_new(K_TCP, t);
    uint8_t b[3] = {(uint8_t)pcb->local_port, (uint8_t)(pcb->local_port >> 8), backlog};
    if (!s || !uw_send(UW_TCP_LISTEN, s, b, 3, NULL, 0, NULL, 0))
    {
        if (s)
            socks[s].kind = K_FREE;
        if (err)
            *err = ERR_MEM;
        return NULL;
    }
    t->sock = s;
    t->listening = 1;
    t->backlog = backlog;
    pcb->state = LISTEN;
    if (err)
        *err = ERR_OK;
    return pcb;
}

struct tcp_pcb *tcp_listen_with_backlog(struct tcp_pcb *pcb, u8_t backlog)
{
    return tcp_listen_with_backlog_and_err(pcb, backlog, NULL);
}

// connected is called when the adapter is connected, and over TLS when it has done the handshake too
err_t tcp_connect(struct tcp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port, tcp_connected_fn connected)
{
    uw_tcp_t *t = (uw_tcp_t *)pcb;
    int s = sock_new(K_TCP, t);
    uint8_t b[15 + 255];
    uint16_t hl = 6;
    if (!s)
        return ERR_MEM;
    put_ip(b, ipaddr);
    b[4] = (uint8_t)port;
    b[5] = port >> 8;
    if (t->tls)
    { // the configuration, the time (for the certificates' dates: net/WiFi.c's, as mbedTLS has it here) and the name
        long long utc = picomite_mbedtls_time(NULL);
        b[6] = t->tls;
        memcpy(b + 7, &utc, 8);
        hl = 15;
        if (t->sni)
        {
            size_t l = strlen(t->sni);
            memcpy(b + 15, t->sni, l);
            hl += l;
        }
    }
    if (!uw_send(UW_TCP_CONNECT, s, b, hl, NULL, 0, NULL, 0))
    {
        socks[s].kind = K_FREE;
        return ERR_IF;
    }
    t->sock = s;
    ip_addr_copy(pcb->remote_ip, *ipaddr);
    pcb->remote_port = port;
    pcb->connected = connected;
    pcb->state = SYN_SENT;
    return ERR_OK;
}

// lwIP's tcp_write, one message at a time: never more than the adapter's send buffer has room for (TCP_SENT gives back)
err_t tcp_write(struct tcp_pcb *pcb, const void *dataptr, u16_t len, u8_t apiflags)
{
    (void)apiflags; // (copied at once, always)
    uw_tcp_t *t = (uw_tcp_t *)pcb;
    if (pcb->state != ESTABLISHED && pcb->state != CLOSE_WAIT)
        return ERR_CONN;
    if (len > pcb->snd_buf)
        return ERR_MEM;
    for (u16_t off = 0; off < len; off += USBWIFI_DATA_MAX)
    {
        u16_t n = len - off < USBWIFI_DATA_MAX ? len - off : USBWIFI_DATA_MAX;
        if (!uw_send(UW_TCP_WRITE, t->sock, NULL, 0, (const uint8_t *)dataptr + off, n, NULL, 0))
            return off ? ERR_OK : ERR_MEM; // (what went counts: the adapter has it)
        pcb->snd_buf -= n;
    }
    return ERR_OK;
}

err_t tcp_output(struct tcp_pcb *pcb)
{
    (void)pcb; // (each write went at once)
    return ERR_OK;
}

static void recved_flush(uw_tcp_t *t)
{
    if (t->recved && t->sock)
    {
        uint8_t b[2] = {(uint8_t)t->recved, (uint8_t)(t->recved >> 8)};
        if (uw_send_now(UW_TCP_RECVED, t->sock, b, 2)) // (else at the next poll)
            t->recved = 0;
    }
}

void tcp_recved(struct tcp_pcb *pcb, u16_t len)
{
    uw_tcp_t *t = (uw_tcp_t *)pcb;
    t->recved += len;
    if (t->recved >= 2 * TCP_MSS)
        recved_flush(t); // (else with the next poll: fewer, larger window updates)
}

err_t tcp_close(struct tcp_pcb *pcb)
{
    uw_tcp_t *t = (uw_tcp_t *)pcb;
    if (t->sock)
    {
        /* What the program has taken is told first, and waited for (not recved_flush, which leaves it for the next poll if
           the last message has not gone): the adapter's lwIP answers a close with data it thinks unread by resetting the
           connection, and what it had not sent yet was lost. A WEB TCP SEND of 6,000 bytes and then WEB TCP CLOSE lost its
           end about half the time (30 December 2026). */
        if (t->recved)
        {
            uint8_t b[2] = {(uint8_t)t->recved, (uint8_t)(t->recved >> 8)};
            uw_send(UW_TCP_RECVED, t->sock, b, 2, NULL, 0, NULL, 0);
            t->recved = 0;
        }
        uw_send(UW_TCP_CLOSE, t->sock, NULL, 0, NULL, 0, NULL, 0);
    }
    tcp_free(t); // (the adapter finishes sending: nothing more is said about it here)
    return ERR_OK;
}

err_t tcp_shutdown(struct tcp_pcb *pcb, int shut_rx, int shut_tx)
{
    if (shut_tx)
        return tcp_close(pcb);
    (void)shut_rx;
    return ERR_OK;
}

void tcp_abort(struct tcp_pcb *pcb)
{
    uw_tcp_t *t = (uw_tcp_t *)pcb;
    if (t->sock)
        uw_send(UW_TCP_ABORT, t->sock, NULL, 0, NULL, 0, NULL, 0);
    tcp_gone(t, ERR_ABRT);
}

err_t tcp_tcp_get_tcp_addrinfo(struct tcp_pcb *pcb, int local, ip_addr_t *addr, u16_t *port)
{
    if (local)
    {
        if (addr)
            ip_addr_copy(*addr, cyw43_state.netif[CYW43_ITF_STA].ip_addr);
        if (port)
            *port = pcb->local_port;
    }
    else
    {
        if (addr)
            ip_addr_copy(*addr, pcb->remote_ip);
        if (port)
            *port = pcb->remote_port;
    }
    return ERR_OK;
}

// data for the program: its recv callback, or kept (refused_data) until it takes it
static void tcp_deliver(uw_tcp_t *t, struct pbuf *p)
{
    if (t->pcb.refused_data)
    {
        pbuf_cat(t->pcb.refused_data, p); // (behind what it has not yet taken)
        return;
    }
    err_t r = t->pcb.recv ? t->pcb.recv(t->pcb.callback_arg, &t->pcb, p, ERR_OK) : (pbuf_free(p), ERR_OK);
    if (r == ERR_ABRT)
        return; // (the program aborted it: t has gone)
    if (r != ERR_OK)
        t->pcb.refused_data = p;
}

// what was refused, again; then the close it came before
static void tcp_retry(uw_tcp_t *t)
{
    if (t->pcb.refused_data)
    {
        struct pbuf *p = t->pcb.refused_data;
        t->pcb.refused_data = NULL;
        err_t r = t->pcb.recv ? t->pcb.recv(t->pcb.callback_arg, &t->pcb, p, ERR_OK) : (pbuf_free(p), ERR_OK);
        if (r == ERR_ABRT)
            return;
        if (r != ERR_OK)
        {
            t->pcb.refused_data = p;
            return;
        }
    }
    if (t->fin)
    {
        t->fin = 0;
        t->pcb.state = CLOSE_WAIT;
        if (t->pcb.recv)
            t->pcb.recv(t->pcb.callback_arg, &t->pcb, NULL, ERR_OK);
    }
}

/* ---- TLS, on the adapter: lwIP's altcp_tls calls and mbedTLS's two, for net/WiFi.c, MMTCPclient.c and MQTT. A
   configuration is a number on the adapter (UW_TLS_CA: 1 to UW_TLS_CONFIGS-1) with the certificates it checks a server
   against, sent in pieces. A configuration without certificates is made again if the adapter starts again; one with them
   is not (their text is not kept here), and a connection made with it is then refused there. ---- */
struct altcp_tls_config
{
    uint8_t id;
    uint8_t has_ca;
    uint8_t lost;           // its certificates have gone with an adapter that started again: WEB TLS CA again
    int8_t authmode;        // what mbedtls_ssl_conf_authmode set, or -1
    volatile int8_t answer; // the adapter's (UW_TLS_CA_RESULT): -1 not yet, 0 refused, 1 made
};

static bool tls_send_ca(struct altcp_tls_config *c, const u8_t *ca, size_t len)
{
    size_t off = 0;
    c->answer = -1;
    do
    {
        uint16_t n = len - off < USBWIFI_DATA_MAX - 1 ? (uint16_t)(len - off) : USBWIFI_DATA_MAX - 1;
        uint8_t flags = (off == 0 ? 1 : 0) | (off + n >= len ? 2 : 0);
        if (!uw_send(UW_TLS_CA, c->id, &flags, 1, ca ? ca + off : NULL, n, NULL, 0))
            return false;
        off += n;
    } while (off < len);
    if (c->authmode >= 0)
    {
        uint8_t m = (uint8_t)c->authmode;
        uw_send(UW_TLS_AUTH, c->id, &m, 1, NULL, 0, NULL, 0);
    }
    return true;
}

// the configurations without certificates, made again on an adapter that has lost them
static void tls_resend(void)
{
    for (int i = 1; i < UW_TLS_CONFIGS; i++)
        if (tls_cfgs[i] && !tls_cfgs[i]->has_ca)
            tls_send_ca(tls_cfgs[i], NULL, 0);
        else if (tls_cfgs[i])
            tls_cfgs[i]->lost = 1; // (their text is not kept here)
}

// net/WiFi.c: its shared configuration's certificates have gone with the adapter
bool usbwifi_tls_config_lost(struct altcp_tls_config *conf)
{ // (only the adapter's are this struct: the radio chip's are mbedTLS's)
    return ADAPTER_MODE && conf != NULL && conf->lost;
}

void altcp_tls_free_config(struct altcp_tls_config *conf)
{
    if (conf == NULL)
        return;
    if (conf->id < UW_TLS_CONFIGS && tls_cfgs[conf->id] == conf)
    {
        tls_cfgs[conf->id] = NULL;
        uw_send(UW_TLS_FREE, conf->id, NULL, 0, NULL, 0, NULL, 0); // (the adapter keeps it while a connection uses it)
    }
    mem_free(conf);
}

/* ca: PEM certificates with the zero after them counted in ca_len, or DER; NULL: none (no check). With certificates the
   adapter's answer is waited for (WEB TLS CA: a command), and NULL returned if it refused them. */
struct altcp_tls_config *altcp_tls_create_config_client(const u8_t *ca, size_t ca_len)
{
    int id;
    for (id = 1; id < UW_TLS_CONFIGS && tls_cfgs[id]; id++)
        ;
    if (id == UW_TLS_CONFIGS || !ready)
        return NULL;
    struct altcp_tls_config *c = mem_calloc(1, sizeof(struct altcp_tls_config));
    if (c == NULL)
        return NULL;
    c->id = (uint8_t)id;
    c->has_ca = ca != NULL && ca_len != 0;
    c->authmode = -1;
    tls_cfgs[id] = c;
    if (!tls_send_ca(c, c->has_ca ? ca : NULL, c->has_ca ? ca_len : 0))
    {
        altcp_tls_free_config(c);
        return NULL;
    }
    if (c->has_ca && poll_depth == 0)
    {
        uint32_t t0 = time_us_32();
        while (c->answer < 0 && ready && time_us_32() - t0 < 10000000)
            __wrap_cyw43_arch_poll();
        if (c->answer != 1)
        {
            altcp_tls_free_config(c);
            return NULL;
        }
    }
    return c;
}

// the configuration's first field is mbedTLS's on a PicoMite with TLS of its own (net/WiFi.c, misc/LoaderNet.c)
void mbedtls_ssl_conf_authmode(mbedtls_ssl_config *conf, int authmode)
{
    struct altcp_tls_config *c = (struct altcp_tls_config *)conf;
    if (c == NULL || c->id >= UW_TLS_CONFIGS || tls_cfgs[c->id] != c)
        return;
    c->authmode = (int8_t)authmode;
    uint8_t m = (uint8_t)authmode;
    uw_send(UW_TLS_AUTH, c->id, &m, 1, NULL, 0, NULL, 0);
}

// a TCP connection, made TLS on the adapter when it connects (lwIP's altcp_tls_new, altcp_alloc.c, calls this)
struct altcp_pcb *altcp_tls_wrap(struct altcp_tls_config *config, struct altcp_pcb *inner_pcb)
{
    if (inner_pcb == NULL || config == NULL || config->lost || ((uw_tcp_t *)inner_pcb->state)->pcb.state != CLOSED)
        return NULL; // (made TLS before it connects, only; not with certificates an adapter has lost)
    ((uw_tcp_t *)inner_pcb->state)->tls = config->id;
    return inner_pcb;
}

// "mbedTLS's context": the connection, for mbedtls_ssl_set_hostname
void *altcp_tls_context(struct altcp_pcb *conn)
{
    return conn ? conn->state : NULL;
}

int mbedtls_ssl_set_hostname(mbedtls_ssl_context *ssl, const char *hostname)
{
    uw_tcp_t *t = (uw_tcp_t *)ssl;
    if (t == NULL)
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    if (t->sni)
        mem_free(t->sni);
    t->sni = NULL;
    if (hostname == NULL)
        return 0;
    size_t l = strlen(hostname);
    if (l > 255)
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    if ((t->sni = mem_malloc(l + 1)) == NULL)
        return MBEDTLS_ERR_SSL_ALLOC_FAILED;
    memcpy(t->sni, hostname, l + 1);
    return 0;
}

/* ---- UDP ---- */
struct udp_pcb *udp_new_ip_type(u8_t type)
{
    (void)type;
    uw_udp_t *u = mem_calloc(1, sizeof(uw_udp_t));
    return u ? &u->pcb : NULL;
}

struct udp_pcb *udp_new(void)
{
    return udp_new_ip_type(IPADDR_TYPE_V4);
}

static bool udp_open(uw_udp_t *u)
{
    if (u->opened)
        return true;
    int s = sock_new(K_UDP, u);
    uint8_t b[3] = {(uint8_t)u->pcb.local_port, (uint8_t)(u->pcb.local_port >> 8), 1};
    if (!s || !uw_send(UW_UDP_OPEN, s, b, 3, NULL, 0, NULL, 0))
    {
        if (s)
            socks[s].kind = K_FREE;
        return false;
    }
    u->sock = s;
    u->opened = 1;
    return true;
}

err_t udp_bind(struct udp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port)
{
    (void)ipaddr;
    pcb->local_port = port;
    return udp_open((uw_udp_t *)pcb) ? ERR_OK : ERR_MEM;
}

err_t udp_connect(struct udp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port)
{
    ip_addr_copy(pcb->remote_ip, *ipaddr);
    pcb->remote_port = port;
    return ERR_OK;
}

void udp_disconnect(struct udp_pcb *pcb)
{
    ip_addr_set_any(false, &pcb->remote_ip);
    pcb->remote_port = 0;
}

void udp_recv(struct udp_pcb *pcb, udp_recv_fn recv, void *recv_arg)
{
    pcb->recv = recv;
    pcb->recv_arg = recv_arg;
}

err_t udp_sendto(struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *dst_ip, u16_t dst_port)
{
    uw_udp_t *u = (uw_udp_t *)pcb;
    uint8_t b[6];
    if (p->tot_len > USBWIFI_DATA_MAX || !udp_open(u))
        return ERR_MEM;
    put_ip(b, dst_ip);
    b[4] = (uint8_t)dst_port;
    b[5] = dst_port >> 8;
    return uw_send(UW_UDP_SENDTO, u->sock, b, 6, NULL, p->tot_len, p, 0) ? ERR_OK : ERR_IF;
}

err_t udp_send(struct udp_pcb *pcb, struct pbuf *p)
{
    return udp_sendto(pcb, p, &pcb->remote_ip, pcb->remote_port);
}

void udp_remove(struct udp_pcb *pcb)
{
    uw_udp_t *u = (uw_udp_t *)pcb;
    if (u->opened)
    {
        uw_send(UW_UDP_CLOSE, u->sock, NULL, 0, NULL, 0, NULL, 0);
        socks[u->sock].kind = K_FREE;
        socks[u->sock].p = NULL;
    }
    mem_free(u);
}

/* ---- raw (ICMP, for WEB PING) ---- */
struct raw_pcb *raw_new(u8_t proto)
{
    uw_raw_t *r = mem_calloc(1, sizeof(uw_raw_t));
    if (r == NULL)
        return NULL;
    int s = sock_new(K_RAW, r);
    if (!s || !uw_send(UW_RAW_OPEN, s, &proto, 1, NULL, 0, NULL, 0))
    {
        if (s)
            socks[s].kind = K_FREE;
        mem_free(r);
        return NULL;
    }
    r->sock = s;
    r->pcb.protocol = proto;
    return &r->pcb;
}

err_t raw_bind(struct raw_pcb *pcb, const ip_addr_t *ipaddr)
{
    (void)pcb, (void)ipaddr;
    return ERR_OK;
}

void raw_recv(struct raw_pcb *pcb, raw_recv_fn recv, void *recv_arg)
{
    pcb->recv = recv;
    pcb->recv_arg = recv_arg;
}

err_t raw_sendto(struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *ipaddr)
{
    uint8_t b[4];
    if (p->tot_len > USBWIFI_DATA_MAX)
        return ERR_MEM;
    put_ip(b, ipaddr);
    return uw_send(UW_RAW_SENDTO, ((uw_raw_t *)pcb)->sock, b, 4, NULL, p->tot_len, p, 0) ? ERR_OK : ERR_IF;
}

void raw_remove(struct raw_pcb *pcb)
{
    uw_raw_t *r = (uw_raw_t *)pcb;
    uw_send(UW_RAW_CLOSE, r->sock, NULL, 0, NULL, 0, NULL, 0);
    socks[r->sock].kind = K_FREE;
    socks[r->sock].p = NULL;
    mem_free(r);
}

/* ---- DNS: on the adapter ---- */

err_t dns_gethostbyname(const char *hostname, ip_addr_t *addr, dns_found_callback found, void *callback_arg)
{
    if (ipaddr_aton(hostname, addr))
        return ERR_OK; // (an address already)
    for (int i = 0; i < 4; i++)
        if (dns_wait[i].found == NULL)
        {
            if (!uw_send(UW_DNS, i, NULL, 0, hostname, strlen(hostname), NULL, 0))
                return ERR_IF;
            dns_wait[i].found = found;
            dns_wait[i].arg = callback_arg;
            strncpy(dns_wait[i].name, hostname, sizeof(dns_wait[i].name) - 1);
            return ERR_INPROGRESS;
        }
    return ERR_MEM;
}

const ip_addr_t *dns_getserver(u8_t numdns)
{
    (void)numdns;
    return &dns_server;
}

void dns_setserver(u8_t numdns, const ip_addr_t *dnsserver)
{
    (void)numdns;
    if (dnsserver)
        ip_addr_copy(dns_server, *dnsserver);
}

/* ---- the interface: its addresses are the adapter's (DHCP there), and a fixed one is set there ---- */
static void ip_config(const ip4_addr_t *ip, const ip4_addr_t *mask, const ip4_addr_t *gw)
{
    uint8_t b[16] = {0};
    if (ip)
    {
        uint32_t v[4] = {ip4_addr_get_u32(ip), mask ? ip4_addr_get_u32(mask) : 0, gw ? ip4_addr_get_u32(gw) : 0,
                         ip4_addr_get_u32(ip_2_ip4(&dns_server))};
        memcpy(b, v, 16);
    }
    memcpy(ip_cfg, b, 16);
    ip_cfg_given = true;
    uw_send(UW_IP_CONFIG, 0, b, 16, NULL, 0, NULL, 0);
}

void netif_set_addr(struct netif *netif, const ip4_addr_t *ipaddr, const ip4_addr_t *netmask, const ip4_addr_t *gw)
{
    ip_addr_set_ip4_u32(&netif->ip_addr, ip4_addr_get_u32(ipaddr));
    ip_addr_set_ip4_u32(&netif->netmask, ip4_addr_get_u32(netmask));
    ip_addr_set_ip4_u32(&netif->gw, ip4_addr_get_u32(gw));
    ip_config(ipaddr, netmask, gw);
}

err_t dhcp_start(struct netif *netif)
{
    (void)netif;
    ip_config(NULL, NULL, NULL);
    return ERR_OK;
}

void dhcp_stop(struct netif *netif)
{
    (void)netif; // (the fixed address that follows, netif_set_addr, stops the adapter's DHCP)
}

#ifndef USBWIFI_DUAL // (the PC3 build has lwIP's own core, which the radio chip uses: its timers, lock and start are lwIP's)
void dhcp_set_struct(struct netif *netif, struct dhcp *dhcp)
{
    (void)netif, (void)dhcp;
}

void dhcp_network_changed_link_up(struct netif *netif)
{
    (void)netif;
}

struct netif *netif_list, *netif_default;
struct tcp_pcb *tcp_active_pcbs, *tcp_tw_pcbs; // (named by lwIP's timeouts.c; the connections are the adapter's)

// named by net/WiFi.c's wrap (--wrap=cyw43_cb_process_ethernet): the frames are the adapter's, so never called
void cyw43_cb_process_ethernet(void *cb_data, int itf, size_t len, const uint8_t *buf)
{
    (void)cb_data, (void)itf, (void)len, (void)buf;
}

// lwIP's cyclic timers are the adapter's: never run here (sys_timeouts_init is not called), but named by timeouts.c
void tcp_tmr(void) {}
void etharp_tmr(void) {}
void dhcp_coarse_tmr(void) {}
void dhcp_fine_tmr(void) {}
void dns_tmr(void) {}
void ip_reass_tmr(void) {}
void igmp_tmr(void) {}
void acd_tmr(void) {}

// lwIP's lock: one thread, and nothing of lwIP's in an interrupt
sys_prot_t sys_arch_protect(void)
{
    return 0;
}

void sys_arch_unprotect(sys_prot_t pval)
{
    (void)pval;
}

u32_t sys_now(void)
{
    return to_ms_since_boot(get_absolute_time());
}

void lwip_init(void)
{
    static bool done;
    if (done)
        return;
    done = true;
    mem_init();
    memp_init();
}
#endif

/* ---- a message from the adapter ---- */
static void set_netif(const uint8_t *b) // up, ip, mask, gw, dns
{
    struct netif *n = &cyw43_state.netif[CYW43_ITF_STA];
    get_ip(&n->ip_addr, b + 1);
    get_ip(&n->netmask, b + 5);
    get_ip(&n->gw, b + 9);
    ip_addr_t d;
    get_ip(&d, b + 13);
    if (!ip_addr_isany_val(d))
        ip_addr_copy(dns_server, d);
    if (b[0])
        n->flags |= NETIF_FLAG_LINK_UP;
    else
        n->flags &= ~NETIF_FLAG_LINK_UP;
}

static void uw_message(const uint8_t *m, uint16_t len)
{
    if (len < 2)
        return;
    uint8_t type = m[0], s = m[1];
    const uint8_t *d = m + 2;
    uint16_t n = len - 2;
    uw_tcp_t *t = tcp_of(s);
    switch (type)
    {
    case UW_TCP_CONNECTED:
        if (t && n >= 4 && t->pcb.state == SYN_SENT)
        {
            t->pcb.state = ESTABLISHED;
            t->pcb.local_port = le16(d);
            t->pcb.snd_buf = le16(d + 2);
            if (t->pcb.connected && t->pcb.connected(t->pcb.callback_arg, &t->pcb, ERR_OK) != ERR_OK)
                return; // (the program has closed or aborted it)
        }
        break;
    case UW_TCP_ACCEPT:
        if (n >= 11 && s >= UW_FIRST_ACCEPTED && s < UW_SOCKS)
        {
            uw_tcp_t *l = tcp_of(d[0]);
            struct tcp_pcb *np = tcp_new();
            if (l == NULL || !l->listening || l->accept == NULL || np == NULL || socks[s].kind != K_FREE)
            {
                if (np)
                    mem_free(np);
                uw_send(UW_TCP_ABORT, s, NULL, 0, NULL, 0, NULL, 0);
                break;
            }
            uw_tcp_t *nt = (uw_tcp_t *)np;
            nt->sock = s;
            socks[s].kind = K_TCP;
            socks[s].p = nt;
            get_ip(&np->remote_ip, d + 1);
            np->remote_port = le16(d + 5);
            np->local_port = le16(d + 7);
            np->snd_buf = le16(d + 9);
            np->state = ESTABLISHED;
            np->callback_arg = l->pcb.callback_arg; // (as lwIP: the listener's, until the program sets its own)
            if (l->accept(l->pcb.callback_arg, np, ERR_OK) != ERR_OK && tcp_of(s) == nt)
                tcp_abort(np);
        }
        break;
    case UW_TCP_DATA:
        if (t && n)
        {
            struct pbuf *p = pbuf_alloc(PBUF_RAW, n, PBUF_RAM);
            if (p == NULL)
            { // (no room here: the connection cannot go on, as the adapter has let this go)
                uw_send(UW_TCP_ABORT, s, NULL, 0, NULL, 0, NULL, 0);
                tcp_gone(t, ERR_MEM);
                break;
            }
            pbuf_take(p, d, n);
            tcp_deliver(t, p);
        }
        break;
    case UW_TCP_SENT:
        if (t && n >= 2)
        {
            u16_t k = le16(d);
            t->pcb.snd_buf += k;
            if (t->pcb.sent)
                t->pcb.sent(t->pcb.callback_arg, &t->pcb, k);
        }
        break;
    case UW_TCP_FIN:
        if (t)
        {
            t->fin = 1;
            if (!t->pcb.refused_data)
                tcp_retry(t);
        }
        break;
    case UW_TCP_ERR:
        if (t && n >= 1)
            tcp_gone(t, (err_t)(int8_t)d[0]);
        break;
    case UW_UDP_DATA:
        if (n >= 6 && s < UW_SOCKS && socks[s].kind == K_UDP)
        {
            uw_udp_t *u = socks[s].p;
            struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, n - 6, PBUF_RAM);
            if (p == NULL)
                break;
            pbuf_take(p, d + 6, n - 6);
            ip_addr_t a;
            get_ip(&a, d);
            if (u->pcb.recv)
                u->pcb.recv(u->pcb.recv_arg, &u->pcb, p, &a, le16(d + 4));
            else
                pbuf_free(p);
        }
        break;
    case UW_RAW_DATA:
        if (n >= 4 && s < UW_SOCKS && socks[s].kind == K_RAW)
        {
            uw_raw_t *r = socks[s].p;
            struct pbuf *p = pbuf_alloc(PBUF_RAW, n - 4, PBUF_RAM);
            if (p == NULL)
                break;
            pbuf_take(p, d + 4, n - 4);
            ip_addr_t a;
            get_ip(&a, d);
            if (!(r->pcb.recv && r->pcb.recv(r->pcb.recv_arg, &r->pcb, p, &a)))
                pbuf_free(p);
        }
        break;
    case UW_DNS_RESULT:
        if (n >= 5 && s < 4 && dns_wait[s].found)
        {
            dns_found_callback f = dns_wait[s].found;
            dns_wait[s].found = NULL;
            ip_addr_t a;
            get_ip(&a, d + 1);
            f(dns_wait[s].name, d[0] ? &a : NULL, dns_wait[s].arg);
        }
        break;
    case UW_NETIF:
        if (n >= 17)
            set_netif(d);
        break;
    case UW_TLS_CA_RESULT:
        if (n >= 1 && s < UW_TLS_CONFIGS && tls_cfgs[s])
            tls_cfgs[s]->answer = d[0] ? 1 : 0;
        break;
    }
}

/* ---- cyw43_arch, on the adapter ---- */
static void sta_start(void)
{
    struct netif *n = &cyw43_state.netif[CYW43_ITF_STA];
    if (sta_on)
        return;
    n->flags |= NETIF_FLAG_UP | NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    n->mtu = 1500;
    n->hwaddr_len = 6;
    n->name[0] = 'w';
    n->name[1] = '0';
    if (n->hostname == NULL)
        n->hostname = CYW43_HOST_NAME;
    netif_list = netif_default = n;
    cyw43_state.itf_state |= 1 << CYW43_ITF_STA;
    sta_on = true;
}

/* ---- the adapter going and coming back (a restart, a replug, or another put in its place) ----
   When it goes, what was open on it has gone with it: each TCP connection is ended as a reset ends one (the program's
   error callback, ERR_ABRT), a DNS question answered with no address, and the link is down. Listeners, UDP and raw
   sockets are kept: they are the PicoMite's (WEB TCP SERVER, TFTP, ping), set up once at the start. When an adapter comes
   back it is set up again as the last was: a UW_RESET with a new epoch, the host name, the kept sockets with their
   numbers, the network last joined (not one left with cyw43_wifi_leave), a static address once the link is up, and
   the TLS configurations without certificates (tls_resend; those with them are lost: WEB TLS CA again). */

static void adapter_went(void)
{
    for (int s = 1; s < UW_SOCKS; s++)
    {
        uw_tcp_t *t = tcp_of(s);
        if (t && !t->listening)
            tcp_gone(t, ERR_ABRT);
    }
    for (int i = 0; i < (int)(sizeof(dns_wait) / sizeof(dns_wait[0])); i++)
        if (dns_wait[i].found)
        {
            dns_found_callback f = dns_wait[i].found;
            dns_wait[i].found = NULL;
            f(dns_wait[i].name, NULL, dns_wait[i].arg);
        }
    uint8_t b[17] = {0};
    set_netif(b);
}

static void adapter_back(void)
{
    uw_restart(true);
    uw_send(UW_RESET, 0, &rx_epoch, 1, NULL, 0, NULL, 0);
    tls_lost = true;
    if (!sta_on)
        return; // (the Wi-Fi was not started: nothing of it to set up)
    const char *h = cyw43_state.netif[CYW43_ITF_STA].hostname;
    if (h)
        uw_send(UW_HOSTNAME, 0, NULL, 0, h, strlen(h), NULL, 0);
    for (int s = 1; s < UW_SOCKS; s++)
    {
        if (socks[s].kind == K_TCP && ((uw_tcp_t *)socks[s].p)->listening)
        {
            uw_tcp_t *t = socks[s].p;
            uint8_t b[3] = {(uint8_t)t->pcb.local_port, (uint8_t)(t->pcb.local_port >> 8), t->backlog};
            uw_send(UW_TCP_LISTEN, s, b, 3, NULL, 0, NULL, 0);
        }
        else if (socks[s].kind == K_UDP && ((uw_udp_t *)socks[s].p)->opened)
        {
            uw_udp_t *u = socks[s].p;
            uint8_t b[3] = {(uint8_t)u->pcb.local_port, (uint8_t)(u->pcb.local_port >> 8), 1};
            uw_send(UW_UDP_OPEN, s, b, 3, NULL, 0, NULL, 0);
        }
        else if (socks[s].kind == K_RAW)
        {
            uint8_t proto = ((uw_raw_t *)socks[s].p)->pcb.protocol;
            uw_send(UW_RAW_OPEN, s, &proto, 1, NULL, 0, NULL, 0);
        }
    }
    if (join_wanted)
    {
        join_result = CYW43_LINK_JOIN;
        join_seen = false;
        if (control(USBWIFI_REQ_JOIN, false, &last_join, sizeof(last_join), 1000) >= 0)
            join_count = status_count;
        ip_cfg_due = ip_cfg_given && (ip_cfg[0] | ip_cfg[1] | ip_cfg[2] | ip_cfg[3]); // (a static address)
    }
}

void cyw43_arch_poll(void)
{ // (net/WiFi.c's __wrap_cyw43_arch_poll comes first, by the linker's --wrap)
    poll_depth++;
    USBTask();
    if (in_ready)
    {
        take_ntb();
        in_ready = false;
        in_listen();
    }
    if (went)
    {
        went = false;
        adapter_went();
    }
    if (ready && came_back)
    {
        came_back = false;
        adapter_back();
    }
    if (ip_cfg_due && ready && status.link == USBWIFI_LINK_JOINING && status_count > join_count + 1)
    {
        ip_cfg_due = false;
        uw_send(UW_IP_CONFIG, 0, ip_cfg, 16, NULL, 0, NULL, 0);
    }
    background();
    if (ready && tls_lost)
    {
        tls_lost = false;
        tls_resend();
    }
    if (ready && status_count)
    { // the link and the address, from the adapter's status, as its NETIF messages may have been missed
        uint8_t b[17] = {status.link == USBWIFI_LINK_JOINING}; // (joined: cyw43_wifi_link_status's CYW43_LINK_JOIN)
        memcpy(b + 1, status.ip, 4);
        memcpy(b + 5, status.mask, 4);
        memcpy(b + 9, status.gw, 4);
        memcpy(b + 13, status.dns, 4);
        set_netif(b);
    }
    uint32_t now = sys_now();
    if (now != poll_last_ms)
    { // the sockets: data refused before, window updates, and the programs' poll callbacks
        poll_last_ms = now;
        if (ready && rx_expect != ack_sent)
            uw_ack(false);
        for (int s = 1; s < UW_SOCKS; s++)
        {
            uw_tcp_t *t = tcp_of(s);
            if (t == NULL || t->listening)
                continue;
            if (t->pcb.refused_data || t->fin)
                tcp_retry(t);
            if ((t = tcp_of(s)) == NULL)
                continue;
            recved_flush(t);
            if (t->pcb.poll && now - t->poll_ms >= 500u * t->pcb.pollinterval)
            {
                t->poll_ms = now;
                t->pcb.poll(t->pcb.callback_arg, &t->pcb);
            }
        }
    }
    sys_check_timeouts();
    poll_depth--;
}

int cyw43_arch_init(void)
{
    return cyw43_arch_init_with_country(CYW43_COUNTRY_WORLDWIDE);
}

/* The radio's start: the adapter must be there, and is not waited for (Peter, 18 December 2026: "Don't wait for the
   wifi on boot, set a timer and try 5 seconds later. That way a board without the wifi connected will start up
   immediately"). USB devices come a second or two after the PicoMite has started, behind a hub, so at boot it is
   usually not ready yet: the boot then looks again 5 s later (UsbWifiLook, net/WiFi.c), which calls usbwifi_start. */
int cyw43_arch_init_with_country(uint32_t country)
{
    country_code = country;
#ifndef USBWIFI_DUAL
    lwip_init(); // (the PC3 build: usbwifi_take started it)
#endif
    return usbwifi_start();
}

// the adapter, if it is ready, taken into use: every socket it may still have from before is closed
int usbwifi_start(void)
{
    if (!ADAPTER_MODE || !ready)
        return PICO_ERROR_NO_DATA;
    uw_restart(true); // (a new epoch: what the adapter sent before the reset is not taken)
    uw_send(UW_RESET, 0, &rx_epoch, 1, NULL, 0, NULL, 0);
    tls_lost = true;
    return 0;
}

void cyw43_arch_deinit(void)
{
    for (int s = 1; s < UW_SOCKS; s++)
        if (socks[s].kind == K_TCP)
            tcp_gone(socks[s].p, ERR_ABRT);
    uw_restart(true); // (a new epoch: what the adapter sent before the reset is not taken)
    uw_send(UW_RESET, 0, &rx_epoch, 1, NULL, 0, NULL, 0);
    tls_lost = true;
    sta_on = false;
}

void cyw43_arch_enable_sta_mode(void)
{
    sta_start();
}

void cyw43_arch_disable_sta_mode(void)
{
    cyw43_arch_deinit();
}

int cyw43_wifi_pm(cyw43_t *self, uint32_t pm)
{
    (void)self, (void)pm;
    return 0;
}

// the adapter's view of the link, from its last status (background): JOINING until one has come since the join
int cyw43_wifi_link_status(cyw43_t *self, int itf)
{
    (void)self;
    if (itf != CYW43_ITF_STA || !ready)
        return CYW43_LINK_DOWN;
    if (status_count <= join_count + 1)
        return join_result;
    return status.link;
}

int cyw43_tcpip_link_status(cyw43_t *self, int itf)
{
    struct netif *n = &self->netif[itf];
    if (itf != CYW43_ITF_STA || !sta_on)
        return CYW43_LINK_DOWN;
    /* The adapter keeps its power, and its network, while this end restarts, and a join makes it leave and join again. Its
       address and its link were still the old ones for a second or so, and were taken for the new join's: "Connected" at
       once, and then nothing answered for 3 s (23 December 2026). So a join counts once a status from after it shows a
       signal, which the adapter gives as 0 while it is not joined. */
    if (!join_seen)
    {
        if (status_count <= join_count + 1 || !(status.rssi || status.channel))
            return cyw43_wifi_link_status(self, itf);
        join_seen = true;
    }
    if ((n->flags & (NETIF_FLAG_UP | NETIF_FLAG_LINK_UP)) == (NETIF_FLAG_UP | NETIF_FLAG_LINK_UP))
        return ip4_addr_isany_val(*netif_ip4_addr(n)) ? CYW43_LINK_NOIP : CYW43_LINK_UP;
    return cyw43_wifi_link_status(self, itf);
}

int cyw43_arch_wifi_connect_timeout_ms(const char *ssid, const char *pw, uint32_t auth, uint32_t timeout)
{
    usbwifi_join_t j = {0};
    (void)auth; // (the adapter takes WPA2 or WPA3 as the network has it, or an open one with no password)
    if (!ready)
        return PICO_ERROR_NO_DATA;
    sta_start();
    const char *h = cyw43_state.netif[CYW43_ITF_STA].hostname;
    if (h)
        uw_send(UW_HOSTNAME, 0, NULL, 0, h, strlen(h), NULL, 0);
    j.ssid_len = (uint8_t)strnlen(ssid, 32);
    memcpy(j.ssid, ssid, j.ssid_len);
    if (pw)
    {
        j.key_len = (uint8_t)strnlen(pw, 64);
        memcpy(j.key, pw, j.key_len);
    }
    j.country[0] = (char)(country_code & 0xFF);
    j.country[1] = (char)(country_code >> 8 & 0xFF);
    join_result = CYW43_LINK_JOIN;
    join_seen = false;
    last_join = j;
    join_wanted = true;
    if (control(USBWIFI_REQ_JOIN, false, &j, sizeof(j), 1000) < 0)
        return PICO_ERROR_CONNECT_FAILED;
    join_count = status_count;
    uint32_t t0 = time_us_32(), last = 0;
    while (time_us_32() - t0 < timeout * 1000u)
    {
        __wrap_cyw43_arch_poll();
        if (time_us_32() - last > 200000)
        {
            last = time_us_32();
            int s = cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA);
            if (s == CYW43_LINK_BADAUTH)
                return PICO_ERROR_BADAUTH;
            if (s == CYW43_LINK_NONET || s == CYW43_LINK_FAIL)
                return PICO_ERROR_CONNECT_FAILED;
        }
        if (cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP)
            return 0;
    }
    return PICO_ERROR_TIMEOUT;
}

int cyw43_wifi_leave(cyw43_t *self, int itf)
{
    (void)self, (void)itf;
    join_wanted = false;
    return control(USBWIFI_REQ_LEAVE, false, NULL, 0, 500) < 0 ? -1 : 0;
}

int cyw43_wifi_get_rssi(cyw43_t *self, int32_t *rssi)
{
    (void)self;
    if (!ready || !status_count)
        return -1;
    *rssi = status.rssi;
    return 0;
}

int cyw43_ioctl(cyw43_t *self, uint32_t cmd, size_t len, uint8_t *buf, uint32_t iface)
{
    (void)self, (void)cmd, (void)len, (void)buf, (void)iface;
    return -1; // (the chip's own settings are not passed on)
}

/* The scan: started on the adapter, its results passed to the callback by the poll as they come (background) */
int cyw43_wifi_scan(cyw43_t *self, cyw43_wifi_scan_options_t *opts, void *env,
                    int (*result_cb)(void *, const cyw43_ev_scan_result_t *))
{
    (void)self, (void)opts;
    if (control(USBWIFI_REQ_SCAN, false, NULL, 0, 500) < 0)
        return -1;
    scan_cb = result_cb;
    scan_env = env;
    scan_given = 0;
    results.count = 0;
    scan_on = true;
    SCAN_STATE(1);
    results_ms = time_us_32();
    return 0;
}

#ifdef USBWIFI_DUAL
// the radio chip's GPIOs (its LED, VBUS sense) are not the adapter's to give: none here
void cyw43_arch_gpio_put(uint wl_gpio, bool value)
{
    (void)wl_gpio, (void)value;
}

bool cyw43_arch_gpio_get(uint wl_gpio)
{
    (void)wl_gpio;
    return false;
}

/* The adapter taken as the WiFi on a board without the radio chip (PicoMite.c, at the start: the platform says which
   board it is), or on a Pico Computer 3 whose chip did not answer. lwIP is started as the chip's start would have started it, with the async context the network code
   locks (cyw43_arch_lwip_begin), and the adapter's state is laid over the start of lwIP's PBUF_POOL, whose entries under
   it are first taken off the pool's free list, so that nothing is given them. From then on radioready is 2 and every
   network call is the adapter's (net/uw_dispatch.c). Once, at the start. */
_Static_assert(sizeof(uw_vars_t) + 8 <= PBUF_POOL_SIZE * (LWIP_MEM_ALIGN_SIZE(sizeof(struct pbuf)) +
                                                          LWIP_MEM_ALIGN_SIZE(PBUF_POOL_BUFSIZE)),
               "the USB Wi-Fi adapter's state does not fit in lwIP's PBUF_POOL");
void usbwifi_take(uint32_t country)
{
    if (radioready)
        return;
    async_context_t *ctx = cyw43_arch_async_context();
    if (!ctx)
        cyw43_arch_set_async_context(ctx = cyw43_arch_init_default_async_context());
    lwip_nosys_init(ctx); // (lwIP once: on a PC3 whose chip did not answer, the chip's start has begun it already)
    const struct memp_desc *d = memp_pools[MEMP_PBUF_POOL];
    const uint8_t *end = (const uint8_t *)UW + sizeof(uw_vars_t);
    for (struct memp **pp = d->tab; *pp != NULL;) // (its free list: every entry that starts below the state's end goes)
        if ((const uint8_t *)*pp < end)
            *pp = (*pp)->next;
        else
            pp = &(*pp)->next;
    uw_vars_clear();
    country_code = country;
    radioready = 2;
}

/* The adapter looked for again 5 s after the start (UsbWifiLook, net/WiFi.c), its time kept with its state: from the USB
   task (input/USBBluetooth.c's USBTask, after tuh_task), as the poll and CheckAbort that HDMIUSBWIFI looks from run
   from RAM and would have grown */
void UsbWifiLook(void); // (net/WiFi.c)
void usbwifi_service(void)
{
    if (ADAPTER_MODE && UW->look_at && time_us_64() >= UW->look_at)
        UsbWifiLook(); // (which ends the look first)
}

void usbwifi_look_at(uint64_t at)
{
    if (ADAPTER_MODE)
        UW->look_at = at;
}

bool usbwifi_looking(void)
{
    return ADAPTER_MODE && UW->look_at;
}
#else
bool cyw43_wifi_scan_active(cyw43_t *self)
{
    (void)self;
    return scan_on && ready;
}
#endif
