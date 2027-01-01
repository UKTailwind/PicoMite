/***********************************************************************************************************************
PicoMite MMBasic

MMtcpserver.c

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
#include "FileIO.h"
bool optionsuppressstatus = 0;
int TCP_PORT;
// #define //DEBUG_printf printf
#define DEBUG_printf
#define TCP_RECV_MAX 2048 // a request's segments put together until the program reads them (tcp_server_recv):
                          // a browser's header and a form's body; per connection, so kept small for the RP2040
const char httpheadersfail[] = "HTTP/1.0 404\r\n\r\n";
/* The files of the pages that WEB TRANSMIT PAGE is reading: 1 + the level of the call that sends it, 0 for any other
   file (ForceFileClose). One that an error in an {expression} left open is closed by the next WEB TRANSMIT PAGE (Gerad,
   7.00.00 review L3), but not that of a page that goes on, as a FUNCTION in its {expression} sends this one: while an
   {expression} is worked out ExplicitOff has that level's bit */
unsigned char WebPageFile[MAXOPENFILES + 1];
static void pages_left(void)
{
        for (int fn = 1; fn <= MAXOPENFILES; fn++)
                if (WebPageFile[fn] && !(ExplicitOff & (1ull << ((WebPageFile[fn] - 1) & 63))))
                        ForceFileClose(fn);
}
static void page_error(int fn, char *msg)
{
        FileClose(fn);
        error(msg);
}
TCP_SERVER_T *TCPstate = NULL;
static TCP_SERVER_T *tcp_server_init(void)
{
        /* On re-init, keep existing state so active client_pcb[] entries aren't
           silently dropped (their lwIP PCBs would leak in CLOSE_WAIT). */
        if (TCPstate)
                return TCPstate;
        /* C heap (NOT the MMBasic heap): the TCP server persists in the
           background across program RUNs, but InitHeap(true) wipes the MMBasic
           heap on every RUN — a CallocMemory'd TCPstate would be reclaimed
           while lwIP still holds the pointer, faulting on the next packet. */
        TCPstate = (TCP_SERVER_T *)calloc(1, sizeof(TCP_SERVER_T));
        if (!TCPstate)
                return NULL;
        TCPstate->telnet_pcb_no = 99;
        return TCPstate;
}
err_t tcp_server_close(void *arg, int pcb)
{
        if (pcb == 99)
                return ERR_OK;
        TCP_SERVER_T *state = (TCP_SERVER_T *)arg;
        err_t err = ERR_OK;
        if (state->client_pcb[pcb] == PCB_TIMED_OUT) // closed already: only the mark is left
                state->client_pcb[pcb] = NULL;
        if (state->client_pcb[pcb] != 0)
        {
                tcp_arg(state->client_pcb[pcb], NULL);
                tcp_sent(state->client_pcb[pcb], NULL);
                tcp_recv(state->client_pcb[pcb], NULL);
                tcp_err(state->client_pcb[pcb], NULL);
                tcp_poll(state->client_pcb[pcb], NULL, 0);
                err = tcp_close(state->client_pcb[pcb]);
                if (err != ERR_OK)
                {
                        tcp_abort(state->client_pcb[pcb]);
                        /* tcp_server_close runs from callback context when called by
                           tcp_server_err / tcp_server_recv FIN — defer the error to
                           avoid longjmping out of lwIP. The next ProcessWeb /
                           cyw43_arch_poll cycle will raise it. */
                        {
                                char buf[64];
                                snprintf(buf, sizeof(buf), "close failed %d, calling abort", (int)err);
                                web_async_set_error(buf);
                        }
                        err = ERR_ABRT;
                }
                // DEBUG_printf("Close success %x on pcb %x\r\n",state->client_pcb[pcb],pcb);
                state->recv_len[pcb] = 0;
                state->client_pcb[pcb] = NULL;
                FreeMemorySafe((void **)&state->buffer_recv[pcb]);
        }
        /* The slot is free: the next connection in it, an HTTP one perhaps, must neither get the console
           (TelnetPutC sent it to the slot telnet_pcb_no still named, when sending to a stalled telnet client
           timed out) nor a request already read (Gerad, 7.00.00 review M1) */
        state->inttrig[pcb] = 0;
        if (pcb == state->telnet_pcb_no)
                state->telnet_pcb_no = 99;
        return err;
}

/* The connection in this slot has gone. lwIP calls a pcb's error callback after freeing it (ERR_ABRT) or
   just before (ERR_RST), so the callback must not close it: it only forgets it. */
void tcp_server_forget(TCP_SERVER_T *state, int pcb)
{
        if (pcb == 99)
                return;
        state->recv_len[pcb] = 0;
        state->client_pcb[pcb] = NULL;
        FreeMemorySafe((void **)&state->buffer_recv[pcb]);
        state->inttrig[pcb] = 0; // (its request went with it: the next client here has made none yet)
}

static err_t tcp_server_result(void *arg, int status)
{
        return ERR_OK;
}

static err_t tcp_server_sent(void *arg, struct tcp_pcb *tpcb, u16_t len, int pcb)
{
        TCP_SERVER_T *state = (TCP_SERVER_T *)arg;
        ////DEBUG_printf("tcp_server_sent %u\r\n", len);
        state->pcbopentime[pcb] = time_us_64();
        state->sent_len[pcb] += len;
        return ERR_OK;
}
static err_t tcp_server_sent0(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
        return tcp_server_sent(arg, tpcb, len, 0);
}
static err_t tcp_server_sent1(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
        return tcp_server_sent(arg, tpcb, len, 1);
}
static err_t tcp_server_sent2(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
        return tcp_server_sent(arg, tpcb, len, 2);
}
static err_t tcp_server_sent3(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
        return tcp_server_sent(arg, tpcb, len, 3);
}
static err_t tcp_server_sent4(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
        return tcp_server_sent(arg, tpcb, len, 4);
}
static err_t tcp_server_sent5(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
        return tcp_server_sent(arg, tpcb, len, 5);
}
static err_t tcp_server_sent6(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
        return tcp_server_sent(arg, tpcb, len, 6);
}
static err_t tcp_server_sent7(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
        return tcp_server_sent(arg, tpcb, len, 7);
}
/* An answer goes out in pieces, and a client that leaves part way frees its number for the next one, which was then
   sent the rest of it. An answer begins here, and goes on while its own client is there. */
