/***********************************************************************************************************************
PicoMite MMBasic

MMTCPclient.c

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
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tcp.h"
#ifdef PICOMITEWEB_TLS
#include "lwip/altcp_tls.h"
#include "mbedtls/ssl.h"
#endif
/* WEB TCP CLIENT WRITE's most in one write: one TLS record or less (#168). lwIP's altcp_mbedtls_write hands a write to
   mbedtls_ssl_write whole, and that takes one record of it (MBEDTLS_SSL_OUT_CONTENT_LEN): a longer write sent its
   first record and then reported nothing sent (so a retry sent it twice), from lwIP's assert there, which is panic()
   on the Pico SDK. REQUEST's writes (a string, 255 bytes) and MQTT's (its 256-byte ring) are within it too. */
#define TCP_CLIENT_WRITE_MAX 1024
#if defined(PICOMITEWEB_TLS) && defined(MBEDTLS_SSL_OUT_CONTENT_LEN) && TCP_CLIENT_WRITE_MAX > MBEDTLS_SSL_OUT_CONTENT_LEN
#error "WEB TCP CLIENT WRITE's writes must stay within one TLS record (#168)"
#endif
#define DEBUG_printf
TCP_CLIENT_T *TCP_CLIENT = NULL;
bool TCPClientKeeps(void) // (Kept, MMBasic.c)
{
    TCP_CLIENT_T *s = TCP_CLIENT;
    return s != NULL && s->connected && s->buffer != NULL && (Kept(s->buffer) || Kept(s->buffer_read) || Kept(s->buffer_write));
}
int streampointer = 0;
/* The length of the long string that WEB TCP SEND or WEB TCP CLIENT WRITE is to send, from the array a of n elements. Its
   first element is the program's to set, and was taken as it is: with one too long, what lies after the array went out */
int LongStringSent(const int64_t *a, int n)
{
    if (a[0] < 0 || a[0] > (n - 1) * 8)
        error("Invalid long string length");
    return a[0];
}
// Perform initialisation
TCP_CLIENT_T *tcp_client_init(void)
{
    TCP_CLIENT_T *state = calloc(1, sizeof(TCP_CLIENT_T));
    if (!state)
    {
        //        DEBUG_printf("failed to allocate state\n");
        return NULL;
    }
    //  ip4addr_aton(TEST_TCP_SERVER_IP, &state->remote_addr);
    return state;
}
/* The lookup a TCP or TLS client command is waiting for (0: none) and its answer (1 found, -1 not). Each lookup
   passes its own number to tcp_dns_found, not the client's state: lwIP can answer up to about 7 s for each DNS
   server later, after the command has given up (its timeout, Ctrl-C) and its state has been freed (by the error's
   do_end, or WEB CLOSE TCP CLIENT), and the answer was written into that memory or, a failure, freed it again.
   The answer is now taken by the command that is waiting for it, if it still is (reported by Gerad, 7.00.00
   review H8). */
static uint32_t tcp_dns_wait = 0;
static int tcp_dns_result = 0;
static ip_addr_t tcp_dns_addr;
void tcp_dns_found(const char *hostname, const ip_addr_t *ipaddr, void *arg)
{
    if ((uint32_t)(uintptr_t)arg != tcp_dns_wait)
        return; // the late answer to a command that has stopped waiting
    tcp_dns_wait = 0;
    if (ipaddr)
    {
        tcp_dns_addr = *ipaddr;
        tcp_dns_result = 1;
    }
    else
        tcp_dns_result = -1;
}
/* The address of the TCP or TLS server called name, into *addr, waiting up to timeout ms for the DNS (tcp_dns_found).
   what names it in the status line ("tcp address ..."); WEB TFTP's lookup is this one too (MMtftpclient.c). */
void tcp_dns_lookup(char *name, ip_addr_t *addr, int timeout, char *notfound, const char *what)
{
    static uint32_t count = 0;
    ip_addr_t found;
    if (++count == 0)
        count = 1; // (0 means no lookup)
    tcp_dns_wait = count;
    tcp_dns_result = 0;
    int err = dns_gethostbyname(name, &found, tcp_dns_found, (void *)(uintptr_t)count);
    if (err == ERR_OK)
    { // answered from the cache: no callback comes
        tcp_dns_wait = 0;
        *addr = found;
        return;
    }
    if (err != ERR_INPROGRESS)
    {
        tcp_dns_wait = 0;
        error(notfound);
    }
    Timer4 = timeout;
    while (tcp_dns_wait && Timer4) // (the answer, found or not, clears tcp_dns_wait)
        if (startupcomplete)
            { cyw43_arch_poll(); NetYield(); }
    tcp_dns_wait = 0; // from here on an answer is late
    web_async_check_error();
    if (tcp_dns_result < 0)
        error("$ dns request failed", what);
    if (tcp_dns_result == 0)
        error("Failed to convert web address");
    *addr = tcp_dns_addr;
    if (!optionsuppressstatus)
    {
        char buff[STRINGSIZE] = {0};
        sprintf(buff, "%s address %s\r\n", what, ip4addr_ntoa(addr));
        MMPrintString(buff);
    }
}
static err_t tcp_client_close(void *arg)
{
    TCP_CLIENT_T *state = (TCP_CLIENT_T *)arg;
    err_t err = ERR_OK;
    if (state->tcp_pcb != NULL)
    {
        struct altcp_pcb *pcb = (struct altcp_pcb *)state->tcp_pcb;
        altcp_arg(pcb, NULL);
        altcp_poll(pcb, NULL, 0);
        altcp_sent(pcb, NULL);
        altcp_recv(pcb, NULL);
        altcp_err(pcb, NULL);
        err = altcp_close(pcb);
        if (err != ERR_OK)
        {
            altcp_abort(pcb);
            err = ERR_ABRT;
        }
        state->tcp_pcb = NULL;
    }
    return err;
}
static err_t tcp_client_sent(void *arg, struct altcp_pcb *tpcb, u16_t len)
{
    return ERR_OK;
}

