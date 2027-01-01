/***********************************************************************************************************************
PicoMite MMBasic

MMtftpclient.c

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
/* WEB TFTP GET server$, remote$ [, local$] [, ASCII] and WEB TFTP PUT server$, local$ [, remote$] [, ASCII]: a
   TFTP client (RFC 1350; docs/TFTP_Client_Design.md). It shares nothing with the TFTP server (net/MMtftp.c over
   lwIP's tftp.c), which it leaves exactly as it was (Peter, 18 December 2026): it has its own UDP port, which lwIP
   chooses, its own state and its own timing. The transfer runs here, in the command, one packet at a time; the
   receive callback only keeps the packet for it, so no file is read or written, and no error() raised, inside lwIP.
   A GET writes local$ with ".part" added and makes that local$ only when the whole file has arrived, so one that
   fails leaves an existing local$ as it was. Transfers are binary unless ASCII is given (tc_ascii_t). */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"

#define TC_BLOCK 512         // RFC 1350's block: a shorter one is the last
#define TC_RESEND_US 2000000 // send the last packet again after 2 s with no answer
#define TC_RESENDS 5         // and give up after 5 resends

void tcp_dns_lookup(char *name, ip_addr_t *addr, int timeout, char *notfound, const char *what); // (MMTCPclient.c)

static struct udp_pcb *tc_pcb; // the client's socket, while a transfer runs
static struct pbuf *tc_pkt;    // the packet waiting for the transfer, kept by tc_recv
static ip_addr_t tc_pkt_addr;
static u16_t tc_pkt_port;
static int tc_fnbr; // the local file, while it is open

// lwIP's receive callback: keeps one packet for the transfer and drops any more, which their sender sends again
static void tc_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
    (void)arg;
    (void)pcb;
    if (tc_pkt)
    {
        pbuf_free(p);
        return;
    }
    tc_pkt = p;
    ip_addr_copy(tc_pkt_addr, *addr);
    tc_pkt_port = port;
}

/* The socket, a packet still held and the file, whatever is left: at the end of every transfer, and from do_end(),
   which an error or Ctrl-C runs, for a transfer they ended. A GET's ".part" file is left then: the next GET of the
   same file replaces it. */
void tftp_client_stop(void)
{
    if (tc_pcb)
    {
        udp_remove(tc_pcb);
        tc_pcb = NULL;
    }
    if (tc_pkt)
    {
        pbuf_free(tc_pkt);
        tc_pkt = NULL;
    }
    if (tc_fnbr)
    {
        ForceFileClose(tc_fnbr);
        tc_fnbr = 0;
    }
}

static void tc_send(const ip_addr_t *addr, u16_t port, const void *data, int len)
{
    struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)len, PBUF_RAM);
    if (p == NULL)
        return; // as if it were lost: it is sent again
    pbuf_take(p, data, (u16_t)len);
    udp_sendto(tc_pcb, p, addr, port);
    pbuf_free(p);
}

// an ERROR packet, to tell the other side that the transfer is over, or (code 5, "unknown transfer ID") that a
// packet was not for it
static void tc_send_error(const ip_addr_t *addr, u16_t port, int code, const char *msg)
{
    uint8_t b[32];
    int n = strlen(msg);
    b[0] = 0;
    b[1] = 5;
    b[2] = 0;
    b[3] = code;
    memcpy(b + 4, msg, n + 1);
    tc_send(addr, port, b, n + 5);
}

/* A file read (put) or write with its error kept rather than raised, so that the server can be told and the file
   tidied first: the bytes read or written, or -1 with MM.ERRMSG$ saying why. A failure closes the file
   (ErrorCheck), so it is let go here. */
static int tc_file(bool put, uint8_t *buf, int n)
{
    unsigned int got = 0;
    int abort = OptionFileErrorAbort;
    OptionFileErrorAbort = 0;
    MMerrno = 0;
    FSerror = 0;
    if (put)
    {
        FileGetData(tc_fnbr, buf, n, &got);
        n = got;
    }
    else
        FilePutData((char *)buf, tc_fnbr, n);
    OptionFileErrorAbort = abort;
    if (FSerror || MMerrno)
    {
        tc_fnbr = 0;
        if (!*MMErrMsg)
            strcpy(MMErrMsg, "File error");
        return -1;
    }
    return n;
}