static void tcp_answer(TCP_SERVER_T *state, int pcb)
{
        state->answer[pcb] = state->connection[pcb];
}
static bool tcp_answering(TCP_SERVER_T *state, int pcb)
{
        return pcb_live(state->client_pcb[pcb]) && state->answer[pcb] == state->connection[pcb];
}
static void tcp_answer_close(TCP_SERVER_T *state, int pcb) // the end of it: the connection is closed, if it is still its client's
{
        if (tcp_answering(state, pcb) || !pcb_live(state->client_pcb[pcb])) // (one given up is freed by a late answer)
                tcp_server_close(state, pcb);
}
/* The program is sending an answer, so a request on another connection is waiting for it, not left without an answer:
   its time (ProcessWeb's check, net/WiFi.c) starts again. The connection sent on has waitacked's own limit. */
static void requests_wait(TCP_SERVER_T *state)
{
        uint64_t now = time_us_64();
        for (int i = 0; i < MaxPcb; i++)
                if (state->buffer_recv[i] && pcb_live(state->client_pcb[i]))
                        state->pcbopentime[i] = now;
}
err_t tcp_server_send_data(void *arg, struct tcp_pcb *tpcb, int pcb)
{
        TCP_SERVER_T *state = (TCP_SERVER_T *)arg;

        //    state->sent_len[pcb] = 0;
        //    if(pcb!=state->telnet_pcb_no)//DEBUG_printf("Writing %d bytes to client %x\r\n",state->to_send[pcb], (uint32_t)tpcb);
        // this method is callback from lwIP, so cyw43_arch_lwip_begin is not required, however you
        // can use this method to cause an assertion in debug mode, if this method is called when
        // cyw43_arch_lwip_begin IS needed
        err_t err;
        if (!pcb_live(tpcb)) // the connection has gone (closed, reset or timed out)
                return ERR_OK;
        if (pcb != state->telnet_pcb_no && !tcp_answering(state, pcb)) // it is another client's now
                return ERR_OK;
        /* Wait for room, 5 s at the most. tcp_write refuses with ERR_MEM what it has no room for now: lwIP's copies come
           from the C heap (10 KB), full after six segments, and over a USB Wi-Fi adapter (net/USBWiFi.c) the send buffer
           is full at 11,680 bytes, tcp_sndqueuelen always 0. The acknowledgements make room, so it is tried again: the
           connection was closed instead, and a WEB TCP SEND of more than 8.7 KB or a WEB TRANSMIT PAGE of more than
           7.3 KB was cut short, every time. Five segments at once, as WEB TRANSMIT FILE has, leave some of that heap for
           the other connections. Inside lwIP's callback (WebInCallback) a refusal is final: a poll there would run lwIP
           again inside itself. */
        const int telnet = pcb == state->telnet_pcb_no, most = telnet ? 6 : 4;
        const uint16_t client = state->connection[pcb];
        uint64_t limit = time_us_64() + 5000000;
        for (;;)
        {
                int full = tcp_sndqueuelen(tpcb) > most;
                // telnet's buffer is refilled at once, so lwIP gets a copy; the other senders keep theirs until sent
                err = full ? ERR_MEM : tcp_write(tpcb, state->buffer_sent[pcb], state->to_send[pcb], telnet ? TCP_WRITE_FLAG_COPY : 0);
                if (err != ERR_MEM || (WebInCallback && !full) || time_us_64() > limit)
                        break;
                if (telnet || WebInCallback)
                {
                        if (startupcomplete)
                                cyw43_arch_poll();
                }
                else
                { // a command's: Ctrl-C and the rest go on, as in waitacked
                        requests_wait(state);
                        CheckAbort();
                }
                if (state->client_pcb[pcb] != tpcb || state->connection[pcb] != client || (!telnet && !tcp_answering(state, pcb)))
                        return ERR_OK; // reset or aborted while we waited: tpcb is freed, or already the next client's
        }
        state->pcbopentime[pcb] = time_us_64();
        if (err != ERR_OK)
        {
                return tcp_server_close(state, pcb); // ERR_ABRT if it had to abort the pcb
        }
        /* tcp_write only queues.  Left there, the data went with the next segment to arrive or lwIP's timer, so
           a sender that waits for its acknowledgement got about one chunk every half second (#165).  Inside this
           pcb's own input processing (the 404 reply in tcp_server_recv) tcp_output does nothing and lwIP sends
           when it has finished.  Telnet is left to its own flush. */
        if (pcb != state->telnet_pcb_no)
                tcp_output(tpcb);
        return ERR_OK;
}
err_t tcp_server_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err, int pcb)
{
        //        static int count=0;
        TCP_SERVER_T *state = (TCP_SERVER_T *)arg;
        if (!p)
        {
                /* Remote sent FIN — close the PCB so it doesn't sit in CLOSE_WAIT */
                return tcp_server_close(state, pcb); // ERR_ABRT if it had to abort the pcb: lwIP must not touch it again
        }
        // this method is callback from lwIP, so cyw43_arch_lwip_begin is not required, however you
        // can use this method to cause an assertion in debug mode, if this method is called when
        // cyw43_arch_lwip_begin IS needed
        //        cyw43_arch_lwip_check();
        if (p->tot_len > 0)
        {
                if (!CurrentLinePtr || LoaderActive)
                { // deal with requests when we don't want them: at the prompt, or while a loadable program runs (the
                  // BASIC program that ran it cannot answer, and is not told of it)
                        if (!LoaderActive)
                        {
                                TCPreceived = 1;
                                if (TCPreceiveInterrupt != NULL) IntSignal();
                        }
                        tcp_recved(tpcb, p->tot_len);
                        // DEBUG_printf("Sending 404 on pcb %d, rbuff address is %x ",pcb, (uint32_t)state->buffer_recv[pcb]);
                        tcp_answer(state, pcb);
                        state->sent_len[pcb] = 0;
                        state->to_send[pcb] = state->total_sent[pcb] = strlen(httpheadersfail);
                        state->buffer_sent[pcb] = (unsigned char *)httpheadersfail;
                        if (pcb_live(state->client_pcb[pcb]))
                        {
                                /* Queue the reply and close: lwIP sends it before the FIN. No waiting for it here -
                                   checksent polls the radio, which would run lwIP again inside its own callback. */
                                if (tcp_server_send_data(state, state->client_pcb[pcb], pcb) == ERR_ABRT ||
                                    tcp_server_close(state, pcb) == ERR_ABRT)
                                {
                                        pbuf_free(p);
                                        return ERR_ABRT;
                                }
                        }
                }
                else
                {
                        /* A part of a request that comes before the program has read the part before it is added to
                           it, up to TCP_RECV_MAX bytes: it used to replace it, so a request in more than one segment
                           (a POST's body after its header) lost its start (reported by Gerad, 7.00.00 review M4).
                           More is refused: lwIP keeps it and offers it again once the program has read this. */
                        int old = (state->inttrig[pcb] && state->buffer_recv[pcb]) ? state->recv_len[pcb] : 0;
                        if (old && old + p->tot_len > TCP_RECV_MAX)
                                return ERR_MEM;
                        if (ContextOut) // (EDIT FILE: the program's variables go back into this heap)
                                return ERR_MEM;
                        /* GetMemoryNull, not GetMemory: an error() here would longjmp out of lwIP. (This used to set
                           OptionErrorSkip = 1 first, which also made the program skip every later error of its own
                           when ON ERROR SKIP had not been used since reset, and could longjmp to a stale ErrNext.) */
                        uint8_t *buf = GetMemoryNull(old + p->tot_len);
                        if (buf == NULL) // no room for it now: refuse the data, which lwIP keeps and offers again
                                return ERR_MEM; // (refused_data); what was here stays for the program to read
                        if (old)
                                memcpy(buf, state->buffer_recv[pcb], old);
                        FreeMemorySafe((void **)&state->buffer_recv[pcb]);
                        // DEBUG_printf("Tcp_HTTP_recv on pcb %d / %d\r\n",pcb, p->tot_len);
                        if (pbuf_copy_partial(p, buf + old, p->tot_len, 0) != p->tot_len)
                                MMPrintString("Warning: WebMite Internal error");
                        /* Null bytes in the body are replaced with spaces so BASIC
                           C-string operations on buffer_recv don't truncate. The actual
                           length is preserved via dest[0] in WEB TCP READ, but anyone
                           parsing binary request bodies will see corrupted data. */
                        for (int i = old; i < old + p->tot_len; i++)
                                if (buf[i] == 0)
                                        buf[i] = 32;
                        state->buffer_recv[pcb] = buf;
                        state->recv_len[pcb] = old + p->tot_len;
                        state->inttrig[pcb] = 1;
                        tcp_recved(tpcb, p->tot_len);
                        state->pcbopentime[pcb] = time_us_64();
                        TCPreceived = 1; // (once the data is here: with no room it fired with nothing to read)
                        if (TCPreceiveInterrupt != NULL) IntSignal();
                }
        }
        // DEBUG_printf("Stack pointer is %x free space on heap %u\r\n",((uint32_t)__get_MSP()),getFreeHeap());
        pbuf_free(p);
        return ERR_OK;
}