static void tcp_client_err(void *arg, err_t err)
{
    /* lwIP frees the pcb after this callback, whatever the code: drop our
       reference for every error, ERR_ABRT too, so nothing closes it again.
       ERR_ABRT is not only an abort of our own (tcp_client_close takes this
       callback off before it closes or aborts).  The TLS layer gives it when
       the server closes a connection that has finished its handshake but
       passed no data up yet, and then frees the pcb: the pointer kept here
       was closed again by WEB CLOSE TCP CLIENT, the next WEB OPEN or RUN, on
       freed memory (a hard fault in altcp_poll on the Colour Maximite 2).
       With connected false a later REQUEST stops with "No connection".
       Issue #166. */
    TCP_CLIENT_T *state = (TCP_CLIENT_T *)arg;
    if (state)
    {
        state->tcp_pcb = NULL;
        state->connected = false;
    }
    if (err != ERR_ABRT)
    {
        /* Include the err_t code for diagnosis. For TLS connections this is
           usually ERR_ABRT (above, silently ignored) or ERR_CLSD/ERR_RST
           when the server reset us mid-handshake; in either case a
           verification failure on the upper TLS layer is the most common
           root cause. tls_state in MMTCPclient.c marks state->tls so the
           message hints at TLS. */
        char buf[64];
        snprintf(buf, sizeof(buf), "%s client error %d",
                 (state && state->tls) ? "TLS" : "TCP", (int)err);
        web_async_set_error(buf);
    }
}
/* p's data added to the array of the command that is reading, whose length word is the element before it */
static void tcp_client_store(TCP_CLIENT_T *state, struct pbuf *p)
{
    /* int, not uint16_t: an array of 8192 elements or more has 64 KB or
       more of room, which wrapped to 0 (nothing copied: "No response
       from server") or to less than the packet (the rest acknowledged
       and lost). The length passed below is still at most p->tot_len,
       so it fits pbuf_copy_partial's u16. Issue #160. */
    const int buffer_left = state->BUF_SIZE - state->buffer_len;
    state->buffer_len += pbuf_copy_partial(p, (void *)state->buffer + state->buffer_len,
                                           p->tot_len > buffer_left ? buffer_left : p->tot_len, 0);
    cyw43_arch_lwip_begin();
    uint64_t *x = (uint64_t *)state->buffer;
    x--;
    *x = state->buffer_len;
    cyw43_arch_lwip_end();
}
/* What arrives while no command is reading is kept for the next WEB TCP CLIENT READ, in lwIP's own buffers: a
   server's greeting, or an answer to a WEB TCP CLIENT WRITE, that came before the READ was called. It was dropped,
   and the READ gave "No response from server" (the conformance tests, 11 December 2026). None is added once
   TCP_CLIENT_KEEP buffers are held, so that a program that never reads cannot use up the pool that the whole network
   shares: 10 KB at least is kept, as short packets, each of which has a buffer, are joined up. (The last one added can
   be a chain, lwIP's out-of-order packets joined to the one that was missing: up to the receive window's worth more.)
   What comes after is dropped, as all of it was, so a READ called while more is still coming has a gap after what was
   kept. It is acknowledged as it comes, kept or not: if the window were left closed, a program that only writes, and
   whose server answers each write, would stop the server in the end. False if p is not kept. */
