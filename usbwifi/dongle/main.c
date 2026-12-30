/***********************************************************************************************************************
PicoMite MMBasic

main.c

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
main.c - the USB Wi-Fi adapter: a Pico W (or Pico 2 W) that is the network for a PicoMite with a USB host and no radio of
its own (README.md, usbwifi_protocol.h).

The Pico W runs lwIP: the Wi-Fi interface, IP, ARP, DHCP, DNS, TCP and UDP, with TCP's windows and buffers in its own RAM,
and TLS (mbedTLS, through lwIP's altcp_tls) for the connections that ask for it. The PicoMite asks for connections and
sends and receives their data, in clear, in socket messages, each carried as one Ethernet frame (EtherType
USBWIFI_ETHERTYPE) in the NCM blocks of its USB network function. Joining, scanning and the status are vendor requests on
endpoint 0.

Everything runs in the main loop, polled (pico_cyw43_arch_lwip_poll): TinyUSB's task, the radio's and lwIP's poll, the
messages from the PicoMite one at a time, and the queue of messages for it. lwIP's callbacks only queue messages, or keep
what does not fit for the loop. A TCP connection's window opens again only when the PicoMite has taken its data
(UW_TCP_RECVED), so what is kept is never more than the windows.

A hardware watchdog restarts an adapter that has hung (8 s without a pass of the main loop): all of the chip, its USB
included, so that the PicoMite sees the adapter go and come back, and sets it up again (net/USBWiFi.c). The longest
pass, a TLS handshake's arithmetic or the radio started again, takes a second or two. It pauses while a debugger has the
chip halted.

The clock is 378 MHz on a Pico W, as a WebMite's can be (Peter, 18 December 2026), and 315 MHz on a Pico 2 W, for TLS's
handshakes: the radio's PIO is divided as the WebMite divides it (clock_up).
***********************************************************************************************************************/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/tcp.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tcp.h"
#include "lwip/altcp_tls.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "pico/cyw43_driver.h" // (cyw43_set_pio_clkdiv_int_frac8: CYW43_PIO_CLOCK_DIV_DYNAMIC)
int mbedtls_ssl_flush_output(mbedtls_ssl_context *ssl); // (mbedTLS's own, in ssl_misc.h, not its public headers)
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#if !PICO_RP2040
#include "hardware/structs/qmi.h"
#endif
#include "lwip/udp.h"
#include "lwip/raw.h"
#include "lwip/dns.h"
#include "lwip/dhcp.h"
#include "lwip/netif.h"
#include "tusb.h"
#include "../usbwifi_protocol.h"

#define VERSION "0.8 " __DATE__

uint8_t tud_network_mac_address[6]; // (the NCM function's iMACAddress: usb_descriptors.c)

static const uint8_t *from_host; // a frame from the PicoMite, in TinyUSB's NTB, until it has been dealt with
static uint16_t from_host_len;
static volatile bool link_up, link_changed;
static usbwifi_status_t st;
static usbwifi_info_t info;
static usbwifi_join_t join;
static bool join_asked, leave_asked, scan_asked;
static uint8_t join_link; // the last join's link: 0 perhaps still the one before it, 1 seen down since, 2 up since
static usbwifi_results_t results;
static uint32_t country = CYW43_COUNTRY_WORLDWIDE;
static char hostname[33] = "PicoMite";

#define NETIF (&cyw43_state.netif[CYW43_ITF_STA])

/* ---- the queue of messages for the PicoMite: [length:2][message], in a ring; each goes out as one frame, numbered by
   its place in the queue (usbwifi_protocol.h), and is kept until the PicoMite acknowledges it (UW_ACK): sent again if it
   asks, or if no acknowledgement has come for 250 ms ---- */
static uint8_t outq[32 * 1024];
static uint32_t q_head, q_tail, q_acked; // (byte counts, ever increasing: the ring index is % sizeof(outq))
static uint32_t q_sent;                  // the furthest q_tail has been (it goes back to send again)
static uint32_t ack_ms;                  // when q_acked last moved, or the last sending again
static uint8_t epoch;                    // the PicoMite's last UW_RESET's

static uint32_t q_free(void)
{
    return sizeof(outq) - (q_head - q_acked);
}

static uint16_t q_len_at(uint32_t at) // a message's length, at its place in the queue
{
    return outq[at % sizeof(outq)] | outq[(at + 1) % sizeof(outq)] << 8;
}

// UW_ACK: taken up to ack (a message's place, sent and not yet acknowledged, or the end of those); resend: from it again
static void q_ack(uint32_t ack, bool resend)
{
    uint32_t at = q_acked;
    while (at != ack && at != q_sent)
        at += 2 + q_len_at(at);
    if (at != ack)
        return; // (not one of ours: from before a reset)
    if (ack != q_acked)
        ack_ms = to_ms_since_boot(get_absolute_time());
    q_acked = ack;
    if ((int32_t)(ack - q_tail) > 0)
        q_tail = ack; // (taken already, though it was to go again)
    if (resend && q_tail != ack)
    {
        q_tail = ack;
        st.resent++;
    }
}

static void q_reset(uint8_t e)
{
    q_head = q_tail = q_acked = q_sent = 0;
    epoch = e;
}

static void q_put(const void *p, uint32_t n)
{
    const uint8_t *b = p;
    for (uint32_t i = 0; i < n; i++)
        outq[(q_head + i) % sizeof(outq)] = b[i];
    q_head += n;
}

// a message: its type and socket, hdr's bytes, then data's (from a pbuf chain if p, from poff on): false if there is no
// room for it
static bool send_msg_at(uint8_t type, uint8_t sock, const void *hdr, uint16_t hlen, const void *data, uint16_t dlen,
                        struct pbuf *p, uint16_t poff)
{
    uint16_t len = 2 + hlen + dlen;
    if (len > USBWIFI_MSG_MAX || q_free() < 2u + len)
        return false;
    uint8_t h[4] = {(uint8_t)len, (uint8_t)(len >> 8), type, sock};
    q_put(h, 4);
    q_put(hdr, hlen);
    if (p)
    {
        uint8_t b[64];
        for (uint16_t off = 0; off < dlen; off += sizeof(b))
        {
            uint16_t n = dlen - off < sizeof(b) ? dlen - off : sizeof(b);
            pbuf_copy_partial(p, b, n, poff + off);
            q_put(b, n);
        }
    }
    else
        q_put(data, dlen);
    return true;
}