err_t tcp_server_recv0(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
        return tcp_server_recv(arg, tpcb, p, err, 0);
}
err_t tcp_server_recv1(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
        return tcp_server_recv(arg, tpcb, p, err, 1);
}
err_t tcp_server_recv2(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
        return tcp_server_recv(arg, tpcb, p, err, 2);
}
err_t tcp_server_recv3(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
        return tcp_server_recv(arg, tpcb, p, err, 3);
}
err_t tcp_server_recv4(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
        return tcp_server_recv(arg, tpcb, p, err, 4);
}
err_t tcp_server_recv5(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
        return tcp_server_recv(arg, tpcb, p, err, 5);
}
err_t tcp_server_recv6(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
        return tcp_server_recv(arg, tpcb, p, err, 6);
}
err_t tcp_server_recv7(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
        return tcp_server_recv(arg, tpcb, p, err, 7);
}

static void tcp_server_err(void *arg, err_t err, int pcb)
{
        // DEBUG_printf("tcp_client_err_fn %d\r\n", err);
        if (arg) // the pcb is freed (ERR_ABRT) or about to be (ERR_RST): forget it, never close it
                tcp_server_forget((TCP_SERVER_T *)arg, pcb);
}
static void tcp_server_err0(void *arg, err_t err)
{
        tcp_server_err(arg, err, 0);
}
static void tcp_server_err1(void *arg, err_t err)
{
        tcp_server_err(arg, err, 1);
}
static void tcp_server_err2(void *arg, err_t err)
{
        tcp_server_err(arg, err, 2);
}
static void tcp_server_err3(void *arg, err_t err)
{
        tcp_server_err(arg, err, 3);
}
static void tcp_server_err4(void *arg, err_t err)
{
        tcp_server_err(arg, err, 4);
}
static void tcp_server_err5(void *arg, err_t err)
{
        tcp_server_err(arg, err, 5);
}
static void tcp_server_err6(void *arg, err_t err)
{
        tcp_server_err(arg, err, 6);
}
static void tcp_server_err7(void *arg, err_t err)
{
        tcp_server_err(arg, err, 7);
}