#define TCP_CLIENT_KEEP 8
static bool tcp_client_keep(TCP_CLIENT_T *state, struct pbuf *p)
{
    if (state->kept == NULL)
    {
        state->kept = p;
        return true;
    }
    if (pbuf_clen(state->kept) >= TCP_CLIENT_KEEP)
    {
        if (state->kept->tot_len > (TCP_CLIENT_KEEP - 1) * TCP_MSS)
            return false;
        struct pbuf *joined = pbuf_clone(PBUF_RAW, PBUF_POOL, state->kept);
        if (joined == NULL)
            return false;
        pbuf_free(state->kept);
        state->kept = joined;
    }
    pbuf_cat(state->kept, p);
    return true;
}
// what was kept goes into the array of the command that is reading (store), or is dropped
static void tcp_client_kept(TCP_CLIENT_T *state, bool store)
{
    struct pbuf *p = state->kept;
    if (p == NULL)
        return;
    state->kept = NULL;
    if (store)
        tcp_client_store(state, p);
    pbuf_free(p);
}
err_t tcp_client_recv(void *arg, struct altcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    TCP_CLIENT_T *state = (TCP_CLIENT_T *)arg;
    if (!p)
    {
        /* Remote sent FIN — mark the state dead but do NOT close from inside
           the recv callback. Calling altcp_close (and especially altcp_recv
           with NULL) while we're still inside the callback for this pcb has
           been observed to break subsequent connections that share the same
           altcp_tls config — the next handshake completes but data never
           flows back to recv. The actual close happens cleanly when the
           user's WEB CLOSE TCP CLIENT runs (or the implicit close at the
           next WEB OPEN TCP/TLS CLIENT). The pcb sits in CLOSE_WAIT until
           then, which is bounded because TCP_CLIENT only ever holds one. */
        state->connected = false;
        return ERR_OK;
    }
    if (p->tot_len > 0)
    {
        if (state->buffer != NULL)
        {
            /* WebInCallback: routinechecks' heartbeat must not toggle the LED
               here. That is a WiFi-chip ioctl, and while it waits the driver
               hands any packet that has arrived to lwIP, which came back into
               this callback: the rest of the reply was copied in first and
               this packet went at the end (6.04.00 RC2 onwards, when the
               heartbeat moved to routinechecks). */
            WebInCallback++;
            routinechecks(); // don't know why I'm doing this but it solves a race condition for the RP2350
            WebInCallback--;
            tcp_client_store(state, p);
        }
        /* Consume from lwIP even when no receive buffer is armed. A server that
           speaks first — notably SMTP-over-TLS, which sends its 220 greeting the
           instant the handshake completes, before any WEB TCP CLIENT READ/REQUEST
           has set state->buffer — would otherwise make us write through a NULL
           state->buffer (precise BusFault at OPEN time). The data is kept for the
           next READ instead (tcp_client_keep). */
        altcp_recved(tpcb, p->tot_len);
        if (state->buffer == NULL && tcp_client_keep(state, p))
            return ERR_OK; // (p is kept, not freed)
    }
    pbuf_free(p);
    return ERR_OK;
}
err_t tcp_client_recv_stream(void *arg, struct altcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    TCP_CLIENT_T *state = (TCP_CLIENT_T *)arg;
    if (!p)
    {
        /* See note in tcp_client_recv — defer close to the user/main thread
           to avoid corrupting the shared altcp_tls config state. */
        state->connected = false;
        return ERR_OK;
    }
    if (p->tot_len > 0)
    {
        /* Guard against unsolicited data before a STREAM buffer is armed (same
           NULL-deref hazard as tcp_client_recv — e.g. a server that speaks
           first). Drop it rather than fault, but still consume from lwIP. */
        if (state->buffer != NULL && state->buffer_write != NULL && state->buffer_read != NULL)
        {
            /* For chained pbufs we need to walk the chain — payload is only the
               first segment. Use pbuf_get_at to avoid that complication. */
            for (int j = 0; j < p->tot_len; j++)
            {
                state->buffer[*state->buffer_write] = pbuf_get_at(p, j);
                *state->buffer_write = (*state->buffer_write + 1) % state->BUF_SIZE; // advance head
                if (*state->buffer_write == *state->buffer_read)
                {
                    *state->buffer_read = (*state->buffer_read + 1) % state->BUF_SIZE; // discard oldest
                }
            }
        }
        altcp_recved(tpcb, p->tot_len);
    }
    pbuf_free(p);
    return ERR_OK;
}
static err_t tcp_client_connected(void *arg, struct altcp_pcb *tpcb, err_t err)
{
    TCP_CLIENT_T *state = (TCP_CLIENT_T *)arg;
    if (err != ERR_OK)
    {
        char buf[64];
        snprintf(buf, sizeof(buf), "connect failed %d", (int)err);
        web_async_set_error(buf);
        return err;
    }
    if (!optionsuppressstatus)
        MMPrintString("Connected\r\n");
    state->connected = true;
    return ERR_OK;
}

/* hostname_for_sni is non-NULL only for the TLS path AND only when the user
   typed a name (not a dotted-quad). Passes through to mbedtls_ssl_set_hostname
   so the server can return the correct virtual-host certificate. */
