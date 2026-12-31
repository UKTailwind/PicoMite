/***********************************************************************************************************************
PicoMite MMBasic

MMntp.c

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
/* The WEB NTP in progress. It was calloc'd for each WEB NTP: an error before the wait (an invalid time offset or
   timeout, a name that was not found) lost it, and a DNS answer that came after the wait had given up wrote into
   it or freed it again (reported by Gerad, 7.00.00 review M8 and H8). Its UDP pcb, left by an error that ended
   the command, is removed by the next WEB NTP. */
static NTP_T ntp_state;
static volatile bool ntp_bad = false; // an invalid answer came (ntp_recv): reported by WEB NTP itself
#define NTP_SERVER "pool.ntp.org"
#define NTP_MSG_LEN 48
#define NTP_PORT 123
#define NTP_DELTA 2208988800 // seconds between 1 Jan 1900 and 1 Jan 1970
#define NTP_TEST_TIME (30 * 1000)
#define NTP_RESEND_TIME (10 * 1000)
// The reply's receive and transmit timestamps (16 bytes from offset 32: seconds since 1900 and a 32-bit fraction
// each), and when the request went out and the reply came in on the uptime clock
volatile uint8_t ntp_stamps[16] = {0};
static volatile uint64_t ntp_sent_us, ntp_recv_us;

// An NTP timestamp (seconds since 1900, 32-bit fraction, big-endian) in microseconds
static int64_t ntp_stamp_us(const volatile uint8_t *s)
{
    const uint32_t secs = (uint32_t)s[0] << 24 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 8 | s[3];
    const uint32_t frac = (uint32_t)s[4] << 24 | (uint32_t)s[5] << 16 | (uint32_t)s[6] << 8 | s[7];
    return (int64_t)secs * 1000000 + (int64_t)(((uint64_t)frac * 1000000) >> 32);
}

// Called with results of operation: epoch_us is UTC now, in microseconds since 1970
static void ntp_result(NTP_T *state, int status, int64_t epoch_us)
{
    if (status == 0)
    {
        // (the clock is set to UTC, below; the status line and the day of the week are local time's)
        time_t secs = (time_t)(epoch_us / 1000000);
        secs += ZoneOffset(secs);
        time_t *result = &secs;
        struct tm *utc = gmtime(result);
        char buff[STRINGSIZE] = {0};
        sprintf(buff, "got ntp response: %02d/%02d/%04d %02d:%02d:%02d\r\n", utc->tm_mday, utc->tm_mon + 1, utc->tm_year + 1900,
                utc->tm_hour, utc->tm_min, utc->tm_sec);
        if (!optionsuppressstatus)
            MMPrintString(buff);
        //        mT4IntEnable(0);
        day_of_week = utc->tm_wday;
        if (day_of_week == 0)
            day_of_week = 7;
        //        mT4IntEnable(1);
        set_time_epoch_us(epoch_us); // milliseconds and all: UTC, with no offset (core/Zone.c)
        ClockIsUTC = true;
        ClockNtpAt = time_us_64(); // (for a day a GPS sets the clock only if it is a second out: Clock.c)
        clocktimer = RTC_REREAD_MS; // OPTION RTC AUTO: the RTC's time does not replace this one for a day
    }
}

// static int64_t ntp_failed_handler(alarm_id_t id, void *user_data);

// Make an NTP request
static void ntp_request(NTP_T *state)
{
    // cyw43_arch_lwip_begin/end should be used around calls into lwIP to ensure correct locking.
    // You can omit them if you are in a callback from lwIP. Note that when using pico_cyw_arch_poll
    // these calls are a no-op and can be omitted, but it is a good practice to use them in
    // case you switch the cyw43_arch type later.
    struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, NTP_MSG_LEN, PBUF_RAM);
    if (p == NULL)
        return; // no pbuf to spare: the wait for the answer ends in "NTP timeout" (Gerad, extra safeguards)
    uint8_t *req = (uint8_t *)p->payload;
    memset(req, 0, NTP_MSG_LEN);
    req[0] = 0x1b;
    ntp_sent_us = time_us_64();
    udp_sendto(state->ntp_pcb, p, &state->ntp_server_address, NTP_PORT);
    pbuf_free(p);
}

/*static int64_t ntp_failed_handler(alarm_id_t id, void *user_data)
{
    NTP_T* state = (NTP_T*)user_data;
    free(state);
    error("ntp request failed");
    return 0;
}*/

/* The lookup WEB NTP is waiting for (0: none) and its answer (1 found, -1 not): each lookup passes its own number,
   so a late answer, after WEB NTP gave up waiting, changes nothing (H8) */