static bool send_msg(uint8_t type, uint8_t sock, const void *hdr, uint16_t hlen, const void *data, uint16_t dlen,
                     struct pbuf *p)
{
    return send_msg_at(type, sock, hdr, hlen, data, dlen, p, 0);
}

// the queue to TinyUSB, as many as its NTBs take: each message framed with its place, the epoch and a CRC
static uint8_t frame_msg[USBWIFI_FRAME_HEAD + USBWIFI_MSG_MAX + USBWIFI_FRAME_TAIL];
static void q_pump(void)
{
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (q_tail == q_acked)
        ack_ms = now;
    else if (now - ack_ms >= 250)
    { // nothing acknowledged for 250 ms: all of it again
        q_tail = q_acked;
        ack_ms = now;
        st.resent++;
    }
    while (q_head != q_tail && tud_mounted())
    {
        uint16_t len = q_len_at(q_tail), flen = USBWIFI_FRAME_HEAD + len + USBWIFI_FRAME_TAIL;
        if (!tud_network_can_xmit(14 + flen))
            return;
        memcpy(frame_msg, &q_tail, 4);
        frame_msg[4] = epoch;
        for (uint16_t i = 0; i < len; i++)
            frame_msg[USBWIFI_FRAME_HEAD + i] = outq[(q_tail + 2 + i) % sizeof(outq)];
        uint32_t crc = usbwifi_crc32(frame_msg, USBWIFI_FRAME_HEAD + len);
        memcpy(frame_msg + USBWIFI_FRAME_HEAD + len, &crc, 4);
        q_tail += 2 + len;
        if ((int32_t)(q_tail - q_sent) > 0)
            q_sent = q_tail;
        tud_network_xmit(frame_msg, flen);
        st.frames_to_host++;
    }
}

uint16_t tud_network_xmit_cb(uint8_t *dst, void *ref, uint16_t arg)
{
    memset(dst, 0xFF, 6); // (to the PicoMite: it takes every frame of the type)
    memcpy(dst + 6, tud_network_mac_address, 6);
    dst[12] = USBWIFI_ETHERTYPE >> 8;
    dst[13] = USBWIFI_ETHERTYPE & 0xFF;
    memcpy(dst + 14, ref, arg);
    return 14 + arg;
}

bool tud_network_recv_cb(const uint8_t *src, uint16_t size)
{
    if (from_host)
        return false;
    from_host = src;
    from_host_len = size;
    return true;
}

void tud_network_init_cb(void)
{
    from_host = NULL;
}

/* ---- the time, for TLS's certificates: the PicoMite's clock (its seconds since 1970 in UTC, sent with each TLS
   connection), counted on from here, as the PicoMite counts its own (net/WiFi.c, picomite_mbedtls_time) ---- */
static long long time_base; // (what the PicoMite's clock was when this one was at 0)

long long uw_mbedtls_time(long long *tp)
{
    long long t = time_base + (long long)(time_us_64() / 1000000);
    if (tp)
        *tp = t;
    return t;
}

mbedtls_ms_time_t mbedtls_ms_time(void)
{
    return (mbedtls_ms_time_t)(time_us_64() / 1000);
}

/* ---- TLS configurations: the PicoMite's (net/USBWiFi.c), by number, each with the certificates it was given (in pieces:
   each certificate is taken as soon as all of it has come, so that a bundle needs no room for its text). A socket keeps
   the one it was made with until it closes, though the PicoMite lets it go or makes another with that number. ---- */
typedef struct
{
    struct altcp_tls_config *cfg;
    mbedtls_x509_crt *ca; // the certificates, ours (lwIP's config was made without), or NULL: none
    uint8_t users;        // sockets made with it
    uint8_t dropped;      // the PicoMite has let it go: it goes when no socket uses it
} uw_cfg_t;
static uw_cfg_t *cfgs[UW_TLS_CONFIGS];

static uw_cfg_t *ca_cfg; // the one whose certificates are coming, their text so far, and how they have gone
static char *ca_text;
static uint32_t ca_len, ca_cap;
static bool ca_der, ca_bad;

static void cfg_free(uw_cfg_t *c)
{
    altcp_tls_free_config(c->cfg);
    if (c->ca)
    {
        mbedtls_x509_crt_free(c->ca);
        free(c->ca);
    }
    free(c);
}

static void cfg_drop(int id) // (the PicoMite's number: freed now, or when its last socket closes)
{
    uw_cfg_t *c = cfgs[id];
    if (c == NULL)
        return;
    cfgs[id] = NULL;
    if (c == ca_cfg)
        ca_cfg = NULL;
    c->dropped = 1;
    if (c->users == 0)
        cfg_free(c);
}

static void cfg_release(uw_cfg_t *c)
{
    if (c && --c->users == 0 && c->dropped)
        cfg_free(c);
}

// the PEM certificates in the text so far, each as soon as its END line has come; what is not a certificate is passed by
static void ca_take(bool last)
{
    if (ca_text == NULL)
        return;
    for (;;)
    {
        ca_text[ca_len] = 0;
        char *e = strstr(ca_text, "-----END ");
        char *q = e ? strstr(e + 9, "-----") : NULL;
        if (q == NULL)
            break;
        uint32_t n = (uint32_t)(q + 5 - ca_text);
        char keep = ca_text[n];
        ca_text[n] = 0;
        if (strstr(ca_text, "-----BEGIN CERTIFICATE-----") && mbedtls_x509_crt_parse(ca_cfg->ca, (const unsigned char *)ca_text, n + 1) != 0)
            ca_bad = true; // (any that does not parse: the whole bundle is refused, as lwIP refuses it on a PicoMite)
        ca_text[n] = keep;
        memmove(ca_text, ca_text + n, ca_len - n);
        ca_len -= n;
    }
    if (last && strstr(ca_text, "-----BEGIN CERTIFICATE-----"))
        ca_bad = true; // (cut short)
}