static err_t tcp_server_accept(void *arg, struct tcp_pcb *client_pcb, err_t err)
{
        TCP_SERVER_T *state = (TCP_SERVER_T *)arg;
        int pcb = 0;
        if (err != ERR_OK || client_pcb == NULL)
        {
                // DEBUG_printf("Failure in accept\r\n");
                tcp_server_result(arg, err);
                return ERR_VAL;
        }
        for (pcb = 0; pcb < MaxPcb; pcb++)
        {
                if (state->client_pcb[pcb] == NULL)
                {
                        state->client_pcb[pcb] = client_pcb;
                        break;
                }
        }
        if (pcb == MaxPcb)
        { // none free: the one given up longest ago (ProcessWeb, WiFi.c), kept only so that a late answer finds nobody
                for (int i = 0; i < MaxPcb; i++)
                        if (state->client_pcb[i] == PCB_TIMED_OUT && (pcb == MaxPcb || state->pcbopentime[i] < state->pcbopentime[pcb]))
                                pcb = i;
                if (pcb != MaxPcb)
                        state->client_pcb[pcb] = client_pcb;
        }
        if (pcb != MaxPcb)
                state->connection[pcb]++; // (a new client: the rest of an answer to the one before is not for it)
        if (pcb == MaxPcb)
        {
                /* Table full. The warning used to be issued from an extra loop
                   iteration that then went on to index client_pcb[MaxPcb] - one past
                   the array, i.e. inttrig[0] - and the keepalive[]/pcbopentime[]
                   writes below landed on telnet_pcb_no and keepalive[0..1]. (Harmless
                   while this was an error() that longjmped out; not once it became a
                   warning.) Refuse the connection instead: lwIP aborts the pcb itself
                   when the accept callback returns an error. */
                MMPrintString("Warning: No free connections\r\n");
                return ERR_MEM;
        }

        if (client_pcb->local_port == 23 && Option.Telnet)
        {
                return starttelnet(client_pcb, pcb, arg);
        }
        else if (client_pcb->local_port == TCP_PORT && TCP_PORT)
        {
                // DEBUG_printf("HTTP Client connected %x on pcb %d\r\n",(uint32_t)client_pcb,pcb);
                tcp_arg(client_pcb, state);
                state->keepalive[pcb] = 0;
                tcp_arg(client_pcb, state);
                switch (pcb)
                {
                case 0:
                        tcp_sent(client_pcb, tcp_server_sent0);
                        tcp_recv(client_pcb, tcp_server_recv0);
                        tcp_err(client_pcb, tcp_server_err0);
                        break;
                case 1:
                        tcp_sent(client_pcb, tcp_server_sent1);
                        tcp_recv(client_pcb, tcp_server_recv1);
                        tcp_err(client_pcb, tcp_server_err1);
                        break;
                case 2:
                        tcp_sent(client_pcb, tcp_server_sent2);
                        tcp_recv(client_pcb, tcp_server_recv2);
                        tcp_err(client_pcb, tcp_server_err2);
                        break;
                case 3:
                        tcp_sent(client_pcb, tcp_server_sent3);
                        tcp_recv(client_pcb, tcp_server_recv3);
                        tcp_err(client_pcb, tcp_server_err3);
                        break;
                case 4:
                        tcp_sent(client_pcb, tcp_server_sent4);
                        tcp_recv(client_pcb, tcp_server_recv4);
                        tcp_err(client_pcb, tcp_server_err4);
                        break;
                case 5:
                        tcp_sent(client_pcb, tcp_server_sent5);
                        tcp_recv(client_pcb, tcp_server_recv5);
                        tcp_err(client_pcb, tcp_server_err5);
                        break;
                case 6:
                        tcp_sent(client_pcb, tcp_server_sent6);
                        tcp_recv(client_pcb, tcp_server_recv6);
                        tcp_err(client_pcb, tcp_server_err6);
                        break;
                case 7:
                        tcp_sent(client_pcb, tcp_server_sent7);
                        tcp_recv(client_pcb, tcp_server_recv7);
                        tcp_err(client_pcb, tcp_server_err7);
                        break;
                }
                state->pcbopentime[pcb] = time_us_64();
        } // else DEBUG_printf("Attempted connection on port %d\r\n",client_pcb->local_port);
        int t = 0;
        for (int i = 0; i < MaxPcb; i++)
        {
                if (state->client_pcb[i] == NULL)
                {
                        t++;
                }
        }
        // DEBUG_printf("Connection still free %u\r\n", t);

        return ERR_OK;
}
static bool tcp_server_open(void *arg)
{
        TCP_SERVER_T *state = (TCP_SERVER_T *)arg;
        if (TCP_PORT && WIFIconnected && !optionsuppressstatus) // (as the UDP server's)
        {
                MMPrintString("Starting TCP server at ");
                MMPrintString(ip4addr_ntoa(netif_ip4_addr(netif_list)));
                MMPrintString(" on port ");
                PInt(TCP_PORT);
                PRet();
        }

        err_t err;
        /* The listeners are made once: they stay through a reconnect, and a later WEB CONNECT made new
           ones that failed to bind ("failed to bind to port") - and a new UDP server pcb each time, which
           lost one of lwIP's four (Gerad, 7.00.00 review M2: udp_server_init) */
        if (TCP_PORT && state->server_pcb == NULL)
        {
                struct tcp_pcb *httppcb = tcp_new_ip_type(IPADDR_TYPE_ANY);
                if (!httppcb)
                        return false;
                err = tcp_bind(httppcb, NULL, TCP_PORT);
                if (err)
                {
                        char buff[STRINGSIZE] = {0};
                        sprintf(buff, "failed to bind to port %d\n", TCP_PORT);
                        if (!optionsuppressstatus)
                                MMPrintString(buff);
                        tcp_close(httppcb);
                        return false;
                }
                state->server_pcb = tcp_listen_with_backlog(httppcb, MaxPcb);
                if (!state->server_pcb)
                {
                        /* listen failed — httppcb is not freed by lwIP in this case */
                        tcp_close(httppcb);
                        return false;
                }
                /* on success lwIP has freed httppcb and returned a new listening pcb */
                tcp_arg(state->server_pcb, state);
                tcp_accept(state->server_pcb, tcp_server_accept);
        }
        if (Option.Telnet && state->telnet_pcb == NULL)
        {
                struct tcp_pcb *telnet_pcb = tcp_new_ip_type(IPADDR_TYPE_ANY);
                if (!telnet_pcb)
                        return false;
                err = tcp_bind(telnet_pcb, NULL, 23);
                if (err)
                {
                        char buff[STRINGSIZE] = {0};
                        sprintf(buff, "failed to bind to port %d\n", 23);
                        if (!optionsuppressstatus)
                                MMPrintString(buff);
                        tcp_close(telnet_pcb);
                        return false;
                }
                state->telnet_pcb = tcp_listen_with_backlog(telnet_pcb, MaxPcb);
                if (!state->telnet_pcb)
                {
                        tcp_close(telnet_pcb);
                        return false;
                }
                tcp_arg(state->telnet_pcb, state);
                tcp_accept(state->telnet_pcb, tcp_server_accept);
        }

        return true;
}
/* Wait until the client has acknowledged everything sent on this connection.
   Give up only after 5 s with no new acknowledgement, so a slow but live
   client is served and a dead one is still let go.  This was 1,000,000 passes
   of CheckAbort(), about 1.1 s on an RP2350 at 315 MHz: a Windows client
   lost a 59 KB WEB TRANSMIT FILE part way most times (#157).
   Returns 1 when it gave up: the connection, and file fn if not 0, are then
   closed, and the caller must not use either again (#158). */