static uint32_t ntp_dns_wait = 0;
static int ntp_dns_result = 0;
static ip_addr_t ntp_dns_addr;
static void ntp_dns_found(const char *hostname, const ip_addr_t *ipaddr, void *arg)
{
    if ((uint32_t)(uintptr_t)arg != ntp_dns_wait)
        return; // the late answer to a WEB NTP that has stopped waiting
    ntp_dns_wait = 0;
    if (ipaddr)
    {
        ntp_dns_addr = *ipaddr;
        ntp_dns_result = 1;
    }
    else
        ntp_dns_result = -1;
}

// NTP data received
static void ntp_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
    NTP_T *state = (NTP_T *)arg;
    uint8_t mode = pbuf_get_at(p, 0) & 0x7;
    uint8_t stratum = pbuf_get_at(p, 1);

    // Check the result
    if (ip_addr_cmp(addr, &state->ntp_server_address) && port == NTP_PORT && p->tot_len == NTP_MSG_LEN &&
        mode == 0x4 && stratum != 0)
    {
        ntp_recv_us = time_us_64();
        pbuf_copy_partial(p, (void *)ntp_stamps, sizeof(ntp_stamps), 32); // receive and transmit timestamps
        //        uSec(200);
        state->complete = 1;
    }
    else
        ntp_bad = true; // (WEB NTP removes the pcb and reports it: not here, inside lwIP's callback)
    pbuf_free(p);
}

// the pcb of the WEB NTP in progress, or of one an error ended, removed
static void ntp_close(void)
{
    if (ntp_state.ntp_pcb)
        udp_remove(ntp_state.ntp_pcb);
    ntp_state.ntp_pcb = NULL;
}

static void ntp_fetch(const char *IP, int timeout);
void cmd_ntp(unsigned char *tp)
{
    getcsargs(&tp, 5);
    int timeout = 5000;
    char *IP = GetTempStrMemory();
    /* WEB NTP [, server [, timeout]]: the time offset that was its first argument is removed (Peter, 10 December
       2026: "The time offset is removed from the WEB NTP command and option timezone used instead"). Its place is
       kept, so the server and the timeout are where they were; a value there is an error that says what to use,
       where going on would show UTC in a program that asked for a zone.
       A line that begins with a comma has no first argument at all: getargs gives the comma itself as argv[0] and
       the arguments after it at 1 and 3, not 2 and 4 (so before this a server could not be given without an offset).
       It is known by that comma, which no argument can begin with (not by argc being even, which "WEB NTP 5," is
       too: the Colour Maximite 2's test, the same in both). NTPARG(n) is argument n, 0 the offset's place, wherever
       it is, and "" when it is not given. */
    int lead = argc > 0 && *argv[0] == ',';
#define NTPARG(n) ((unsigned char *)(2 * (n) - lead >= 0 && 2 * (n) - lead < argc ? argv[2 * (n) - lead] : (unsigned char *)""))
    if (*NTPARG(0))
        error("Time offset not allowed: use OPTION TIMEZONE");
    if (*NTPARG(1))
        strcpy(IP, (char *)getCstring(NTPARG(1)));
    else
        strcpy(IP, NTP_SERVER);
    if (*NTPARG(2))
        timeout = getint(NTPARG(2), 0, 100000);
#undef NTPARG
    ntp_fetch(IP, timeout);
}

/* The query itself, WEB NTP's and NtpSetClock's (BootNTP, the loader's clock_ntp): the server's address (IP, or its name
   looked up), the request, the wait for the answer, and the clock set from it, in UTC. */