// UW_TLS_CA: a piece of a configuration's certificates (flags: 1 the first, 2 the last); the answer after the last
static void tls_ca(int id, uint8_t flags, const uint8_t *d, uint16_t n)
{
    if (flags & 1)
    {
        cfg_drop(id);
        free(ca_text);
        ca_text = NULL;
        ca_len = ca_cap = 0;
        ca_bad = false;
        ca_der = n && d[0] == 0x30; // (a DER certificate is a SEQUENCE: taken whole at the end)
        uw_cfg_t *c = calloc(1, sizeof(uw_cfg_t));
        if (c && (c->cfg = altcp_tls_create_config_client(NULL, 0)) == NULL)
        {
            free(c);
            c = NULL;
        }
        if (c && n && (c->ca = malloc(sizeof(mbedtls_x509_crt))) == NULL)
        {
            cfg_free(c);
            c = NULL;
        }
        if (c && c->ca)
            mbedtls_x509_crt_init(c->ca);
        ca_cfg = cfgs[id] = c;
        ca_bad = c == NULL;
    }
    if (ca_cfg == NULL || ca_cfg != cfgs[id])
        ca_bad = true;
    if (!ca_bad && n)
    {
        if (!ca_der)
            while (n && d[n - 1] == 0)
                n--; // (the PicoMite's zero after PEM)
        if (ca_len + n + 1 > ca_cap)
        {
            uint32_t cap = ca_len + n + 1 + (ca_der ? 0 : 1024);
            char *b = cap <= 32 * 1024 ? realloc(ca_text, cap) : NULL; // (a certificate of more is not one)
            if (b == NULL)
                ca_bad = true;
            else
                ca_text = b, ca_cap = cap;
        }
        if (!ca_bad)
        {
            memcpy(ca_text + ca_len, d, n);
            ca_len += n;
            if (!ca_der)
                ca_take(false);
        }
    }
    if (!(flags & 2))
        return;
    uint8_t ok = 0;
    if (!ca_bad && ca_cfg)
    {
        uw_cfg_t *c = ca_cfg;
        if (c->ca)
        {
            if (ca_der)
                ca_bad = mbedtls_x509_crt_parse(c->ca, (const unsigned char *)ca_text, ca_len) != 0;
            else
                ca_take(true);
            if (c->ca->raw.p == NULL)
                ca_bad = true; // (not one certificate)
            if (!ca_bad)
                mbedtls_ssl_conf_ca_chain((mbedtls_ssl_config *)c->cfg, c->ca, NULL); // (lwIP's config starts with it)
        }
        ok = !ca_bad;
    }
    if (!ok)
        cfg_drop(id);
    printf("TLS config %d: %s\n", id, ok ? "ok" : "refused");
    free(ca_text);
    ca_text = NULL;
    ca_len = ca_cap = 0;
    ca_cfg = NULL;
    send_msg(UW_TLS_CA_RESULT, id, &ok, 1, NULL, 0, NULL);
}

/* ---- the sockets ---- */
#define SND_CREDIT TCP_SND_BUF // what the PicoMite may write before UW_TCP_SENT gives it back: what lwIP has been given
#define HOST_ROOM 8192 // what is sent to the PicoMite before it has taken it (UW_TCP_RECVED): the rest of the window is kept here
typedef struct
{
    uint8_t kind;  // 0 free, 1 TCP, 2 TCP listener, 3 UDP, 4 raw
    uint8_t closing;
    uint8_t fin;   // 1: the other end has closed, told when what came before it has gone; 2: told
    uint16_t credit; // the PicoMite's bytes that lwIP has taken, not yet given back (UW_TCP_SENT)
    uint16_t room;   // what may still be sent to the PicoMite (HOST_ROOM less what it has and has not taken)
    void *pcb;     // (TCP: an altcp_pcb, TCP or TLS)
    uw_cfg_t *tls; // the TLS configuration, or NULL
    struct pbuf *rx; // data for the PicoMite that is not in the queue yet
    uint8_t *pend; // what the PicoMite has written that lwIP has had no room for yet
    uint16_t pend_len;
    uint32_t moved_ms; // when lwIP last took any of pend, or the PicoMite closed it
} sock_t;
static sock_t socks[UW_SOCKS];
#define CLOSE_MS 30000 // a connection the PicoMite has closed, with none of what waits here taken for this long: given up