static int waitacked(TCP_SERVER_T *state, int fn, int pcb, int upto)
{ // as checksent, for the first upto bytes sent (sent_len counts the client's acknowledgements)
        int last = state->sent_len[pcb];
        uint64_t limit = time_us_64() + 5000000;

        requests_wait(state);
        while (state->sent_len[pcb] < upto && tcp_answering(state, pcb))
        { // (stops if the connection goes: nothing more will be acknowledged)
                if (state->sent_len[pcb] != last)
                {
                        last = state->sent_len[pcb];
                        limit = time_us_64() + 5000000;
                }
                else if (time_us_64() > limit)
                {
                        if (fn)
                                ForceFileClose(fn);
                        tcp_server_close(state, pcb);
                        MMPrintString("Warning: LWIP send data timeout\r\n");
                        return 1;
                }
                requests_wait(state);
                CheckAbort();
        }
        return 0;
}
int checksent(void *arg, int fn, int pcb)
{
        TCP_SERVER_T *state = (TCP_SERVER_T *)arg;
        return waitacked(state, fn, pcb, state->total_sent[pcb]);
}
/* WEB TRANSMIT FILE of a large file: chunks in flight at once (see the loop) */
#define TRANSMIT_RING 4
const char httpheaders[] = "HTTP/1.1 200 OK\r\nServer:CPi\r\nConnection:close\r\nContent-type:";
const char httptail[] = "\r\nContent-Length:";
const char httpend[] = "\r\n\r\n";
const char httphtml[] = "text/html\r\nContent-Length:";