static bool tcp_client_open(void *arg, const char *hostname_for_sni)
{
    TCP_CLIENT_T *state = (TCP_CLIENT_T *)arg;
    char buff[STRINGSIZE] = {0};
    sprintf(buff, "Connecting to %s port %u%s\r\n",
            ip4addr_ntoa(&state->remote_addr), state->TCP_PORT,
            state->tls ? " (TLS)" : "");
    if (!optionsuppressstatus)
        MMPrintString(buff);

    struct altcp_pcb *pcb = NULL;
    if (state->tls)
    {
#ifdef PICOMITEWEB_TLS
        struct altcp_tls_config *cfg = picomite_tls_get_client_config();
        if (!cfg)
        {
            error("failed to create TLS config");
            return false;
        }
        pcb = altcp_tls_new(cfg, IP_GET_TYPE(&state->remote_addr));
        if (pcb && hostname_for_sni)
        {
            mbedtls_ssl_context *ssl = altcp_tls_context(pcb);
            if (ssl)
                mbedtls_ssl_set_hostname(ssl, hostname_for_sni);
        }
#else
        error("TLS not built in");
        return false;
#endif
    }
    else
    {
        pcb = altcp_tcp_new_ip_type(IP_GET_TYPE(&state->remote_addr));
    }
    state->tcp_pcb = pcb;
    if (!pcb)
    {
        error("failed to create pcb");
        return false;
    }

    altcp_arg(pcb, state);
    altcp_sent(pcb, tcp_client_sent);
    if (state->buffer_write == NULL)
        altcp_recv(pcb, tcp_client_recv);
    else
        altcp_recv(pcb, tcp_client_recv_stream);
    altcp_err(pcb, tcp_client_err);
    /* (#168, as FUZIX #52) a TLS connection's own poll, which sends a record that mbedTLS still holds, runs only when
       the application asks for a poll: every second, then (a plain connection's does nothing). tcp_client_close
       takes it off again */
    altcp_poll(pcb, NULL, 2);

    state->buffer_len = 0;

    err_t err = altcp_connect(pcb, &state->remote_addr, state->TCP_PORT, tcp_client_connected);
    return err == ERR_OK;
}
/* Point the receive callbacks at nothing, leaving the connection alone.
 *
 * state->buffer is the caller's BASIC array, and the callbacks write into it
 * - including eight bytes in FRONT of it, the LongString length.  A timeout
 * error() longjmps straight out of the command with that pointer still
 * armed and the connection still open, so a reply that turns up afterwards
 * is written into whatever owns that memory by then.  Demonstrated on a
 * PicoMiteHDMIWEB against a server that answered eight seconds after a two
 * second timeout: the request's LOCAL buffer was freed when its SUB
 * returned, the next DIM was handed the same block, and all 201 elements of
 * it were overwritten.  Reported as "my program exits with an error, then a
 * few seconds later the CPU restarts".
 *
 * Both recv callbacks already handle a NULL buffer: they consume from lwIP,
 * and tcp_client_recv keeps the data for a READ (tcp_client_keep) where the
 * stream's drops it.  So a late reply is read by a following READ, or dropped
 * by a following REQUEST, each of which arms a buffer again.
 *
 * Not a close: the connection may still be wanted.  close_tcpclient() is the
 * stronger form, used where the pcb itself is no use any more. */
static void tcp_client_disarm(TCP_CLIENT_T *state)
{
    if (!state)
        return;
    state->buffer = NULL;
    state->buffer_write = NULL;
    state->buffer_read = NULL;
    state->buffer_len = 0;
}

void close_tcpclient(void)
{
    TCP_CLIENT_T *state = TCP_CLIENT;
    if (!state)
        return;
    tcp_client_close(state);
    tcp_client_kept(state, false);
    free(state);
    TCP_CLIENT = NULL;
}