static void sock_free(int s)
{
    free(socks[s].pend);
    if (socks[s].rx)
        pbuf_free(socks[s].rx);
    cfg_release(socks[s].tls);
    memset(&socks[s], 0, sizeof(socks[s]));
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

static void tell_credit(int s)
{
    sock_t *k = &socks[s];
    if (k->kind == 1 && k->credit)
    {
        uint8_t b[2] = {(uint8_t)k->credit, (uint8_t)(k->credit >> 8)};
        if (send_msg(UW_TCP_SENT, s, b, 2, NULL, 0, NULL))
            k->credit = 0; // (else told at the next)
    }
}

/* TCP: what the PicoMite wrote, to lwIP as it has room. Over TLS a write goes only when mbedTLS's last record has gone
   to TCP, and only as much as TCP has room for with the record's overhead (altcp_sndbuf): lwIP's TLS layer tells mbedTLS
   that a record TCP had no room for was sent, and mbedTLS then takes the next write as the same one again. */
static void tcp_flush_pending(int s)
{
    sock_t *k = &socks[s];
    if (k->kind != 1)
        return;
    struct altcp_pcb *pcb = k->pcb;
    mbedtls_ssl_context *ssl = k->tls ? altcp_tls_context(pcb) : NULL;
    while (k->pend_len)
    {
        if (ssl && ssl->out_left && (mbedtls_ssl_flush_output(ssl) != 0 || ssl->out_left))
            break;
        uint16_t n = k->pend_len, room = altcp_sndbuf(pcb);
        if (n > room)
            n = room;
        if (ssl && n > MBEDTLS_SSL_OUT_CONTENT_LEN)
            n = MBEDTLS_SSL_OUT_CONTENT_LEN;
        if (n == 0 || altcp_write(pcb, k->pend, n, TCP_WRITE_FLAG_COPY) != ERR_OK)
            break;
        memmove(k->pend, k->pend + n, k->pend_len - n);
        k->pend_len -= n;
        k->credit += n;
        k->moved_ms = to_ms_since_boot(get_absolute_time());
    }
    altcp_output(pcb);
    if (k->pend_len == 0 && k->closing)
    {
        if (altcp_close(pcb) == ERR_OK)
            sock_free(s);
        return;
    }
    tell_credit(s);
}

/* TCP: the data kept for the PicoMite, to the queue as it and the PicoMite have room; then the close it came before. The
   PicoMite keeps what a program has not read in its C heap, which is small (net/USBWiFi.c), so no more than HOST_ROOM of
   a connection's is there at once: the rest of its window is here. */
static void rx_flush(int s)
{
    sock_t *k = &socks[s];
    while (k->rx)
    {
        uint16_t n = k->rx->tot_len < USBWIFI_DATA_MAX ? k->rx->tot_len : USBWIFI_DATA_MAX;
        if (n > k->room)
            n = k->room;
        if (n == 0 || !send_msg_at(UW_TCP_DATA, s, NULL, 0, NULL, n, k->rx, 0))
            return;
        k->room -= n;
        k->rx = pbuf_free_header(k->rx, n);
    }
    if (k->fin == 1 && send_msg(UW_TCP_FIN, s, NULL, 0, NULL, 0, NULL))
        k->fin = 2;
}

static err_t tcp_recv_cb(void *arg, struct altcp_pcb *pcb, struct pbuf *p, err_t err)
{
    int s = (int)(intptr_t)arg;
    sock_t *k = &socks[s];
    if (k->kind != 1 || k->pcb != pcb || k->closing)
    { // (closed by the PicoMite: what still comes is taken and thrown away)
        if (p)
        {
            altcp_recved(pcb, p->tot_len);
            pbuf_free(p);
        }
        return ERR_OK;
    }
    if (p == NULL)
        k->fin = 1;
    else if (k->rx)
        pbuf_cat(k->rx, p); // (behind what is waiting)
    else
        k->rx = p;
    rx_flush(s); // (the window opens when the PicoMite says it has taken it: UW_TCP_RECVED)
    return ERR_OK;
}

static err_t tcp_sent_cb(void *arg, struct altcp_pcb *pcb, u16_t len)
{
    int s = (int)(intptr_t)arg;
    if (socks[s].kind == 1 && socks[s].pcb == pcb)
        tcp_flush_pending(s); // (room again: more of what the PicoMite has written)
    return ERR_OK;
}

static void tcp_err_cb(void *arg, err_t err)
{
    int s = (int)(intptr_t)arg;
    if (socks[s].kind != 1)
        return;
    bool told = socks[s].closing; // (closed by the PicoMite already: it is not told)
    sock_free(s);                 // (lwIP has freed the pcb)
    if (!told)
    {
        uint8_t e = (uint8_t)err;
        send_msg(UW_TCP_ERR, s, &e, 1, NULL, 0, NULL);
    }
}

static void tcp_setup(int s, struct altcp_pcb *pcb)
{
    socks[s].kind = 1;
    socks[s].pcb = pcb;
    socks[s].room = HOST_ROOM;
    altcp_arg(pcb, (void *)(intptr_t)s);
    altcp_recv(pcb, tcp_recv_cb);
    altcp_sent(pcb, tcp_sent_cb);
    altcp_err(pcb, tcp_err_cb);
    altcp_nagle_disable(pcb);
}

// a socket's end, here: lwIP's connection aborted, nothing said to the PicoMite
static void sock_abort(int s)
{
    sock_t *k = &socks[s];
    if (k->kind == 1 || k->kind == 2)
    {
        altcp_arg(k->pcb, NULL);
        if (k->kind == 1)
        {
            altcp_err(k->pcb, NULL);
            altcp_abort(k->pcb);
        }
        else
            altcp_close(k->pcb);
    }
    else if (k->kind == 3)
        udp_remove(k->pcb);
    else if (k->kind == 4)
        raw_remove(k->pcb);
    sock_free(s);
}

// connected, and over TLS the handshake done
static err_t tcp_connected_cb(void *arg, struct altcp_pcb *pcb, err_t err)
{
    int s = (int)(intptr_t)arg;
    u16_t port = altcp_get_port(pcb, 1);
    uint8_t b[4] = {(uint8_t)port, (uint8_t)(port >> 8), (uint8_t)SND_CREDIT, (uint8_t)(SND_CREDIT >> 8)};
    send_msg(UW_TCP_CONNECTED, s, b, 4, NULL, 0, NULL);
    return ERR_OK;
}

static err_t tcp_accept_cb(void *arg, struct altcp_pcb *newpcb, err_t err)
{
    int listener = (int)(intptr_t)arg, s;
    if (err != ERR_OK || newpcb == NULL)
        return ERR_VAL;
    for (s = UW_FIRST_ACCEPTED; s < UW_SOCKS && socks[s].kind; s++)
        ;
    if (s == UW_SOCKS || q_free() < 64)
    {
        altcp_abort(newpcb);
        return ERR_ABRT;
    }
    tcp_setup(s, newpcb);
    uint8_t b[11];
    u16_t rport = altcp_get_port(newpcb, 0), lport = altcp_get_port(newpcb, 1);
    b[0] = (uint8_t)listener;
    put_ip(b + 1, altcp_get_ip(newpcb, 0));
    b[5] = (uint8_t)rport;
    b[6] = rport >> 8;
    b[7] = (uint8_t)lport;
    b[8] = lport >> 8;
    b[9] = (uint8_t)SND_CREDIT;
    b[10] = SND_CREDIT >> 8;
    send_msg(UW_TCP_ACCEPT, s, b, 11, NULL, 0, NULL);
    return ERR_OK;
}

static void udp_recv_cb(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
    int s = (int)(intptr_t)arg;
    uint8_t b[6];
    put_ip(b, addr);
    b[4] = (uint8_t)port;
    b[5] = port >> 8;
    if (p->tot_len > USBWIFI_DATA_MAX || !send_msg(UW_UDP_DATA, s, b, 6, NULL, p->tot_len, p))
        st.dropped_to_host++;
    pbuf_free(p);
}

static u8_t raw_recv_cb(void *arg, struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *addr)
{
    int s = (int)(intptr_t)arg;
    uint8_t b[4];
    put_ip(b, addr);
    if (p->tot_len > USBWIFI_DATA_MAX || !send_msg(UW_RAW_DATA, s, b, 4, NULL, p->tot_len, p))
        st.dropped_to_host++;
    pbuf_free(p);
    return 1;
}

static void dns_cb(const char *name, const ip_addr_t *addr, void *arg)
{
    uint8_t b[5] = {addr != NULL};
    if (addr)
        put_ip(b + 1, addr);
    send_msg(UW_DNS_RESULT, (uint8_t)(intptr_t)arg, b, 5, NULL, 0, NULL);
}

static void sock_close_all(void)
{
    for (int s = 1; s < UW_SOCKS; s++)
        sock_abort(s);
}

// the PicoMite has started again (UW_RESET, with its epoch), or gone (0): its sockets, its TLS configurations, and the
// messages for it
static void host_gone(uint8_t e)
{
    sock_close_all();
    for (int i = 1; i < UW_TLS_CONFIGS; i++)
        cfg_drop(i);
    q_reset(e);
}

// a message from the PicoMite
static void host_msg(const uint8_t *m, uint16_t len)
{
    if (len < 2)
        return;
    uint8_t type = m[0], s = m[1];
    const uint8_t *d = m + 2;
    uint16_t n = len - 2;
    sock_t *k = s < UW_SOCKS ? &socks[s] : NULL;
    ip_addr_t a;
    st.frames_to_air++;
    switch (type)
    {
    case UW_TCP_CONNECT: // ip[4] port[2], then tls[1] utc[8] and the server's name for a TLS connection
        if (!k || n < 6)
            break;
        if (k->kind)
            sock_abort(s); // (a number still in use: the PicoMite has lost track of it)
        {
            uint8_t id = n >= 15 ? d[6] : 0;
            uw_cfg_t *c = id && id < UW_TLS_CONFIGS ? cfgs[id] : NULL;
            struct altcp_pcb *pcb = NULL;
            err_t r = ERR_MEM;
            get_ip(&a, d);
            if (id && c == NULL)
                r = ERR_ARG; // (a TLS configuration the PicoMite has not made here: this one has started again)
            else if (c)
            {
                long long utc;
                memcpy(&utc, d + 7, 8);
                time_base = utc - (long long)(time_us_64() / 1000000);
                pcb = altcp_tls_new(c->cfg, IPADDR_TYPE_V4);
                if (pcb && n > 15)
                {
                    char name[256];
                    uint16_t l = n - 15 < sizeof(name) - 1 ? n - 15 : sizeof(name) - 1;
                    memcpy(name, d + 15, l);
                    name[l] = 0;
                    if (mbedtls_ssl_set_hostname(altcp_tls_context(pcb), name) != 0)
                    {
                        altcp_abort(pcb);
                        pcb = NULL;
                    }
                }
            }
            else
                pcb = altcp_tcp_new_ip_type(IPADDR_TYPE_V4);
            if (pcb)
            {
                tcp_setup(s, pcb);
                if (c)
                    k->tls = c, c->users++;
                r = altcp_connect(pcb, &a, d[4] | d[5] << 8, tcp_connected_cb);
                if (r != ERR_OK)
                    sock_abort(s);
            }
            if (r != ERR_OK)
            {
                uint8_t e = (uint8_t)r;
                send_msg(UW_TCP_ERR, s, &e, 1, NULL, 0, NULL);
            }
        }
        break;
    case UW_TCP_LISTEN:
        if (!k || n < 3)
            break;
        if (k->kind)
            sock_abort(s);
        {
            /* SOF_REUSEADDR (its connections take it on): a connection that this end closed stays in lwIP's TIME_WAIT list
               for two minutes, and without it the port could not be bound again meanwhile. A Colour Maximite 2 that
               restarted, its adapter keeping its power, had port 80 refused until a later restart (30 December 2026). */
            struct tcp_pcb *tcp = tcp_new_ip_type(IPADDR_TYPE_V4);
            struct altcp_pcb *pcb = tcp ? altcp_tcp_wrap(tcp) : NULL;
            if (tcp)
                ip_set_option(tcp, SOF_REUSEADDR);
            if (tcp && !pcb)
                tcp_abort(tcp);
            err_t r = pcb ? altcp_bind(pcb, IP_ANY_TYPE, d[0] | d[1] << 8) : ERR_MEM;
            struct altcp_pcb *l = r == ERR_OK ? altcp_listen_with_backlog_and_err(pcb, d[2] ? d[2] : 1, &r) : NULL;
            if (l == NULL)
            {
                if (pcb)
                    altcp_close(pcb);
                uint8_t e = (uint8_t)r;
                send_msg(UW_TCP_ERR, s, &e, 1, NULL, 0, NULL);
                break;
            }
            k->kind = 2;
            k->pcb = l;
            altcp_arg(l, (void *)(intptr_t)s);
            altcp_accept(l, tcp_accept_cb);
        }
        break;
    case UW_TCP_WRITE:
        if (!k || k->kind != 1 || !n)
            break;
        {
            uint8_t *p = realloc(k->pend, k->pend_len + n); // (queued behind anything still waiting)
            if (p == NULL)
            { /* No memory: this connection ends, as what it sends would have a gap in it, and the PicoMite is told. The
                 SDK's malloc would stop the chip here, and the watchdog restart it, but for PICO_MALLOC_PANIC=0. */
                uint8_t e = (uint8_t)ERR_MEM;
                st.dropped_to_air++;
                sock_abort(s);
                send_msg(UW_TCP_ERR, s, &e, 1, NULL, 0, NULL);
                break;
            }
            k->pend = p;
            memcpy(k->pend + k->pend_len, d, n);
            k->pend_len += n;
            tcp_flush_pending(s);
        }
        break;
    case UW_TCP_RECVED:
        if (k && k->kind == 1 && n >= 2)
        {
            uint16_t r = d[0] | d[1] << 8;
            k->room = k->room + r < HOST_ROOM ? k->room + r : HOST_ROOM;
            altcp_recved(k->pcb, r);
            rx_flush(s);
        }
        break;
    case UW_TCP_CLOSE:
        if (k && k->kind == 1)
        {
            k->closing = 1;
            k->moved_ms = to_ms_since_boot(get_absolute_time());
            tcp_flush_pending(s); // (closes once what was written has been handed to lwIP)
        }
        else if (k && k->kind == 2)
            sock_abort(s);
        break;
    case UW_TCP_ABORT:
        if (k && k->kind == 1)
            sock_abort(s);
        break;
    case UW_UDP_OPEN:
        if (!k || n < 3)
            break;
        if (k->kind)
            sock_abort(s);
        {
            struct udp_pcb *pcb = udp_new_ip_type(IPADDR_TYPE_V4);
            if (pcb == NULL)
                break;
            if (d[2] & 1)
                ip_set_option(pcb, SOF_BROADCAST);
            udp_bind(pcb, IP_ANY_TYPE, d[0] | d[1] << 8);
            udp_recv(pcb, udp_recv_cb, (void *)(intptr_t)s);
            k->kind = 3;
            k->pcb = pcb;
        }
        break;
    case UW_UDP_SENDTO:
        if (k && k->kind == 3 && n >= 6)
        {
            struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, n - 6, PBUF_RAM);
            if (p)
            {
                get_ip(&a, d);
                pbuf_take(p, d + 6, n - 6);
                udp_sendto(k->pcb, p, &a, d[4] | d[5] << 8);
                pbuf_free(p);
            }
        }
        break;
    case UW_UDP_CLOSE:
        if (k && k->kind == 3)
        {
            udp_remove(k->pcb);
            sock_free(s);
        }
        break;
    case UW_RAW_OPEN:
        if (!k || n < 1)
            break;
        if (k->kind)
            sock_abort(s);
        {
            struct raw_pcb *pcb = raw_new(d[0]);
            if (pcb == NULL)
                break;
            raw_bind(pcb, IP_ADDR_ANY);
            raw_recv(pcb, raw_recv_cb, (void *)(intptr_t)s);
            k->kind = 4;
            k->pcb = pcb;
        }
        break;
    case UW_RAW_SENDTO:
        if (k && k->kind == 4 && n >= 4)
        {
            struct pbuf *p = pbuf_alloc(PBUF_IP, n - 4, PBUF_RAM);
            if (p)
            {
                get_ip(&a, d);
                pbuf_take(p, d + 4, n - 4);
                raw_sendto(k->pcb, p, &a);
                pbuf_free(p);
            }
        }
        break;
    case UW_RAW_CLOSE:
        if (k && k->kind == 4)
        {
            raw_remove(k->pcb);
            sock_free(s);
        }
        break;
    case UW_DNS:
        if (n >= 1)
        {
            char name[256];
            uint16_t l = n < sizeof(name) - 1 ? n : sizeof(name) - 1;
            memcpy(name, d, l);
            name[l] = 0;
            err_t r = dns_gethostbyname(name, &a, dns_cb, (void *)(intptr_t)s);
            if (r == ERR_OK)
                dns_cb(name, &a, (void *)(intptr_t)s);
            else if (r != ERR_INPROGRESS)
                dns_cb(name, NULL, (void *)(intptr_t)s);
        }
        break;
    case UW_IP_CONFIG:
        if (n >= 16)
        {
            ip4_addr_t ip, mask, gw;
            uint32_t v[4];
            memcpy(v, d, 16);
            if (v[0] == 0)
                dhcp_start(NETIF);
            else
            {
                dhcp_stop(NETIF);
                ip4_addr_set_u32(&ip, v[0]);
                ip4_addr_set_u32(&mask, v[1]);
                ip4_addr_set_u32(&gw, v[2]);
                netif_set_addr(NETIF, &ip, &mask, &gw);
                if (v[3])
                {
                    ip_addr_set_ip4_u32(&a, v[3]);
                    dns_setserver(0, &a);
                }
            }
        }
        break;
    case UW_HOSTNAME:
        if (n)
        {
            uint16_t l = n < sizeof(hostname) - 1 ? n : sizeof(hostname) - 1;
            memcpy(hostname, d, l);
            hostname[l] = 0;
            netif_set_hostname(NETIF, hostname);
        }
        break;
    case UW_RESET:
        host_gone(n ? d[0] : 0);
        break;
    case UW_ACK:
        if (n >= 6 && d[5] == epoch)
        {
            uint32_t ack;
            memcpy(&ack, d, 4);
            q_ack(ack, d[4] & 1);
        }
        break;
    case UW_TLS_CA:
        if (s && s < UW_TLS_CONFIGS && n >= 1)
            tls_ca(s, d[0], d + 1, n - 1);
        break;
    case UW_TLS_FREE:
        if (s && s < UW_TLS_CONFIGS)
            cfg_drop(s);
        break;
    case UW_TLS_AUTH:
        if (s && s < UW_TLS_CONFIGS && n >= 1 && cfgs[s])
            mbedtls_ssl_conf_authmode((mbedtls_ssl_config *)cfgs[s]->cfg, d[0]);
        break;
    }
}