void cleanserver(void)
{
        if (!TCPstate)
                return;
        TCP_SERVER_T *state = (TCP_SERVER_T *)TCPstate;
        for (int i = 0; i < MaxPcb; i++)
        {
                if (state->client_pcb[i] && i != state->telnet_pcb_no)
                        tcp_server_close(state, i);
        }
}
void cmd_transmit(unsigned char *cmd)
{
        unsigned char *tp;
        int tlen;
        if (!TCPstate) // (no server state: its calloc failed at the start)
                error("Server not open");
        tp = checkstring(cmd, (unsigned char *)"CODE");
        if (tp)
        {
                getcsvalues(&tp, 3);
                if (argc != 3)
                        StandardError(2);
                TCP_SERVER_T *state = (TCP_SERVER_T *)TCPstate;
                char httpheaders[] = "HTTP/1.0 404\r\n\r\n";
                int pcb = getint(argv[0], 1, MaxPcb) - 1;
                tcp_answer(state, pcb);
                tlen = getint(argv[2], 100, 999);
                IntToStr(&httpheaders[9], tlen, 10);
                httpheaders[12] = '\r';
                state->to_send[pcb] = strlen(httpheaders);
                state->sent_len[pcb] = 0;
                state->buffer_sent[pcb] = (unsigned char *)httpheaders;
                state->total_sent[pcb] = strlen(httpheaders);
                if (tcp_answering(state, pcb))
                {
                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                        checksent(state, 0, pcb);
                        tcp_answer_close(state, pcb);
                }
                //        {if(startupcomplete)ProcessWeb(0);}
                return;
        }

        if ((tp = checkstring(cmd, (unsigned char *)"FILE")))
        {
                int32_t fn;
                char *fname;
                char *ctype;
                char *outstr = GetTempStrMemory();
                char p[10] = {0};
                int Size;
                UINT n_read;
                getcsvalues(&tp, 5);
                if (argc != 5)
                        StandardError(2);
                TCP_SERVER_T *state = (TCP_SERVER_T *)TCPstate;
                int pcb = getint(argv[0], 1, MaxPcb) - 1;
                tcp_answer(state, pcb);
                fname = (char *)getCstring(argv[2]);
                ctype = (char *)getCstring(argv[4]);
                if (*fname == 0)
                        error("Cannot find file");
                if (strlen(httpheaders) + strlen(ctype) + strlen(httptail) + 10 + strlen(httpend) >= STRINGSIZE) // (10: the length's digits)
                        error("String too long");
                strcpy(outstr, httpheaders);
                strcat(outstr, ctype);
                strcat(outstr, httptail);
                if (ExistsFile(fname))
                {
                        fn = FindFreeFileNbr();
                        Size = FileSize(fname);
                        if (!BasicFileOpen(fname, fn, FA_READ))
                        { // (the SD card would not start) the client gets an answer and the connection is closed:
                          // left open, ProcessWeb reported "No response to request" later (Gerad, 7.00.00 review L4)
                                state->sent_len[pcb] = 0;
                                state->to_send[pcb] = state->total_sent[pcb] = strlen(httpheadersfail);
                                state->buffer_sent[pcb] = (unsigned char *)httpheadersfail;
                                tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                                checksent(state, 0, pcb);
                                tcp_answer_close(state, pcb);
                                return;
                        }
                        IntToStr(p, Size, 10);
                        strcat(outstr, p);
                        strcat(outstr, httpend);
                        //                int i=0;
                        state->sent_len[pcb] = 0;
                        state->to_send[pcb] = state->total_sent[pcb] = strlen(outstr);
                        state->buffer_sent[pcb] = (unsigned char *)outstr;
                        // DEBUG_printf("sending file header to pcb %d\r\n",pcb);
                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                        if (Size < TCP_MSS * 4 && Size < FreeSpaceOnHeap() / 4)
                        {
                                char *pBuf = GetTempMainMemory(Size);
                                FileGetData(fn, pBuf, Size, &n_read);
                                state->buffer_sent[pcb] = (unsigned char *)pBuf;
                                while (n_read > TCP_MSS)
                                {
                                        state->to_send[pcb] = TCP_MSS;
                                        state->total_sent[pcb] += TCP_MSS;
                                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                                        // DEBUG_printf("sending page to pcb %d\r\n",pcb);
                                        n_read -= TCP_MSS;
                                        state->buffer_sent[pcb] += TCP_MSS;
                                }
                                state->to_send[pcb] = n_read;
                                state->total_sent[pcb] += n_read;
                                tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                                // DEBUG_printf("sending page end to pcb %d\r\n",pcb);
                                checksent(state, 0, pcb);
                        }
                        else
                        {
                                /* A ring of TRANSMIT_RING chunk buffers.  Each chunk goes to lwIP without a copy and
                                   its buffer is filled again only once the client has acknowledged it, so several
                                   are in flight at once.  Waiting for each chunk's acknowledgement before reading
                                   the next held the file to one chunk a round trip plus the client's delayed
                                   acknowledgement (40 to 200 ms) for a lone segment (#165).  Not copied as on the
                                   Colour Maximite 2: lwIP's copies come from the C heap here (MEM_LIBC_MALLOC),
                                   12.7 KB in all on an RP2040 WebMite, and a full send buffer (TCP_SND_BUF, 11,680
                                   bytes) would leave malloc to panic.  total_sent and sent_len now run from the
                                   header to the end of the file. */
                                char *pBuf = GetTempMainMemory(TCP_MSS * TRANSMIT_RING);
                                int ringend[TRANSMIT_RING] = {0}; // where in the stream each buffer's chunk ends
                                int slot = 0;
                                while (tcp_answering(state, pcb))
                                {
                                        if (
                                            ((filesource[fn] == FLASHFILE) && (lfs_file_tell(&lfs, FileTable[fn].lfsptr) == lfs_file_size(&lfs, FileTable[fn].lfsptr))) ||
                                            ((filesource[fn] != FLASHFILE) && f_eof(FileTable[fn].fptr)))
                                                break;
                                        if (waitacked(state, fn, pcb, ringend[slot]))
                                                return; // timed out: the file and the connection are closed already (#158)
                                        char *chunk = pBuf + slot * TCP_MSS;
                                        FileGetData(fn, chunk, TCP_MSS, &n_read);
                                        if (n_read == 0)
                                                break; // (a read error: no more will come)
                                        state->to_send[pcb] = n_read;
                                        state->buffer_sent[pcb] = (unsigned char *)chunk;
                                        state->total_sent[pcb] += n_read;
                                        ringend[slot] = state->total_sent[pcb];
                                        // DEBUG_printf("sending file content to pcb %d\r\n",pcb);
                                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                                        slot = (slot + 1) % TRANSMIT_RING;
                                }
                                if (checksent(state, fn, pcb))
                                        return; // timed out: the file and the connection are closed already (#158)
                        }
                        tcp_answer_close(state, pcb);
                        //                {if(startupcomplete)ProcessWeb(0);}
                        FileClose(fn);
                }
                else
                {
                        state->to_send[pcb] = state->total_sent[pcb] = strlen(httpheadersfail);
                        state->sent_len[pcb] = 0; // (what the connection's last answer left: checksent waited 5 s)
                        state->buffer_sent[pcb] = (unsigned char *)httpheadersfail;
                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                        checksent(state, 0, pcb);
                }
                tcp_answer_close(state, pcb);
                //        {if(startupcomplete)ProcessWeb(0);}
                return;
        }
        if ((tp = checkstring(cmd, (unsigned char *)"PAGE")))
        {
                MMFLOAT f;
                int32_t fn;
                int64_t i64;
                int t;
                char *fname;
                char c;
                char vartest[STRINGSIZE]; // an {expression} (the manual), not just a name: up to STRINGSIZE - 3 with "r=" (issue #115)
                int vartestp;
                int Size;
                int buffersize = 4096;
                char p[10] = {0};
                getcsvalues(&tp, 5);
                if (argc < 3)
                        StandardError(2);
                char *outstr = GetTempStrMemory();
                char *valbuf = GetTempStrMemory();
                strcat(outstr, httpheaders);
                strcat(outstr, httphtml);
                TCP_SERVER_T *state = (TCP_SERVER_T *)TCPstate;
                int pcb = getint(argv[0], 1, MaxPcb) - 1;
                tcp_answer(state, pcb);
                fname = (char *)getCstring(argv[2]);
                if (*fname == 0)
                        error("Cannot find file");
                if (argc == 5)
                        buffersize = getint(argv[4], 0, heap_memory_size);
                pages_left();
                if (ExistsFile(fname))
                {
                        fn = FindFreeFileNbr();
                        Size = FileSize(fname);
                        if (!BasicFileOpen(fname, fn, FA_READ))
                        { // (the SD card would not start) an answer and the connection closed, as FILE (L4)
                                state->sent_len[pcb] = 0;
                                state->to_send[pcb] = state->total_sent[pcb] = strlen(httpheadersfail);
                                state->buffer_sent[pcb] = (unsigned char *)httpheadersfail;
                                tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                                checksent(state, 0, pcb);
                                tcp_answer_close(state, pcb);
                                return;
                        }
                        /* (Reported by Gerad, 7.00.00 review H6, M5 and L3.) The page and its expressions' growth must
                           fit Size + buffersize ("Page too large for its buffer"): the test was Size + 256 whatever
                           the buffer size, so a buffer smaller than 516 bytes was overrun, and a page that grew by
                           more than 256 bytes was cut short without a word. CR LF CR LF and a zero follow it. The
                           buffers are temporary memory, which an error frees; the page is still read as it goes (no
                           copy of it: the RP2040's memory), so an error in an {expression} leaves the file open, and
                           the next WEB TRANSMIT PAGE closes it (pages_left). */
                        WebPageFile[fn] = 1 + g_LocalIndex;
                        int room = Size + buffersize;
                        char *SocketOut = GetTempMainMemory(room + 5);
                        int SocketOutPointer = 0;
                        unsigned char *st = GetTempMainMemory(STRINGSIZE), *temp_tknbuf = GetTempMainMemory(STRINGSIZE);
                        while (!FileEOF(fn))
                        {
                                c = FileGetChar(fn);
                                if (c == 26)
                                        continue; // deal with xmodem padding
                                if (c == '{')
                                { // start of variable definition
                                        vartestp = 0;
                                        while (c != '}')
                                        {
                                                if (FileEOF(fn)) // FileGetChar() has no end-of-file value: it would go on with junk
                                                        page_error(fn, "Missing } in page");
                                                c = FileGetChar(fn);
                                                if (vartestp == 0 && c == '{')
                                                        break;
                                                if (c != '}')
                                                {
                                                        if (vartestp >= STRINGSIZE - 3) // it goes into inpbuf after "r="
                                                                page_error(fn, "Expression too long in page");
                                                        vartest[vartestp++] = c;
                                                }
                                        }
                                        if (c == '{')
                                        {
                                                if (SocketOutPointer + 1 > room)
                                                        page_error(fn, "Page too large for its buffer");
                                                SocketOut[SocketOutPointer++] = c;
                                        }
                                        else
                                        {
                                                vartest[vartestp] = 0;
                                                unsigned char *s;
                                                memcpy(temp_tknbuf, tknbuf, STRINGSIZE); // first save the current token buffer in case we are in immediate mode (all of it: a zero byte ends each statement)
                                                // we have to fool the tokeniser into thinking that it is processing a program line entered at the console
                                                inpbuf[0] = 'r';
                                                inpbuf[1] = '='; // place a dummy assignment in the input buffer to keep the tokeniser happy
                                                strcpy((char *)inpbuf + 2, (char *)vartest);
                                                tokenise(true); // and tokenise it (the result is in tknbuf)
                                                strcpy((char *)st, (char *)(tknbuf + 2 + sizeof(CommandToken)));
                                                t = T_NOTYPE;
                                                uint64_t was = ExplicitOff;
                                                ExplicitOff |= LEVELBIT; // (a name never used is a new variable; an error puts it back)
                                                evaluate(st, &f, &i64, &s, &t, false);
                                                ExplicitOff = was;
                                                char *v = valbuf;
                                                int vlen = 0;
                                                if (t & T_NBR)
                                                {
                                                        FloatToStr(valbuf, f, 0, STR_AUTO_PRECISION, ' '); // set the string value to be saved
                                                        vlen = strlen(valbuf);
                                                }
                                                else if (t & T_INT)
                                                {
                                                        IntToStr(valbuf, i64, 10); // if positive output a space instead of the sign
                                                        vlen = strlen(valbuf);
                                                }
                                                else if (t & T_STR)
                                                {
                                                        v = (char *)&s[1];
                                                        vlen = s[0];
                                                }
                                                memcpy(tknbuf, temp_tknbuf, STRINGSIZE); // restore the saved token buffer
                                                if (SocketOutPointer + vlen > room)
                                                        page_error(fn, "Page too large for its buffer");
                                                memcpy(&SocketOut[SocketOutPointer], v, vlen);
                                                SocketOutPointer += vlen;
                                        }
                                }
                                else
                                {
                                        if (SocketOutPointer + 1 > room)
                                                page_error(fn, "Page too large for its buffer");
                                        SocketOut[SocketOutPointer++] = c;
                                }
                        }
                        FileClose(fn);
                        /* Two CRLF pairs to end the body. This was 10,13,10,13
                           (LF CR reversed) for years; harmless to browsers but
                           wrong on the wire. */
                        SocketOut[SocketOutPointer++] = 13;
                        SocketOut[SocketOutPointer++] = 10;
                        SocketOut[SocketOutPointer++] = 13;
                        SocketOut[SocketOutPointer++] = 10;
                        SocketOut[SocketOutPointer] = 0;
                        IntToStr(p, strlen(SocketOut), 10);
                        strcat(outstr, p);
                        strcat(outstr, httpend);
                        //
                        state->to_send[pcb] = state->total_sent[pcb] = strlen(outstr);
                        state->sent_len[pcb] = 0;
                        state->buffer_sent[pcb] = (unsigned char *)outstr;
                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                        // DEBUG_printf("sending page header to pcb %d\r\n",pcb);
                        //
                        //                state->to_send[pcb]=strlen(SocketOut);
                        state->buffer_sent[pcb] = (unsigned char *)SocketOut;
                        int bufflen = strlen(SocketOut);
                        while (bufflen > TCP_MSS)
                        {
                                state->to_send[pcb] = TCP_MSS;
                                state->total_sent[pcb] += TCP_MSS;
                                tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                                // DEBUG_printf("sending page to pcb %d\r\n",pcb);
                                bufflen -= TCP_MSS;
                                state->buffer_sent[pcb] += TCP_MSS;
                        }
                        state->to_send[pcb] = bufflen;
                        state->total_sent[pcb] += bufflen;
                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                        // DEBUG_printf("sending page end to pcb %d\r\n",pcb);
                        checksent(state, 0, pcb);
                        // (SocketOut and the rest are temporary memory: freed at the end of the command)
                }
                else
                {
                        state->to_send[pcb] = state->total_sent[pcb] = strlen(httpheadersfail);
                        state->sent_len[pcb] = 0;
                        state->buffer_sent[pcb] = (unsigned char *)httpheadersfail;
                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                        checksent(state, 0, pcb);
                }
                tcp_answer_close(state, pcb);
                //        ProcessWeb(0);
                return;
        }
        error("Invalid option");
}
void open_tcp_server(void)
{
        tcp_server_init();
        TCP_PORT = Option.TCP_PORT;
        if (!TCPstate)
        {
                MMPrintString("Failed to create TCP server\r\n");
                return; // (tcp_server_open went on with NULL - Gerad, 7.00.00 review, extra safeguards)
        }
        if (!tcp_server_open(TCPstate))
        {
                MMPrintString("Failed to create TCP server\r\n");
        }
        return;
}