int cmd_tcpclient(void)
{
    unsigned char *tp;
    tp = checkstring(cmdline, (unsigned char *)"OPEN TCP CLIENT");
    if (tp)
    {
        int timeout = 5000;
        getcsargs(&tp, 5);
        if (argc < 3)
            SyntaxError();
        ;
        ip4_addr_t remote_addr;
        ip_addr_t addr;
        /* (the arguments, the TLS config and the address first: an error in any leaves no half-made client, which
           WEB TLS CA would refuse on, "Close the TLS client connection first", until the next wipe. 15 Dec 2026) */
        char *IP = (char *)getCstring(argv[0]);
        int port = getint(argv[2], 1, 65535);
        if (argc == 5)
            timeout = getint(argv[4], 1, 100000);
        int dots = 0;
        for (const char *p = IP; *p; p++)
            if (*p == '.')
                dots++;
        if (dots == 3 && ip4addr_aton(IP, &remote_addr))
            addr = remote_addr;
        else
            tcp_dns_lookup(IP, &addr, timeout, "Failed to find TCP address", "tcp");
        if (TCP_CLIENT)
            close_tcpclient();
        TCP_CLIENT_T *state = tcp_client_init();
        TCP_CLIENT = state;
        state->TCP_PORT = port;
        state->buffer_write = NULL;
        state->remote_addr = addr;
        if (!tcp_client_open(state, NULL))
        {
            close_tcpclient();
            error("Failed to open client");
        }

        Timer4 = timeout;
        while (!state->connected && Timer4)
            if (startupcomplete)
                { cyw43_arch_poll(); NetYield(); }
        if (!state->connected)
            close_tcpclient(); // (before an error, as below: a refused connection as a timeout)
        web_async_check_error();
        if (!Timer4)
        {
            /* Same reasoning as the TLS handshake timeout below: tear the
               half-open pcb down before longjmping out, rather than leave
               its callbacks registered for the next poll to service. */
            close_tcpclient();
            error("No response from client");
        }
        return 1;
    }
    tp = checkstring(cmdline, (unsigned char *)"OPEN TCP STREAM");
    if (tp)
    {
        int timeout = 5000;
        getcsargs(&tp, 5);
        if (argc < 3)
            SyntaxError();
        ;
        ip4_addr_t remote_addr;
        ip_addr_t addr;
        /* (the arguments, the TLS config and the address first: an error in any leaves no half-made client, which
           WEB TLS CA would refuse on, "Close the TLS client connection first", until the next wipe. 15 Dec 2026) */
        char *IP = (char *)getCstring(argv[0]);
        int port = getint(argv[2], 1, 65535);
        if (argc == 5)
            timeout = getint(argv[4], 1, 100000);
        int dots = 0;
        for (const char *p = IP; *p; p++)
            if (*p == '.')
                dots++;
        if (dots == 3 && ip4addr_aton(IP, &remote_addr))
            addr = remote_addr;
        else
            tcp_dns_lookup(IP, &addr, timeout, "Failed to find TCP address", "tcp");
        if (TCP_CLIENT)
            close_tcpclient();
        TCP_CLIENT_T *state = tcp_client_init();
        TCP_CLIENT = state;
        state->TCP_PORT = port;
        state->buffer_write = &streampointer;
        state->remote_addr = addr;
        if (!tcp_client_open(state, NULL))
        {
            close_tcpclient();
            error("Failed to open client");
        }

        Timer4 = timeout;
        while (!state->connected && Timer4)
        {
            {
                if (startupcomplete)
                    { ProcessWeb(0); NetYield(); }
            }
        }
        if (!Timer4)
        {
            /* Same reasoning as the TLS handshake timeout below: tear the
               half-open pcb down before longjmping out, rather than leave
               its callbacks registered for the next poll to service. */
            close_tcpclient();
            error("No response from client");
        }
        return 1;
    }

#ifdef PICOMITEWEB_TLS
    /* OPEN TLS CLIENT / OPEN TLS STREAM — same arguments as the plain TCP
       variants. The hostname (when not a dotted-quad IP literal) is also used
       as the SNI hostname so virtual-host HTTPS servers return the right
       certificate. Peer-cert verification is currently DISABLED (no CA bundle
       baked in). */
    tp = checkstring(cmdline, (unsigned char *)"OPEN TLS CLIENT");
    if (tp)
    {
        int timeout = 5000;
        getcsargs(&tp, 5);
        if (argc < 3)
            SyntaxError();
        ;
        ip4_addr_t remote_addr;
        ip_addr_t addr;
        /* (the arguments, the TLS config and the address first: an error in any leaves no half-made client, which
           WEB TLS CA would refuse on, "Close the TLS client connection first", until the next wipe. 15 Dec 2026) */
        char *IP = (char *)getCstring(argv[0]);
        int port = getint(argv[2], 1, 65535);
        if (argc == 5)
            timeout = getint(argv[4], 1, 100000);
        picomite_tls_get_client_config(); // (its error, "Run WEB TLS CA again", here: tcp_client_open takes it again)
        int dots = 0;
        for (const char *p = IP; *p; p++)
            if (*p == '.')
                dots++;
        bool is_ip = (dots == 3 && ip4addr_aton(IP, &remote_addr));
        if (is_ip)
            addr = remote_addr;
        else
            tcp_dns_lookup(IP, &addr, timeout, "Failed to find TLS address", "tcp");
        if (TCP_CLIENT)
            close_tcpclient();
        TCP_CLIENT_T *state = tcp_client_init();
        TCP_CLIENT = state;
        state->TCP_PORT = port;
        state->buffer_write = NULL;
        state->tls = true;
        state->remote_addr = addr;
        if (!tcp_client_open(state, is_ip ? NULL : IP))
        {
            close_tcpclient();
            error("Failed to open TLS client");
        }

        Timer4 = timeout;
        while (!state->connected && Timer4)
            if (startupcomplete)
                { cyw43_arch_poll(); NetYield(); }
        if (!state->connected)
        {
            /* Handshake never completed (timeout or async TLS error). Tear the
               half-open TLS pcb down BEFORE we longjmp out, otherwise its altcp
               callbacks stay registered and the next ProcessWeb/cyw43_arch_poll
               services a dead handshake and hard-faults — the "error message
               then a crash a moment later" symptom. close_tcpclient() NULLs all
               callbacks and aborts the pcb, so the following error() unwinds
               cleanly. web_async_check_error() surfaces a specific TLS error
               (e.g. a cert that overflows MBEDTLS_SSL_IN_CONTENT_LEN) if one was
               flagged; otherwise fall through to the generic timeout. */
            close_tcpclient();
            web_async_check_error();
            error("No response from TLS server (handshake timeout)");
        }
        web_async_check_error();
        return 1;
    }
    tp = checkstring(cmdline, (unsigned char *)"OPEN TLS STREAM");
    if (tp)
    {
        int timeout = 5000;
        getcsargs(&tp, 5);
        if (argc < 3)
            SyntaxError();
        ;
        ip4_addr_t remote_addr;
        ip_addr_t addr;
        /* (the arguments, the TLS config and the address first: an error in any leaves no half-made client, which
           WEB TLS CA would refuse on, "Close the TLS client connection first", until the next wipe. 15 Dec 2026) */
        char *IP = (char *)getCstring(argv[0]);
        int port = getint(argv[2], 1, 65535);
        if (argc == 5)
            timeout = getint(argv[4], 1, 100000);
        picomite_tls_get_client_config(); // (its error, "Run WEB TLS CA again", here: tcp_client_open takes it again)
        int dots = 0;
        for (const char *p = IP; *p; p++)
            if (*p == '.')
                dots++;
        bool is_ip = (dots == 3 && ip4addr_aton(IP, &remote_addr));
        if (is_ip)
            addr = remote_addr;
        else
            tcp_dns_lookup(IP, &addr, timeout, "Failed to find TLS address", "tcp");
        if (TCP_CLIENT)
            close_tcpclient();
        TCP_CLIENT_T *state = tcp_client_init();
        TCP_CLIENT = state;
        state->TCP_PORT = port;
        state->buffer_write = &streampointer;
        state->tls = true;
        state->remote_addr = addr;
        if (!tcp_client_open(state, is_ip ? NULL : IP))
        {
            close_tcpclient();
            error("Failed to open TLS client");
        }

        Timer4 = timeout;
        while (!state->connected && Timer4)
        {
            if (startupcomplete)
                { ProcessWeb(0); NetYield(); }
        }
        if (!state->connected)
        {
            /* See OPEN TLS CLIENT above: tear down the half-open handshake
               before erroring so a later poll can't fault on dead callbacks. */
            close_tcpclient();
            web_async_check_error();
            error("No response from TLS server (handshake timeout)");
        }
        web_async_check_error();
        return 1;
    }
#endif /* PICOMITEWEB_TLS */

    tp = checkstring(cmdline, (unsigned char *)"TCP CLIENT REQUEST");
    if (tp)
    {
        int64_t *dest = NULL;
        uint8_t *q = NULL;
        int size = 0, timeout = 5000;
        getcsvaluesbut(&tp, 5, ARG_LEAVE(1));
        TCP_CLIENT_T *state = TCP_CLIENT;
        if (!state)
            error("No connection");
        if (!state->connected)
            error("No connection");
        if (argc < 3)
            SyntaxError();
        ;
        char *request = (char *)getstringkept(argv, argc, 0);
        /* BUF_SIZE is the capacity of the PAYLOAD, which starts at element 1 -
           element 0 carries the length.  Sizing it from the whole array let the
           receive callback write 8 bytes past the end of the array, and in
           STREAM this same value is the ring buffer modulus. */
        size = (parseintegerarray(argv[2], &dest, 2, 1, NULL, true, NULL) - 1) * 8;
        if (size < 8)
            error("Array too small");
        dest[0] = 0;
        q = (uint8_t *)&dest[1];
        if (argc == 5)
            timeout = getint(argv[4], 1, 100000);
        state->BUF_SIZE = size;
        state->buffer = q;
        tcp_client_kept(state, false); // (from before the request, so no answer to it)
        state->buffer_len = 0;
        err_t err = altcp_write((struct altcp_pcb *)state->tcp_pcb, &request[1], (uint32_t)request[0], 0);
        if (err)
            error("write failed %", err);
        altcp_output((struct altcp_pcb *)state->tcp_pcb); /* now, not at TCP's next look at the connection */
        Timer4 = timeout;
        while (!state->buffer_len && Timer4)
            { ProcessWeb(0); NetYield(); }
        if (!Timer4)
        {
            tcp_client_disarm(state); /* the reply may still be coming */
            error("No response from server");
        }
        else
            Timer4 = 500;
        while (Timer4)
            { ProcessWeb(0); NetYield(); }
        tcp_client_disarm(state); /* the command is over: data after it must not land in the array, which may be a LOCAL */
        return 1;
    }
    /* WEB TCP CLIENT READ array%() [, timeout]
       Read what the server has sent since the last command, or wait for the
       next data it sends, WITHOUT transmitting anything first. Use this to
       consume an unsolicited greeting (e.g. the SMTP 220 banner) before
       issuing EHLO, so we are not flagged as an
       "early talker" by anti-spam MTAs that delay/withhold the banner and
       tarpit clients that speak first. Same buffer semantics as REQUEST. */
    tp = checkstring(cmdline, (unsigned char *)"TCP CLIENT READ");
    if (tp)
    {
        int64_t *dest = NULL;
        uint8_t *q = NULL;
        int size = 0, timeout = 5000;
        getcsvaluesbut(&tp, 3, ARG_LEAVE(0));
        TCP_CLIENT_T *state = TCP_CLIENT;
        if (!state)
            error("No connection");
        if (!state->connected && !state->kept) // (what a server sent before it closed can still be read)
            error("No connection");
        if (argc < 1)
            SyntaxError();
        ;
        /* BUF_SIZE is the capacity of the PAYLOAD, which starts at element 1 -
           element 0 carries the length.  Sizing it from the whole array let the
           receive callback write 8 bytes past the end of the array, and in
           STREAM this same value is the ring buffer modulus. */
        size = (parseintegerarray(argv[0], &dest, 1, 1, NULL, true, NULL) - 1) * 8;
        if (size < 8)
            error("Array too small");
        dest[0] = 0;
        q = (uint8_t *)&dest[1];
        if (argc == 3)
            timeout = getint(argv[2], 1, 100000);
        state->BUF_SIZE = size;
        state->buffer = q;
        state->buffer_len = 0;
        tcp_client_kept(state, true); // what came before this command (tcp_client_keep)
        Timer4 = timeout;
        while (!state->buffer_len && Timer4)
            { ProcessWeb(0); NetYield(); }
        if (!Timer4)
        {
            tcp_client_disarm(state); /* the reply may still be coming */
            error("No response from server");
        }
        else
            Timer4 = 500;
        while (Timer4)
            { ProcessWeb(0); NetYield(); }
        tcp_client_disarm(state); /* the command is over: data after it must not land in the array, which may be a LOCAL */
        return 1;
    }
    /* WEB TCP CLIENT WRITE longstring%() [, timeout]
       Push the entire contents of a LongString to the server in one call,
       segmented to the available TCP send buffer, WITHOUT waiting for a reply.
       Use this to stream a large payload (e.g. a base64 attachment) inside an
       SMTP DATA block far faster than many small REQUESTs: there is no
       per-chunk round-trip wait and the 255-byte string limit does not apply.
       Data is copied into lwIP (TCP_WRITE_FLAG_COPY) so the BASIC array may be
       cleared/reused as soon as the command returns. Read the server's reply
       with a following REQUEST (e.g. the terminating "." for SMTP). */
    tp = checkstring(cmdline, (unsigned char *)"TCP CLIENT WRITE");
    if (tp)
    {
        int64_t *src = NULL;
        int timeout = 10000;
        getcsvaluesbut(&tp, 3, ARG_LEAVE(0));
        TCP_CLIENT_T *state = TCP_CLIENT;
        if (!state)
            error("No connection");
        if (!state->connected)
            error("No connection");
        if (argc < 1)
            SyntaxError();
        ;
        uint32_t len = parseintegerarray(argv[0], &src, 1, 1, NULL, true, NULL);
        if (argc == 3)
            timeout = getint(argv[2], 1, 100000);
        len = LongStringSent(src, len);
        uint8_t *data = (uint8_t *)&src[1];     // payload bytes start after the length word
        uint32_t sent = 0;
        Timer4 = timeout;
        /* Baseline send-buffer size with nothing in flight; in-flight (unacked)
           bytes = INFLIGHT_BASE - current sndbuf. */
        uint16_t inflight_base = altcp_sndbuf((struct altcp_pcb *)state->tcp_pcb);
        if (inflight_base == 0)
            inflight_base = 2048; /* defensive: assume one record's worth */
        /* Cap of un-acknowledged data we allow in flight. Each encrypted TLS
           record on the wire is a libc/C-heap pbuf; on RP2040 the C heap is
           small and malloc PANICS on exhaustion (PICO_MALLOC_PANIC), so a big
           WRITE that queued many records before any ACK freed them crashed
           ("Out of memory") right after DATA. Throttling per-write size alone
           was not enough — a single ProcessWeb(0) does not wait for ACKs, so
           records still piled up within one WRITE. Bounding in-flight to ~1.5 KB
           (validated: an ~1.7 KB flush worked, ~8.7 KB did not) and draining
           until ACKs catch up keeps the pbuf footprint within the C heap. */
        const uint32_t INFLIGHT_CAP = 1536;
        while (sent < len && Timer4)
        {
            /* Drain (pump ACKs) until in-flight drops below the cap and there is
               real room, before queueing another record. */
            uint16_t space;
            for (;;)
            {
                space = altcp_sndbuf((struct altcp_pcb *)state->tcp_pcb);
                uint32_t inflight = (space < inflight_base) ? (uint32_t)(inflight_base - space) : 0;
                if (!Timer4 || (inflight <= INFLIGHT_CAP && space >= 512))
                    break;
                altcp_output((struct altcp_pcb *)state->tcp_pcb);
                { ProcessWeb(0); NetYield(); }
            }
            if (!Timer4)
                break;
            uint32_t n = len - sent;
            if (n > space)
                n = space;
            if (n > TCP_CLIENT_WRITE_MAX) /* one record at a time (#168) */
                n = TCP_CLIENT_WRITE_MAX;
            err_t err = altcp_write((struct altcp_pcb *)state->tcp_pcb, data + sent, (uint16_t)n, TCP_WRITE_FLAG_COPY);
            if (err == ERR_OK)
            {
                sent += n;
                altcp_output((struct altcp_pcb *)state->tcp_pcb);
                { ProcessWeb(0); NetYield(); }
            }
            else if (err == ERR_MEM)
            {
                /* momentarily out of pbufs — drain and retry the same segment */
                altcp_output((struct altcp_pcb *)state->tcp_pcb);
                { ProcessWeb(0); NetYield(); }
            }
            else
                error("write failed %", err);
        }
        altcp_output((struct altcp_pcb *)state->tcp_pcb);
        { ProcessWeb(0); NetYield(); }
        if (sent < len)
            error("Send timeout");
        return 1;
    }
    tp = checkstring(cmdline, (unsigned char *)"TCP CLIENT STREAM");
    if (tp)
    {
        void *ptr1 = NULL;
        int64_t *dest = NULL;
        uint8_t *q = NULL;
        int size = 0;
        int *where[2]; // where in the array the program reads next, and the data goes next
        getcsargs(&tp, 7);
        if (argc != 7)
            SyntaxError();
        ;
        char *request = NULL;
        if (isnamestartsym((uint8_t)*argv[0]) && *skipvar(argv[0], true) == 0 && FindSubFun(argv[0], 1) < 0) // (a FUNCTION's call is no variable: issue #102)
        { /* a string variable: request points at its own data, which lwIP sends
             without copying and keeps until the server acknowledges it, after
             STREAM has returned (an expression's is temporary memory) */
            void *rv = findvar(argv[0], V_FIND | V_NOFIND_NULL);
            if (rv != NULL)
                RequireGlobal(rv);
            if (rv != NULL && (FoundType() & T_STR))
                request = rv; // (evaluated as well, a FUNCTION in its index was called twice)
        }
        if (request == NULL)
            request = (char *)getstring(argv[0]);
        /* BUF_SIZE is the capacity of the PAYLOAD, which starts at element 1 -
           element 0 carries the length.  Sizing it from the whole array let the
           receive callback write 8 bytes past the end of the array, and in
           STREAM this same value is the ring buffer modulus. */
        size = (parseintegerarray(argv[2], &dest, 2, 1, NULL, true, NULL) - 1) * 8;
        if (size < 8)
            error("Array too small");
        RequireGlobal(dest); /* written by the receive callback in the background */
        q = (uint8_t *)&dest[1];
        for (int i = 0; i < 2; i++)
        {
            ptr1 = findvar(argv[4 + i * 2], V_FIND | V_NOFIND_ERR);
            RequireGlobal(ptr1);
            if (!(VREC(g_VarIndex)->type & T_INT) || DimIsAllocated(RAW_DIM((*VREC(g_VarIndex)), 0)))
                error("Argument % must be an integer", 3 + i);
            where[i] = (int *)ptr1;
        }
        TCP_CLIENT_T *state = TCP_CLIENT; // (now: a FUNCTION in the arguments can close it)
        if (!state || !state->connected)
            error("No connection");
        dest[0] = 0;
        state->buffer_read = where[0];
        state->buffer_write = where[1];
        state->BUF_SIZE = size;
        state->buffer = q;
        state->buffer_len = 0;
        err_t err = altcp_write((struct altcp_pcb *)state->tcp_pcb, &request[1], (uint32_t)request[0], 0);
        if (err)
            error("write failed %", err);
        altcp_output((struct altcp_pcb *)state->tcp_pcb); /* now: it went half a second later, at TCP's next look at the connection */
        return 1;
    }
    tp = checkstring(cmdline, (unsigned char *)"CLOSE TCP CLIENT");
    if (tp)
    {
        TCP_CLIENT_T *state = TCP_CLIENT;
        if (!state)
            error("No connection");
        close_tcpclient();
        return 1;
    }
    return 0;
}