/* ASCII: TFTP's netascii (RFC 1350, from RFC 764). On the wire a line ends CR LF, as in the PicoMite's own text
   files, and a CR on its own is sent as CR NUL; the server converts to and from its own line ends (a Linux one's
   LF). So a GET keeps every byte but the NUL after a CR, and a PUT sends a CR on its own as CR NUL and an LF on its
   own (a file from Linux) as CR LF. Without ASCII, the default, a transfer is binary and every byte goes as it is. */
typedef struct
{
    uint8_t buf[128]; // (PUT) the file, read ahead
    int len, i;       // (PUT) how much of buf is filled, and used
    int carry;        // (PUT) the second byte of a pair that did not fit the block, -1 for none
    bool cr;          // the last byte (of the file for PUT, of the wire for GET) was a CR
    bool eof;         // (PUT) the file has been read to its end
} tc_ascii_t;

// GET: a block from the wire, in place, with the NUL after a CR left out; the bytes that are left
static int tc_ascii_in(uint8_t *b, int n, tc_ascii_t *a)
{
    int w = 0;
    for (int r = 0; r < n; r++)
    {
        if (!(a->cr && b[r] == 0))
            b[w++] = b[r];
        a->cr = b[r] == '\r';
    }
    return w;
}

// PUT: the next block for the wire, up to 512 bytes, from the file; its length, or -1 for a file error. *total
// counts the file's bytes.
static int tc_ascii_out(uint8_t *b, tc_ascii_t *a, uint32_t *total)
{
    int n = 0;
    while (n < TC_BLOCK)
    {
        if (a->carry >= 0)
        {
            b[n++] = a->carry;
            a->carry = -1;
            continue;
        }
        if (a->i == a->len)
        {
            if (a->eof)
            {
                if (!a->cr)
                    break;
                b[n++] = 0; // the file ended in a CR on its own
                a->cr = false;
                continue;
            }
            int got = tc_file(true, a->buf, sizeof(a->buf));
            if (got < 0)
                return -1;
            a->len = got;
            a->i = 0;
            a->eof = got < (int)sizeof(a->buf);
            *total += got;
            continue;
        }
        int c = a->buf[a->i++], first = -1;
        if (a->cr && c != '\n')
            first = 0; // the CR before was on its own
        else if (!a->cr && c == '\n')
            first = '\r'; // an LF on its own
        a->cr = c == '\r';
        if (first >= 0)
        {
            b[n++] = first;
            if (n == TC_BLOCK)
            {
                a->carry = c;
                break;
            }
        }
        b[n++] = c;
    }
    return n;
}

/* A GET's ending: its ".part" file made local$ (ok) or deleted. q is local$'s path on drive, as getfullfilename()
   gives it. Returns the file system's error, 0 for none. */
static int tc_part_done(int drive, char *q, bool ok)
{
    char qp[FF_MAX_LFN];
    int r = 1;
    strcpy(qp, q);
    strcat(qp, ".part");
    FatFSFileSystem = drive;
    if (drive == 0)
        r = ok ? lfs_rename(&lfs, qp, q) : lfs_remove(&lfs, qp); // (littlefs replaces a file of the new name)
    else
    {
        int abort = OptionFileErrorAbort;
        OptionFileErrorAbort = 0;
        int mounted = InitSDCard(); // (which selects the FatFs drive)
        OptionFileErrorAbort = abort;
        if (mounted && ok)
        {
            f_unlink(q); // FatFs does not rename over a file
            r = f_rename(qp, q);
        }
        else if (mounted)
            r = f_unlink(qp);
    }
    FatFSFileSystem = FatFSFileSystemSave;
    return r;
}