/* ---- the interface: its address to the PicoMite when it changes ---- */
static volatile bool netif_changed;
static void netif_status_cb(struct netif *n)
{
    netif_changed = true;
}

static void fill_addrs(void)
{
    uint32_t v;
    v = ip4_addr_get_u32(netif_ip4_addr(NETIF));
    memcpy(st.ip, &v, 4);
    v = ip4_addr_get_u32(netif_ip4_netmask(NETIF));
    memcpy(st.mask, &v, 4);
    v = ip4_addr_get_u32(netif_ip4_gw(NETIF));
    memcpy(st.gw, &v, 4);
    v = ip4_addr_get_u32(ip_2_ip4(dns_getserver(0)));
    memcpy(st.dns, &v, 4);
}

/* ---- the vendor requests (usbwifi_protocol.h) ---- */
bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *rq)
{
    if (rq->bmRequestType_bit.type != TUSB_REQ_TYPE_VENDOR || rq->bmRequestType_bit.recipient != TUSB_REQ_RCPT_DEVICE)
        return false;
    switch (rq->bRequest)
    {
    case USBWIFI_REQ_INFO:
        return stage != CONTROL_STAGE_SETUP || tud_control_xfer(rhport, rq, &info, sizeof(info));
    case USBWIFI_REQ_STATUS:
        if (stage == CONTROL_STAGE_SETUP)
        {
            st.scanning = cyw43_wifi_scan_active(&cyw43_state);
            fill_addrs();
            return tud_control_xfer(rhport, rq, &st, sizeof(st));
        }
        return true;
    case USBWIFI_REQ_RESULTS:
        if (stage == CONTROL_STAGE_SETUP)
        {
            results.scanning = scan_asked || cyw43_wifi_scan_active(&cyw43_state);
            return tud_control_xfer(rhport, rq, &results, 2 + results.count * sizeof(usbwifi_net_t));
        }
        return true;
    case USBWIFI_REQ_JOIN:
        if (stage == CONTROL_STAGE_SETUP)
            return rq->wLength == sizeof(join) && tud_control_xfer(rhport, rq, &join, sizeof(join));
        if (stage == CONTROL_STAGE_DATA)
            join_asked = true;
        return true;
    case USBWIFI_REQ_LEAVE:
    case USBWIFI_REQ_SCAN:
        if (stage == CONTROL_STAGE_SETUP)
        {
            if (rq->bRequest == USBWIFI_REQ_LEAVE)
                leave_asked = true;
            else
                scan_asked = true;
            return tud_control_status(rhport, rq);
        }
        return true;
    }
    return false;
}