int cmd_tcpserver(void)
{
        unsigned char *tp;
        tp = checkstring(cmdline, (unsigned char *)"TCP INTERRUPT");
        if (tp)
        {
                getcsargs(&tp, 1);
                if (argc != 1)
                        SyntaxError();
                ;
                if (checkstring(argv[0], (unsigned char *)"0"))
                        TCPreceiveInterrupt = NULL; // 0: no interrupt (GetIntAddress would take it for line number 0), as WEB UDP INTERRUPT 0
                else
                {
                        TCPreceiveInterrupt = (char *)GetIntAddress(argv[0]);
                        IntSignal();
                }
                TCPreceived = 0;
                return 1;
        }
        tp = checkstring(cmdline, (unsigned char *)"TCP CLOSE");
        if (tp)
        {
                TCP_SERVER_T *state = TCPstate;
                getcsargs(&tp, 1);
                if (argc != 1)
                        SyntaxError();
                ;
                if (!state)
                        error("Server not open");
                int pcb = getint(argv[0], 1, MaxPcb) - 1;
                tcp_server_close(state, pcb);
                web_async_check_error();
                return 1;
        }
        tp = checkstring(cmdline, (unsigned char *)"TRANSMIT");
        if (tp)
        {
                cmd_transmit(tp);

                return 1;
        }

        tp = checkstring(cmdline, (unsigned char *)"TCP READ");
        if (tp)
        {
                void *ptr1 = NULL;
                int64_t *dest = NULL;
                uint8_t *q = NULL;
                int size = 0;
                TCP_SERVER_T *state = TCPstate;
                getcsvaluesbut(&tp, 3, ARG_LEAVE(1));
                if (!state)
                        error("Server not open");
                if (argc != 3)
                        SyntaxError();
                ;
                int pcb = getint(argv[0], 1, MaxPcb) - 1;
                ptr1 = findvar(argv[2], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
                if (VREC(g_VarIndex)->type & T_INT)
                {
                        if (!DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), 1)))
                                StandardError(6);
                        if (!DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)))
                        { // Not an array
                                error("Argument 2 must be integer array");
                        }
                        size = (DimUpper(RAW_DIM((*VREC(g_VarIndex)), 0)) - g_OptionBase + 1) * 8;
                        dest = (long long int *)ptr1;
                        dest[0] = 0;
                        q = (uint8_t *)&dest[1];
                }
                else
                        error("Argument 2 must be integer array");
                if (!state->inttrig[pcb])
                {
                        memset(ptr1, 0, size);
                        return 1;
                }
                /* What the array has room for, as the manual says. It was an error, and the client decides how much it
                   sends: any client could end the program */
                dest[0] = size - 8 < state->recv_len[pcb] ? size - 8 : state->recv_len[pcb];
                memcpy(q, state->buffer_recv[pcb], dest[0]);
                state->inttrig[pcb] = 0;
                return 1;
        }
        tp = checkstring(cmdline, (unsigned char *)"TCP SEND");
        if (tp)
        {
                TCP_SERVER_T *state = (TCP_SERVER_T *)TCPstate;
                int64_t *dest = NULL;
                uint8_t *q = NULL;
                getcsvaluesbut(&tp, 3, ARG_LEAVE(1));
                if (!TCPstate)
                        error("Server not open");
                if (argc != 3)
                        StandardError(2);
                int pcb = getint(argv[0], 1, MaxPcb) - 1;
                int bufflen = parseintegerarray(argv[2], &dest, 2, 1, NULL, false, NULL);
                bufflen = LongStringSent(dest, bufflen);
                tcp_answer(state, pcb);
                q = (uint8_t *)&dest[1];
                //                int j=(DimUpper(RAW_DIM((*VREC(g_VarIndex)), 0)) - g_OptionBase);
                state->buffer_sent[pcb] = q;
                state->to_send[pcb] = state->total_sent[pcb] = state->sent_len[pcb] = 0;
                while (bufflen > TCP_MSS)
                {
                        state->to_send[pcb] = TCP_MSS;
                        state->total_sent[pcb] += TCP_MSS;
                        tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                        // DEBUG_printf("sending page to pcb %d\r\n",pcb);
                        bufflen -= TCP_MSS;
                        state->buffer_sent[pcb] += TCP_MSS;
                }
                state->to_send[pcb] = bufflen;
                state->total_sent[pcb] += bufflen;
                tcp_server_send_data(state, state->client_pcb[pcb], pcb);
                // DEBUG_printf("sending page end to pcb %d\r\n",pcb);
                checksent(state, 0, pcb);
                //                tcp_server_close(state,pcb);
                //                ProcessWeb(0);
                return 1;
        }
        return 0;
}