void cmd_tftp_client(unsigned char *tp)
{
    unsigned char *p;
    bool put = false; // (SyntaxError() does not return, which GCC cannot see)
    if ((p = checkstring(tp, (unsigned char *)"GET")))
        put = false;
    else if ((p = checkstring(tp, (unsigned char *)"PUT")))
        put = true;
    else
        SyntaxError();
    getcsargs(&p, 7);
    tc_ascii_t a = {.carry = -1};
    bool ascii = argc >= 5 && checkstring(argv[argc - 1], (unsigned char *)"ASCII"); // (the default is binary)
    if (ascii)
        argc -= 2;
    if (argc != 3 && argc != 5)
        SyntaxError();
    char *server = (char *)getCstring(argv[0]);
    char *src = (char *)getCstring(argv[2]);
    char *dst;
    if (argc == 5)
        dst = (char *)getCstring(argv[4]);
    else
    { // the last part of the source's name
        dst = src;
        for (char *s = src; *s; s++)
            if (*s == '/' || *s == '\\' || *s == ':')
                dst = s + 1;
    }
    char *remote = put ? dst : src, *local = put ? src : dst;
    if (!*remote || !*local)
        error("No file name");

    tftp_client_stop(); // (one an error ended is gone already, through do_end)
    ip_addr_t addr;
    tcp_dns_lookup(server, &addr, 5000, "Failed to find TFTP address", "tftp");

    // the local file, opened here where its errors are ordinary ones: PUT reads local$, GET writes local$ + ".part"
    char q[FF_MAX_LFN] = {0};
    int drive = 0;
    tc_fnbr = FindFreeFileNbr();
    if (put)
    {
        if (!BasicFileOpen(local, tc_fnbr, FA_READ))
        {
            tc_fnbr = 0;
            return; // (MM.ERRNO says why: the file error abort is off)
        }
    }
    else
    {
        char part[FF_MAX_LFN + 2];
        getfullfilename(local, q); // q: local$'s path on its drive; FatFSFileSystem: the drive
        drive = FatFSFileSystem;
        FatFSFileSystem = FatFSFileSystemSave;
        if (strlen(q) + 5 >= FF_MAX_LFN)
        {
            tc_fnbr = 0;
            error("Pathname > % characters", FF_MAX_LFN - 1 - 5);
        }
        part[0] = 'A' + drive;
        part[1] = ':';
        strcpy(part + 2, q);
        strcat(part, ".part");
        if (!BasicFileOpen(part, tc_fnbr, FA_WRITE | FA_CREATE_ALWAYS))
        {
            tc_fnbr = 0;
            return;
        }
    }

    tc_pcb = udp_new_ip_type(IPADDR_TYPE_ANY);
    if (tc_pcb == NULL || udp_bind(tc_pcb, IP_ANY_TYPE, 0) != ERR_OK) // (port 0: lwIP chooses a free one)
    {
        tftp_client_stop();
        error("Failed to create pcb");
    }
    udp_recv(tc_pcb, tc_recv, NULL);

    // the request to the server's port 69: RRQ (1) or WRQ (2), the name and "octet" or "netascii"
    // (aligned: a block is read and written at out + 4, and FatFs moves a whole 512-byte one straight between the
    // card and it, which a DMA transfer wants on a word; -Os would leave a char array on a byte, see CMakeLists.txt)
    uint8_t out[TC_BLOCK + 4] __attribute__((aligned(4))), in[4];
    const char *mode = ascii ? "netascii" : "octet";
    int outlen = strlen(remote);
    out[0] = 0;
    out[1] = put ? 2 : 1;
    memcpy(out + 2, remote, outlen + 1);
    strcpy((char *)out + 3 + outlen, mode);
    outlen += 4 + strlen(mode);
    tc_send(&addr, 69, out, outlen);

    u16_t port = 0;    // the server's port for this transfer, from its first answer
    u16_t block = 0;   // the block written last (GET) or acknowledged last (PUT)
    bool last = false; // the short block has been sent (PUT)
    bool done = false;
    uint32_t total = 0;
    int resends = 0;
    char why[64] = {0}; // why the transfer failed; "" while it has not
    uint64_t sent = time_us_64();
    while (!done && !*why)
    {
        if (startupcomplete)
        {
            cyw43_arch_poll();
            NetYield();
        }
        routinechecks(); // (the console: a Ctrl-C from the USB one is seen only here)
        if (MMAbort)
        {
            tc_send_error(&addr, port ? port : 69, 0, "Cancelled");
            strcpy(why, "*"); // (Ctrl-C, once the file is tidied)
            break;
        }
        if (tc_pkt == NULL)
        {
            if (time_us_64() - sent < TC_RESEND_US)
                continue;
            if (resends++ == TC_RESENDS)
            {
                strcpy(why, "TFTP timeout");
                break;
            }
            tc_send(&addr, port ? port : 69, out, outlen); // the request, the last DATA or the last ACK
            sent = time_us_64();
            continue;
        }
        struct pbuf *pk = tc_pkt;
        // The server answers from a port of its own for the transfer: its first answer fixes it. A packet from any
        // other address or port is told it is not part of the transfer (RFC 1350) and is otherwise ignored.
        if (!ip_addr_eq(&tc_pkt_addr, &addr) || (port && tc_pkt_port != port))
            tc_send_error(&tc_pkt_addr, tc_pkt_port, 5, "Unknown transfer ID");
        else if (pk->tot_len >= 4 && pbuf_copy_partial(pk, in, 4, 0) == 4 && in[0] == 0)
        {
            int op = in[1], n = pk->tot_len - 4;
            u16_t num = (u16_t)(in[2] << 8 | in[3]);
            port = tc_pkt_port;
            if (op == 5) // ERROR from the server, with its message as far as there is room for it
            {
                int m = n < (int)sizeof(why) - 20 ? n : (int)sizeof(why) - 20;
                strcpy(why, "TFTP server error: ");
                pbuf_copy_partial(pk, why + 19, m, 4);
                why[19 + m] = 0;
                CleanText(why);
                if (why[19] == 0)
                    sprintf(why + 19, "code %d", num);
            }
            else if (!put && op == 3 && n <= TC_BLOCK) // DATA
            {
                if (num == (u16_t)(block + 1)) // the next block (an earlier one again is only acknowledged again)
                {
                    pbuf_copy_partial(pk, out + 4, n, 4);
                    int m = ascii ? tc_ascii_in(out + 4, n, &a) : n;
                    if (m && tc_file(false, out + 4, m) < 0)
                    {
                        tc_send_error(&addr, port, 3, "Write failed");
                        strcpy(why, MMErrMsg);
                    }
                    block = num;
                    total += m;
                    done = n < TC_BLOCK; // the short block is the last
                }
                if (!*why && num == block)
                {
                    out[1] = 4; // ACK
                    out[2] = block >> 8;
                    out[3] = block;
                    outlen = 4;
                    tc_send(&addr, port, out, outlen);
                    sent = time_us_64();
                    resends = 0;
                }
            }
            else if (put && op == 4 && num == block) // ACK of the block sent last (an ACK repeated is ignored)
            {
                if (last)
                    done = true; // the short block has arrived
                else
                {
                    // (total counts the file's bytes: tc_ascii_out adds those it reads, as the wire's can be more)
                    int got = ascii ? tc_ascii_out(out + 4, &a, &total) : tc_file(true, out + 4, TC_BLOCK);
                    if (got < 0)
                    {
                        tc_send_error(&addr, port, 0, "Read failed");
                        strcpy(why, MMErrMsg);
                    }
                    else
                    {
                        block++;
                        out[1] = 3; // DATA
                        out[2] = block >> 8;
                        out[3] = block;
                        outlen = got + 4;
                        last = got < TC_BLOCK;
                        if (!ascii)
                            total += got;
                        tc_send(&addr, port, out, outlen);
                        sent = time_us_64();
                        resends = 0;
                    }
                }
            }
        }
        pbuf_free(pk);
        tc_pkt = NULL;
    }

    // the file closed and the socket gone, then a GET's ".part" file made local$ or deleted
    int fnbr = tc_fnbr;
    tc_fnbr = 0;
    if (fnbr)
    {
        int abort = OptionFileErrorAbort;
        OptionFileErrorAbort = 0;
        FileClose(fnbr);
        OptionFileErrorAbort = abort;
        if (FSerror && !*why)
            strcpy(why, MMErrMsg);
    }
    tftp_client_stop();
    if (!put)
    {
        int r = tc_part_done(drive, q, !*why);
        if (r && !*why)
        { // the rename failed: its error, as RENAME reports it
            FatFSFileSystem = drive;
            FSerror = r;
            ErrorCheck(0);
            FatFSFileSystem = FatFSFileSystemSave;
            return;
        }
    }
    if (*why == '*')
        CheckAbort();
    if (*why)
        error("$", why);
    if (!optionsuppressstatus)
    {
        char s[48];
        sprintf(s, "TFTP %s complete, %lu bytes\r\n", put ? "put" : "get", (unsigned long)total);
        MMPrintString(s);
    }
}