/* ---- the scan ----
   The driver ends a scan only when the chip says that it is complete. One cut off by a join says something else, so it
   was under way for ever: no later scan was started, and WEB SCAN listed nothing until the adapter lost its power
   (23 December 2026). One takes about a second, so after SCAN_MS it is over. */
#define SCAN_MS 4000
static uint32_t scan_ms; // (when the last was started)
static int scan_result(void *env, const cyw43_ev_scan_result_t *r)
{
    (void)env;
    if (r->ssid_len == 0)
        return 0;
    for (int i = 0; i < results.count; i++)
        if (memcmp(results.net[i].bssid, r->bssid, 6) == 0)
        {
            if (r->rssi > results.net[i].rssi)
                results.net[i].rssi = (int8_t)r->rssi;
            return 0;
        }
    if (results.count < USBWIFI_MAX_RESULTS)
    {
        usbwifi_net_t *n = &results.net[results.count++];
        n->ssid_len = r->ssid_len > 32 ? 32 : r->ssid_len;
        memcpy(n->ssid, r->ssid, n->ssid_len);
        memcpy(n->bssid, r->bssid, 6);
        n->rssi = (int8_t)r->rssi;
        n->channel = (uint8_t)r->channel;
        n->auth = r->auth_mode;
    }
    return 0;
}