#ifdef PICOMITEWEB_TLS
/* WEB TLS sub-commands.
   WEB TLS CA "filename"   — Load a CA bundle (PEM or DER) from the filesystem
                             and switch the TLS client config to
                             MBEDTLS_SSL_VERIFY_REQUIRED. Run WEB NTP first
                             so cert expiry verification has a real clock.
   WEB TLS NOVERIFY        — Drop any loaded CA, revert to no-verification
                             default (encrypted but not authenticated). */
/* WEB TLS CA and WEB TLS NOVERIFY free the shared client TLS config, and
   pico-sdk's altcp_tls_free_config() is not reference-counted: every open TLS
   session keeps the pointer mbedtls_ssl_setup() gave it.  So neither may run
   while a TLS connection that uses that config is open. */
static void tls_config_not_in_use(void)
{
    if (TCP_CLIENT != NULL && TCP_CLIENT->tls)
        error("Close the TLS client connection first");
    if (mqtt_tls_open())
        error("Close the MQTT connection first");
}

int cmd_tls(void)
{
    unsigned char *tp;
    tp = checkstring(cmdline, (unsigned char *)"TLS CA");
    if (tp)
    {
        getcsargs(&tp, 1);
        if (argc != 1)
            SyntaxError();
        char *fname = (char *)getCstring(argv[0]);
        tls_config_not_in_use();
        if (*fname == 0)
            error("Filename required");
        if (!ExistsFile(fname))
            error("Cannot find file");
        int size = FileSize(fname);
        if (size <= 0)
            error("Empty CA file");
        /* Allocate size + 1 so PEM is null-terminated for mbedtls_x509_crt_parse.
           Pass size+1 as ca_len so PEM detection works. DER will fail to
           parse with the trailing 0 but PEM is the common case for CA bundles. */
        int fn = FindFreeFileNbr();
        if (!BasicFileOpen(fname, fn, FA_READ))
            error("Cannot open CA file");
        unsigned char *buf = (unsigned char *)GetTempMainMemory(size + 1);
        UINT n_read = 0;
        FileGetData(fn, (char *)buf, size, &n_read);
        FileClose(fn);
        if ((int)n_read != size)
            error("Short read on CA file");
        buf[size] = 0;
        if (picomite_tls_set_ca(buf, (size_t)(size + 1)) != 0)
            error("Failed to parse CA bundle");
        if (!optionsuppressstatus)
            MMPrintString("TLS: CA bundle loaded, peer verification REQUIRED\r\n");
        return 1;
    }
    tp = checkstring(cmdline, (unsigned char *)"TLS NOVERIFY");
    if (tp)
    {
        tls_config_not_in_use();
        picomite_tls_clear_ca();
        if (!optionsuppressstatus)
            MMPrintString("TLS: peer verification DISABLED\r\n");
        return 1;
    }
    return 0;
}
#endif