static void ntp_fetch(const char *IP, int timeout)
{
    ntp_close(); // (one left by an error that ended a WEB NTP)
    memset(&ntp_state, 0, sizeof(ntp_state));
    ntp_bad = false;
    NTP_T *state = &ntp_state;
    ip4_addr_t remote_addr;
    int dots = 0;
    for (const char *p = IP; *p; p++) if (*p == '.') dots++;
    if (dots == 3 && ip4addr_aton(IP, &remote_addr))
    {
        state->ntp_server_address = remote_addr;
    }
    else
    {
        static uint32_t count = 0;
        if (++count == 0)
            count = 1; // (0 means no lookup)
        ntp_dns_wait = count;
        ntp_dns_result = 0;
        int err = dns_gethostbyname(IP, &remote_addr, ntp_dns_found, (void *)(uintptr_t)count);
        if (err == ERR_OK)
        { // answered from the cache: no callback comes
            ntp_dns_wait = 0;
            state->ntp_server_address = remote_addr;
        }
        else if (err == ERR_INPROGRESS)
        {
            Timer4 = timeout;
            while (ntp_dns_wait && Timer4) // (the answer, found or not, clears ntp_dns_wait)
                if (startupcomplete)
                    { cyw43_arch_poll(); NetYield(); }
            ntp_dns_wait = 0; // from here on an answer is late
            web_async_check_error();
            if (ntp_dns_result < 0)
                error("ntp dns request failed");
            if (ntp_dns_result == 0)
                error("Failed to convert web address");
            state->ntp_server_address = ntp_dns_addr;
        }
        else
        {
            ntp_dns_wait = 0;
            error("Failed to find NTP address");
        }
    }
    char buff[STRINGSIZE] = {0};
    sprintf(buff, "ntp address %s\r\n", ip4addr_ntoa(&state->ntp_server_address));
    if (!optionsuppressstatus)
        MMPrintString(buff);
    memset((void *)ntp_stamps, 0, sizeof(ntp_stamps));
    state->ntp_pcb = udp_new_ip_type(IPADDR_TYPE_ANY);
    if (!state->ntp_pcb)
        error("failed to create pcb\n");
    udp_recv(state->ntp_pcb, ntp_recv, state);
    ntp_request(state);
    Timer4 = timeout;
    while (!state->complete)
    {
        if (startupcomplete)
            { cyw43_arch_poll(); NetYield(); }
        if (ntp_bad)
        {
            ntp_close();
            error("invalid ntp response");
        }
        if (!Timer4)
        {
            ntp_close();
            error("NTP timeout");
        }
        web_async_check_error();
    }
    const int64_t server_rx = ntp_stamp_us(ntp_stamps), server_tx = ntp_stamp_us(ntp_stamps + 8);
    if (server_tx)
    {
        // RFC 4330: the reply took half the round trip less the time the server held the request; then add the
        // time since it arrived
        int64_t back = ((int64_t)(ntp_recv_us - ntp_sent_us) - (server_tx - server_rx)) / 2;
        if (back < 0)
            back = 0;
        const int64_t epoch_us = server_tx - (int64_t)NTP_DELTA * 1000000 + back + (int64_t)(time_us_64() - ntp_recv_us);
        ntp_result(state, 0, epoch_us);
    }
    ntp_close();
}

/* The clock by NTP from the default server: WEB NTP's query, with an MMBasic error if it fails, for the caller to
   trap, and the status lines as optionsuppressstatus says. BootNTP's, and the loader's clock_ntp service's
   (misc/Loader.c, under ld_try; Peter, 8 December 2026). */
void NtpSetClock(int timeout)
{
    ntp_fetch(NTP_SERVER, timeout);
}

#if defined(PICOMITEPICOCALC) || defined(PICOMITEWEBUSB)
/* The PicoMitePicoCalc's and the WebMiteRP2350USB's clock at boot, once the WiFi has joined (neither has an RTC, and
   curl's HTTPS checks certificates against the clock; the radio's times read it too; Peter, 3 and 8 December 2026):
   NTP from the default server. Its status lines are not printed; a
   failure is, in one line, and the boot goes on: error() is trapped (OptionErrorSkip and ErrNext, as the loader's
   ld_try), so it cannot end the boot at the prompt. */
void BootNTP(void)
{
    extern uint32_t DefinedSubFunMem;
    jmp_buf save;
    char msg[MAXERRMSG];
    int skip = OptionErrorSkip, en = MMerrno, quiet = optionsuppressstatus, depth = ExecDepth;
    uint32_t sub = DefinedSubFunMem;
    volatile int failed = 0;
    memcpy(save, ErrNext, sizeof(jmp_buf));
    memcpy(msg, MMErrMsg, sizeof(msg));
    OptionErrorSkip = 1;
    DefinedSubFunMem = 0;
    optionsuppressstatus = 1;
    ExecDepth = depth + 1; // (deeper than the WEB command that waits for the join: a failure here does not end that)
    if (setjmp(ErrNext) == 0)
        NtpSetClock(5000);
    else
        failed = 1;
    ExecDepth = depth;
    memcpy(ErrNext, save, sizeof(jmp_buf));
    optionsuppressstatus = quiet;
    if (failed)
    {
        MMPrintString("NTP at boot: ");
        MMPrintString((char *)MMErrMsg);
        MMPrintString("\r\n");
    }
    memcpy(MMErrMsg, msg, sizeof(msg));
    OptionErrorSkip = skip;
    MMerrno = en;
    DefinedSubFunMem = sub;
}
#endif