/* ---- the radio ---- */
static bool radio_start(void)
{
    if (cyw43_arch_init_with_country(country))
    {
        printf("the radio did not start\n");
        return false;
    }
    cyw43_arch_enable_sta_mode();
    cyw43_wifi_pm(&cyw43_state, CYW43_NO_POWERSAVE_MODE);
    cyw43_wifi_get_mac(&cyw43_state, CYW43_ITF_STA, tud_network_mac_address);
    memcpy(info.mac, tud_network_mac_address, 6);
    netif_set_hostname(NETIF, hostname);
    netif_set_status_callback(NETIF, netif_status_cb);
    netif_set_link_callback(NETIF, netif_status_cb);
    return true;
}

static void do_join(void)
{
    join_link = 0;
    uint32_t c = CYW43_COUNTRY(join.country[0], join.country[1], 0);
    if (join.country[0] == 'X' || join.country[0] == 0)
        c = CYW43_COUNTRY_WORLDWIDE;
    if (c != country)
    {
        country = c;
        sock_close_all();
        cyw43_arch_deinit();
        radio_start();
    }
    else
        cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    uint8_t ssid_len = join.ssid_len > 32 ? 32 : join.ssid_len, key_len = join.key_len > 64 ? 64 : join.key_len;
    int r = cyw43_wifi_join(&cyw43_state, ssid_len, join.ssid, key_len, key_len ? join.key : NULL,
                            key_len ? CYW43_AUTH_WPA2_MIXED_PSK : CYW43_AUTH_OPEN, NULL, CYW43_CHANNEL_NONE);
    printf("join \"%.*s\" (%c%c): %d\n", ssid_len, join.ssid, join.country[0], join.country[1], r);
}

/* On a Pico W 378 MHz, as the WebMite runs an RP2040 (PicoMite.c: 1.30 V above 200 MHz). On a Pico 2 W 315 MHz at 1.30 V,
   the PicoMite's HDMI speed, with the flash's read timing set for it as the PicoMite sets it (flash_m0_timing); the RP2350
   does the handshake's arithmetic several times faster than an RP2040 at any clock. The radio's PIO is divided as the
   WebMite divides it, so that the gSPI is at 40 MHz or less; the SDK applies the divider when the radio starts
   (cyw43_spi_init). */
#if PICO_RP2040
#define SYS_KHZ 378000
#else
#define SYS_KHZ 315000
/* PicoMite.c's: CLKDIV keeps SCK within 133 MHz, RXDELAY (half system clocks) samples about 12 ns after SCK rises; both:
   a timing that holds at this clock and any slower one, for the moment the clock changes */
static uint32_t flash_m0_timing(uint32_t khz, bool both)
{
    uint32_t div = (khz + 132999) / 133000;
    uint32_t rx = (khz * 12 + 500000) / 1000000;
    if (div < 2)
        div = 2;
    if (both && rx > div)
        rx = div;
    if (rx > 7)
        rx = 7;
    return (1u << QMI_M0_TIMING_COOLDOWN_LSB) | (6u << QMI_M0_TIMING_MIN_DESELECT_LSB) |
           (rx << QMI_M0_TIMING_RXDELAY_LSB) | (div << QMI_M0_TIMING_CLKDIV_LSB);
}
#endif

static void clock_up(void)
{
    vreg_set_voltage(VREG_VOLTAGE_1_30);
    sleep_ms(10);
#if PICO_RP2040
    set_sys_clock_khz(SYS_KHZ, true);
#else
    uint32_t now = clock_get_hz(clk_sys) / 1000;
    qmi_hw->m[0].timing = flash_m0_timing(now > SYS_KHZ ? now : SYS_KHZ, true);
    set_sys_clock_khz(SYS_KHZ, true);
    qmi_hw->m[0].timing = flash_m0_timing(SYS_KHZ, false);
#endif
    uint32_t div = (SYS_KHZ + 79999) / 80000;
    if (div < 2)
        div = 2;
    cyw43_set_pio_clkdiv_int_frac8(div, 0);
}

#define WATCHDOG_MS 8000 // (the RP2040's longest is 8.3 s)

int main(void)
{
    clock_up();
    stdio_init_all();
    if (watchdog_caused_reboot())
    { // (its scratch register 0 counts them, and lives through them: 4 to 7 are the SDK's and the boot ROM's)
        watchdog_hw->scratch[0]++;
        printf("\nrestarted by the watchdog (%lu)\n", (unsigned long)watchdog_hw->scratch[0]);
    }
    else
        watchdog_hw->scratch[0] = 0;
    watchdog_enable(WATCHDOG_MS, true); // (paused while a debugger has the chip halted)
    printf("\nMMBasic USB Wi-Fi adapter " VERSION ", %lu MHz\n", (unsigned long)(clock_get_hz(clk_sys) / 1000000));
    info.proto = USBWIFI_PROTO;
#if PICO_RP2040
    info.chip = 1;
#else
    info.chip = 2;
#endif
    strncpy(info.version, VERSION, sizeof(info.version) - 1);
    if (!radio_start())
        for (;;)
            tight_loop_contents();
    tud_init(BOARD_TUD_RHPORT);
    uint32_t last_rssi = 0;
    bool was_mounted = false, was_up = false;
    for (;;)
    {
        watchdog_update();
        tud_task();
        cyw43_arch_poll();
        if (from_host)
        { // a frame from the PicoMite: one of its socket messages, or nothing of ours
            if (from_host_len > 14 && (from_host[12] << 8 | from_host[13]) == USBWIFI_ETHERTYPE)
                host_msg(from_host + 14, from_host_len - 14);
            from_host = NULL;
            tud_network_recv_renew();
        }
        for (int s = 1; s < UW_SOCKS; s++) // (what found no room before: data either way, and credit given back)
            if (socks[s].kind == 1)
            {
                if (socks[s].rx || socks[s].fin == 1)
                    rx_flush(s);
                if (socks[s].closing && to_ms_since_boot(get_absolute_time()) - socks[s].moved_ms > CLOSE_MS)
                    sock_abort(s); // (its client takes nothing: lwIP asks such a one for ever, and pend stayed with it)
                else if (socks[s].pend_len || socks[s].closing)
                    tcp_flush_pending(s); // (a close that lwIP could not do yet, again)
                else
                    tell_credit(s);
            }
        bool up = netif_is_link_up(NETIF) && cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_JOIN;
        if (!up && !join_link)
            join_link = 1;
        else if (up && join_link == 1)
            join_link = 2;
        if (up != was_up || (tud_mounted() && !was_mounted))
        {
            was_up = link_up = up;
            if (tud_mounted())
                tud_network_link_state(BOARD_TUD_RHPORT, up);
            cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, up);
            printf("link %s\n", up ? "up" : "down");
            netif_changed = true;
        }
        if (tud_mounted() != was_mounted)
        {
            was_mounted = tud_mounted();
            if (!was_mounted)
                host_gone(0); // (the PicoMite has gone: nothing it opened is wanted)
        }
        if (netif_changed && q_free() > 64)
        {
            netif_changed = false;
            fill_addrs();
            uint8_t b[17] = {link_up};
            memcpy(b + 1, st.ip, 4);
            memcpy(b + 5, st.mask, 4);
            memcpy(b + 9, st.gw, 4);
            memcpy(b + 13, st.dns, 4);
            send_msg(UW_NETIF, 0, b, 17, NULL, 0, NULL);
        }
        q_pump();
        if (join_asked)
        {
            join_asked = false;
            do_join();
        }
        if (leave_asked)
        {
            leave_asked = false;
            cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
        }
        if (cyw43_wifi_scan_active(&cyw43_state) && to_ms_since_boot(get_absolute_time()) - scan_ms > SCAN_MS)
            cyw43_state.wifi_scan_state = 2; // (cut off: see the scan, above)
        if (scan_asked && !cyw43_wifi_scan_active(&cyw43_state))
        {
            cyw43_wifi_scan_options_t opts = {0};
            results.count = 0;
            scan_ms = to_ms_since_boot(get_absolute_time());
            cyw43_wifi_scan(&cyw43_state, &opts, NULL, scan_result);
            scan_asked = false;
        }
        uint32_t now = to_ms_since_boot(get_absolute_time());
        if (now - last_rssi >= 1000)
        {
            int32_t rssi = 0;
            last_rssi = now;
            /* A network that goes without a word (its router switched off) leaves the driver saying "joined", as only its
               link goes down: said here, so that the PicoMite joins it again (net/WiFi.c, wj_watch). */
            st.link = join_link == 2 && !link_up ? USBWIFI_LINK_DOWN : (int8_t)cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA);
            st.rssi = link_up && cyw43_wifi_get_rssi(&cyw43_state, &rssi) == 0 ? (int8_t)rssi : 0;
            uint32_t ch = 0;
            st.channel = link_up && cyw43_ioctl(&cyw43_state, CYW43_IOCTL_GET_CHANNEL, sizeof(ch), (uint8_t *)&ch,
                                                CYW43_ITF_STA) == 0
                             ? (uint8_t)ch
                             : 0;
        }
    }
}
