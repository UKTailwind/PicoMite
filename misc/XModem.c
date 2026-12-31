/***********************************************************************************************************************
PicoMite MMBasic

XModem.c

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
/**
 * @file XModem.c
 * @author Geoff Graham, Peter Mather
 * @brief Source for the MMBasic XMODEM command
 */
/**
 * @cond
 * The following section will be excluded from the documentation.
 */

#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"

// Protocol constants
#define SOH 0x01  // Start of 128-byte block
#define STX 0x02  // Start of 1024-byte block
#define EOT 0x04  // End of transmission
#define ACK 0x06  // Acknowledge
#define NAK 0x15  // Not acknowledge
#define CAN 0x18  // Cancel
#define CRC16 'C' // Request CRC-16 mode
#define PAD 0x1a

#define PACKET_SIZE_128 128
#define PACKET_SIZE_1024 1024
#define PACKET_TIMEOUT 3000000 // 3 seconds
#define X_BUF_SIZE PACKET_SIZE_128 + 6
#define MAXRETRANS 25
#define DLY_1S 1000000
#define X_BLOCK_SIZE 128
#define XMODEMBUFFERSIZE EDIT_BUFFER_SIZE // (the RP2350 builds without a USB keyboard had 4 KB less, YMODEM's, until it went)
// Calculate CRC-16 (CCITT)
static const unsigned short crc16_ccitt_table[256] = {
    0x0000, 0x1021, 0x2042, 0x3063, 0x4084, 0x50a5, 0x60c6, 0x70e7,
    0x8108, 0x9129, 0xa14a, 0xb16b, 0xc18c, 0xd1ad, 0xe1ce, 0xf1ef,
    0x1231, 0x0210, 0x3273, 0x2252, 0x52b5, 0x4294, 0x72f7, 0x62d6,
    0x9339, 0x8318, 0xb37b, 0xa35a, 0xd3bd, 0xc39c, 0xf3ff, 0xe3de,
    0x2462, 0x3443, 0x0420, 0x1401, 0x64e6, 0x74c7, 0x44a4, 0x5485,
    0xa56a, 0xb54b, 0x8528, 0x9509, 0xe5ee, 0xf5cf, 0xc5ac, 0xd58d,
    0x3653, 0x2672, 0x1611, 0x0630, 0x76d7, 0x66f6, 0x5695, 0x46b4,
    0xb75b, 0xa77a, 0x9719, 0x8738, 0xf7df, 0xe7fe, 0xd79d, 0xc7bc,
    0x48c4, 0x58e5, 0x6886, 0x78a7, 0x0840, 0x1861, 0x2802, 0x3823,
    0xc9cc, 0xd9ed, 0xe98e, 0xf9af, 0x8948, 0x9969, 0xa90a, 0xb92b,
    0x5af5, 0x4ad4, 0x7ab7, 0x6a96, 0x1a71, 0x0a50, 0x3a33, 0x2a12,
    0xdbfd, 0xcbdc, 0xfbbf, 0xeb9e, 0x9b79, 0x8b58, 0xbb3b, 0xab1a,
    0x6ca6, 0x7c87, 0x4ce4, 0x5cc5, 0x2c22, 0x3c03, 0x0c60, 0x1c41,
    0xedae, 0xfd8f, 0xcdec, 0xddcd, 0xad2a, 0xbd0b, 0x8d68, 0x9d49,
    0x7e97, 0x6eb6, 0x5ed5, 0x4ef4, 0x3e13, 0x2e32, 0x1e51, 0x0e70,
    0xff9f, 0xefbe, 0xdfdd, 0xcffc, 0xbf1b, 0xaf3a, 0x9f59, 0x8f78,
    0x9188, 0x81a9, 0xb1ca, 0xa1eb, 0xd10c, 0xc12d, 0xf14e, 0xe16f,
    0x1080, 0x00a1, 0x30c2, 0x20e3, 0x5004, 0x4025, 0x7046, 0x6067,
    0x83b9, 0x9398, 0xa3fb, 0xb3da, 0xc33d, 0xd31c, 0xe37f, 0xf35e,
    0x02b1, 0x1290, 0x22f3, 0x32d2, 0x4235, 0x5214, 0x6277, 0x7256,
    0xb5ea, 0xa5cb, 0x95a8, 0x8589, 0xf56e, 0xe54f, 0xd52c, 0xc50d,
    0x34e2, 0x24c3, 0x14a0, 0x0481, 0x7466, 0x6447, 0x5424, 0x4405,
    0xa7db, 0xb7fa, 0x8799, 0x97b8, 0xe75f, 0xf77e, 0xc71d, 0xd73c,
    0x26d3, 0x36f2, 0x0691, 0x16b0, 0x6657, 0x7676, 0x4615, 0x5634,
    0xd94c, 0xc96d, 0xf90e, 0xe92f, 0x99c8, 0x89e9, 0xb98a, 0xa9ab,
    0x5844, 0x4865, 0x7806, 0x6827, 0x18c0, 0x08e1, 0x3882, 0x28a3,
    0xcb7d, 0xdb5c, 0xeb3f, 0xfb1e, 0x8bf9, 0x9bd8, 0xabbb, 0xbb9a,
    0x4a75, 0x5a54, 0x6a37, 0x7a16, 0x0af1, 0x1ad0, 0x2ab3, 0x3a92,
    0xfd2e, 0xed0f, 0xdd6c, 0xcd4d, 0xbdaa, 0xad8b, 0x9de8, 0x8dc9,
    0x7c26, 0x6c07, 0x5c64, 0x4c45, 0x3ca2, 0x2c83, 0x1ce0, 0x0cc1,
    0xef1f, 0xff3e, 0xcf5d, 0xdf7c, 0xaf9b, 0xbfba, 0x8fd9, 0x9ff8,
    0x6e17, 0x7e36, 0x4e55, 0x5e74, 0x2e93, 0x3eb2, 0x0ed1, 0x1ef0};

void xmodemTransmit(progtext_t *text, int fnbr);
void xmodemReceive(char *sp, int maxbytes, int fnbr, int crunch);
int FindFreeFileNbr(void);
bool rcvnoint = false;

/*  @endcond */

// the buffer a program is received into, for XMODEM and ZMODEM RECEIVE with no file name: the program
// and everything else in the heap is cleared to make room
char *ProgramReceiveBuffer(int *size)
{
    ClearProgram(true); // we need all the RAM
    HeapReleaseForBuffer();
    *size = XMODEMBUFFERSIZE;
    return GetTempMemory(XMODEMBUFFERSIZE);
}

/* The program in memory as text, each line ending in CR LF, for XMODEM and ZMODEM SEND with no file name.  It is
   expanded a line at a time as it is sent.  (It used to be expanded whole, into a buffer of nearly all the heap whatever
   the program's size, and one multi-line IF was enough for "Not enough memory": the prompt keeps a table of them in the
   heap.)  A first line of "'#" (the file LOAD read the program from) is left out. */

// the next line of the program into t->line: false at the end of the program
static bool ProgTextLine(progtext_t *t)
{
    t->at = t->len = 0;
    if (*t->next != T_NEWLINE)
        return false;
    t->next = llist((unsigned char *)t->line, t->next);
    t->len = strlen(t->line);
    t->line[t->len++] = '\r';
    t->line[t->len++] = '\n';
    return true;
}

// back to the first line; the name in a "'#" line goes to name (FF_MAX_LFN bytes) if that is not NULL
static void ProgTextStart(progtext_t *t, char *name)
{
    t->next = ProgMemory;
    t->pos = 0;
    if (ProgTextLine(t) && t->line[0] == '\'' && t->line[1] == '#')
    {
        if (name != NULL)
            snprintf(name, FF_MAX_LFN, "%.*s", t->len - 4, &t->line[2]);
        t->len = 0;
    }
}

progtext_t *ProgTextOpen(char *name)
{
    progtext_t *t;
    closeframebuffer('A');
    CloseAudio(1);
    ClearVars(0, true); // (a program's arrays may have left no room even for this)
    t = GetTempMemory(sizeof(progtext_t));
    ProgTextStart(t, name);
    return t;
}

// the next n bytes of the text, or as many as there are
int ProgTextRead(progtext_t *t, char *to, int n)
{
    int done = 0;
    while (done < n)
    {
        int k = t->len - t->at;
        if (k == 0)
        {
            if (!ProgTextLine(t))
                break;
            continue;
        }
        if (k > n - done)
            k = n - done;
        if (to != NULL)
            memcpy(to + done, &t->line[t->at], k);
        t->at += k;
        done += k;
    }
    t->pos += done;
    return done;
}

// to pos bytes from the start of the text: from the first line again if that is behind us
void ProgTextSeek(progtext_t *t, int pos)
{
    if (pos < t->pos)
        ProgTextStart(t, NULL);
    ProgTextRead(t, NULL, pos - t->pos);
}

// the length of the text, which is left at its start
int ProgTextSize(progtext_t *t)
{
    int size;
    ProgTextSeek(t, 0);
    size = ProgTextRead(t, NULL, 0x7fffffff);
    ProgTextSeek(t, 0);
    return size;
}

#if defined(rp2350) && !defined(USBKEYBOARD)
/* YMODEM was removed on 18 December 2026 (Peter: deprecated). Its entry stays in the command table, on the builds that
   had it, so that the commands after it keep their token numbers and a program saved before still reads right. */
void cmd_ymodem(void)
{
    error("YMODEM has been removed: use ZMODEM");
}
#endif

static unsigned char BreakKeySave, XmodemOn = false;
// a transfer has ended, or an error has: Ctrl-C and the serial console work again
void MIPS16 XmodemOver(void)
{
    if (!XmodemOn)
        return;
    XmodemOn = false;
    BreakKey = BreakKeySave;
    if (rcvnoint)
        uart_set_irq_enables((Option.SerialConsole & 3) == 1 ? uart0 : uart1, true, false);
    rcvnoint = false;
}
static void MIPS16 XmodemFail(char *msg, int fnbr)
{
    if (fnbr)
        ForceFileClose(fnbr);
    error(msg);
}

void MIPS16 cmd_xmodem(void)
{
    THREAD_MAIN_ONLY(); // (the main program's only: Thread.c)
    char *buf;
    int rcv = 0, fnbr, crunch = false;
    char *fname;
    rcvnoint = false;
    ClearExternalIO();
    if (mytoupper(*cmdline) == 'R')
        rcv = true;
    else if (mytoupper(*cmdline) == 'S')
        rcv = false;
    else if (mytoupper(*cmdline) == 'C')
        crunch = rcv = true;
    else
        SyntaxError();
    ;
    while (isalpha(*cmdline))
        cmdline++; // find the filename (if it is there)
    skipspace(cmdline);

    if (*cmdline == 0 || *cmdline == '\'')
    {
        // no file name, so this is a transfer to/from program memory
        if (CurrentLinePtr)
            StandardError(10);
        BreakKeySave = BreakKey;
        XmodemOn = true;
        BreakKey = 0;
        if (rcv)
        {
            int size;
            buf = ProgramReceiveBuffer(&size);
            xmodemReceive(buf, size, 0, crunch);
            ClearSavedVars(); // clear any saved variables
            SaveProgramToFlash((unsigned char *)buf, true, PROGRAM_FLASH);
        }
        else
        {
            xmodemTransmit(ProgTextOpen(NULL), 0); // send it off
        }
    }
    else
    {
        // this is a transfer to/from the SD card
        if (crunch)
            error("Invalid command");
        if (!InitSDCard())
            return;
        fname = (char *)getFstring(cmdline); // get the file name (a FUNCTION in it can open a file)
        fnbr = FindFreeFileNbr();
        if (!BasicFileOpen(fname, fnbr, rcv ? FA_WRITE | FA_CREATE_ALWAYS : FA_READ))
            return;
        BreakKeySave = BreakKey;
        XmodemOn = true;
        BreakKey = 0;
        if (rcv)
        {
            if (Option.SerialConsole && filesource[fnbr] != FATFSFILE)
            {
                while (ConsoleTxBufTail != ConsoleTxBufHead) // drain any outgoing chracters
                {
                }
                rcvnoint = true;
                uart_set_irq_enables((Option.SerialConsole & 3) == 1 ? uart0 : uart1, false, false);
            }
            xmodemReceive(NULL, 0, fnbr, false);
        }
        else
            xmodemTransmit(NULL, fnbr);
        FileClose(fnbr);
    }
    XmodemOver();
    cmdline = NULL;
    do_end(false);
    longjmp(mark, 1); // jump back to the input prompt
}

/*
 * @cond
 * The following section will be excluded from the documentation.
 */

// Replace _inbyte with this version that uses a local FIFO buffer
// Call with timeout = 0 to just poll and fill FIFO without removing a byte
// Returns the byte value (0-255) on success, or -1 on timeout/no data
// When timeout = 0, returns count of bytes in FIFO (0 if empty, -1 unchanged for compatibility)
// Replace the _inbyte function with this corrected version
#ifdef rp2350
#define FIFOSIZE 1024
#else
#define FIFOSIZE 128
#endif
#if !defined(PICOMITEWEB) && !defined(rp2350)
int __not_in_flash_func(_inbyte)(int timeout)
#else
int _inbyte(int timeout)
#endif
{
    static unsigned char local_fifo[FIFOSIZE]; // Match hardware FIFO size
    static int fifo_count = 0;
    static int fifo_head = 0;

    int c;

    if (!rcvnoint)
    {
        // USB CDC mode - no change
        uint64_t timer = time_us_64() + timeout;
        while (time_us_64() < timer)
        {
            c = getConsole();
            if (c != -1)
            {
                return c;
            }
        }
        return -1;
    }

    // UART mode - use local FIFO
    uart_inst_t *uart = (Option.SerialConsole & 3) == 1 ? uart0 : uart1;

    // ALWAYS drain hardware FIFO first (no waiting, just grab what's there)
    int fifo_tail = (fifo_head + fifo_count) % FIFOSIZE;
    while (uart_is_readable(uart) && fifo_count < FIFOSIZE)
    {
        local_fifo[fifo_tail] = uart_getc(uart);
        fifo_tail = (fifo_tail + 1) % FIFOSIZE;
        fifo_count++;
    }

    // If timeout is 0, this is a poll request - don't remove byte
    if (timeout == 0)
    {
        return fifo_count > 0 ? fifo_count : -1;
    }

    // If we have bytes in local FIFO, return one
    if (fifo_count > 0)
    {
        c = local_fifo[fifo_head];
        fifo_head = (fifo_head + 1) % FIFOSIZE;
        fifo_count--;
        return c;
    }

    // Local FIFO empty - wait for at least 1 byte with timeout
    uint64_t timer = time_us_64() + timeout;
    while (time_us_64() < timer && !uart_is_readable(uart))
    {
        // Just wait for first byte
    }

    // Timeout - no data arrived
    if (!uart_is_readable(uart))
    {
        return -1;
    }

    // Data arrived - drain ALL available bytes from HW FIFO
    // Since local FIFO was empty, reset pointers for simplicity
    fifo_head = 0;
    fifo_count = 0;
    fifo_tail = 0;
    return uart_getc(uart);
}
char _outbyte(char c, int f)
{
    if (!rcvnoint)
        SerialConsolePutC(c, f);
    else
        uart_write_blocking((Option.SerialConsole & 3) == 1 ? uart0 : uart1, (uint8_t *)&c, 1);
    return c;
}

// for the MX470 we don't want any XModem data echoed to the LCD panel
// #define _outbyte(c,d) SerialConsolePutC(c,d)

// CRC-16 (CCITT) of a packet, for XMODEM's CRC mode
unsigned short crc16_ccitt(unsigned char *buf, int len)
{
    unsigned short crc = 0;
    int i;

    for (i = 0; i < len; i++)
    {
        crc = (crc << 8) ^ crc16_ccitt_table[((crc >> 8) ^ buf[i]) & 0xFF];
    }
    return crc;
}

// XMODEM Protocol Implementation
// Simple, efficient file transfer protocol
// Uses 128-byte blocks with CRC-16 for reliability

#include <string.h>
#include <stdio.h>

// Note: the protocol constants (SOH, EOT, ACK, NAK, CAN, CRC16), PACKET_TIMEOUT and crc16_ccitt() are above.
// (YMODEM, which shared them, was removed on 18 December 2026: ZMODEM is the fast transfer.)

#define XPACKET_SIZE 128
#define XMAXRETRANS 25
static int check(const unsigned char *buf, int sz)
{
    int i;
    unsigned char cks = 0;
    for (i = 0; i < sz; ++i)
    {
        cks += buf[i];
    }
    if (cks == buf[sz])
        return 1;

    return 0;
}

static void flushinput(void)
{
    while (_inbyte(((DLY_1S) * 3) >> 1) >= 0)
    {
#ifdef PICOMITEWEB
        ProcessWeb(1);
#endif
        ProcessBT();
    }
}

void xmodemReceive(char *sp, int maxbytes, int fnbr, int crunch)
{
    unsigned char xbuff[X_BUF_SIZE];
    unsigned char *p;
    unsigned char trychar = NAK; //'C';
    unsigned char packetno = 1;
    int i, c;
    int retry, retrans = MAXRETRANS;
    CrunchData((unsigned char **)&sp, 0); // initialise the crunch subroutine
    // first establish communication with the remote
    while (1)
    {
        for (retry = 0; retry < 32; ++retry)
        {
            if (trychar)
                _outbyte(trychar, 1);
            if ((c = _inbyte((DLY_1S) << 1)) >= 0)
            {
                switch (c)
                {
                case SOH:
                    goto start_recv;
                case EOT:
                    flushinput();
                    _outbyte(ACK, 1);
                    ;
                    if (sp != NULL)
                    {
                        if (maxbytes <= 0)
                            XmodemFail("Not enough memory", fnbr);
                        *sp++ = 0; // terminate the data
                    }
                    return; // no more data
                case CAN:
                    flushinput();
                    _outbyte(ACK, 1);
                    XmodemFail("Cancelled by remote", fnbr);
                    break;
                default:
                    break;
                }
            }
        }
        flushinput();
        _outbyte(CAN, 1);
        _outbyte(CAN, 1);
        _outbyte(CAN, 1);
        XmodemFail("Remote did not respond", fnbr); // no sync

    start_recv:
        trychar = 0;
        p = xbuff;
        *p++ = SOH;
        for (i = 0; i < (X_BLOCK_SIZE + 3); ++i)
        {
            if ((c = _inbyte(DLY_1S)) < 0)
                goto reject;
            *p++ = c;
        }
        if (xbuff[1] == (unsigned char)(~xbuff[2]) && (xbuff[1] == packetno || xbuff[1] == (unsigned char)packetno - 1) && check(&xbuff[3], X_BLOCK_SIZE))
        {
            if (xbuff[1] == packetno)
            {
                if (sp != NULL)
                {
                    for (i = 0; i < X_BLOCK_SIZE; i++)
                    {
                        // save the data to the RAM buffer
                        if (--maxbytes > 0)
                        {
                            if (xbuff[i + 3] == PAD)
                                continue;
                            if (xbuff[i + 3] == 0)
                                continue;
                            if (crunch)
                                CrunchData((unsigned char **)&sp, xbuff[i + 3]);
                            else
                                *sp++ = xbuff[i + 3]; // saving to a memory buffer
                        }
                    }
                }
                else
                {
                    // we are saving to a file - write entire block at once
                    FilePutData((char *)&xbuff[3], fnbr, X_BLOCK_SIZE);
                }
                ++packetno;
                retrans = MAXRETRANS + 1;
            }
            if (--retrans <= 0)
            {
                flushinput();
                _outbyte(CAN, 1);
                _outbyte(CAN, 1);
                _outbyte(CAN, 1);
                XmodemFail("Too many errors", fnbr);
            }
            _outbyte(ACK, 1);
            continue;
        }
    reject:
        flushinput();
        _outbyte(NAK, 1);
    }
}

// XMODEM transmit function
// text: the program in memory (NULL if sending from file)
// fnbr: file number if sending from file
void xmodemTransmit(progtext_t *text, int fnbr)
{
    unsigned char buf[XPACKET_SIZE];
    int packet_num = 1; // XMODEM starts at packet 1
    int c;
    int use_crc = 0;
    int retry;

    // Wait for receiver to request start (NAK)
    for (retry = 0; retry < 60; retry++)
    {
        c = _inbyte(1000000);
        if (c == NAK)
        {
            use_crc = 0; // Receiver wants checksum
            break;
        }
        else if (c == CRC16)
        {
            use_crc = 1; // Receiver wants CRC (not standard XMODEM but common)
            break;
        }
        else if (c == CAN)
        {
            XmodemFail("Cancelled by remote", fnbr);
            return;
        }
    }

    if (retry >= 60)
    {
        XmodemFail("Receiver did not respond", fnbr);
        return;
    }

    // Send data packets
    while (1)
    {
        int data_len = 0;

        // Read data for this packet
        memset(buf, 0, XPACKET_SIZE); // Fill with NULL (padding)

        if (text != NULL)
        {
            // From memory
            data_len = ProgTextRead(text, (char *)buf, XPACKET_SIZE);
        }
        else
        {
            // From file
            while (data_len < XPACKET_SIZE && !FileEOF(fnbr))
            {
                buf[data_len++] = FileGetChar(fnbr);
            }
        }

        // If we read no data, we're done
        if (data_len == 0)
            break;

        // Send packet with retries
        for (retry = 0; retry < XMAXRETRANS; retry++)
        {
            _outbyte(SOH, 0);
            _outbyte(packet_num & 0xFF, 0);
            _outbyte((~packet_num) & 0xFF, 0);

            // Send data
            for (int i = 0; i < XPACKET_SIZE; i++)
            {
                _outbyte(buf[i], 0);
            }

            // Send CRC or checksum
            if (use_crc)
            {
                unsigned short crc = crc16_ccitt(buf, XPACKET_SIZE);
                _outbyte((crc >> 8) & 0xFF, 0);
                _outbyte(crc & 0xFF, 1); // Flush on last byte of packet
            }
            else
            {
                unsigned char csum = 0;
                for (int i = 0; i < XPACKET_SIZE; i++)
                {
                    csum += buf[i];
                }
                _outbyte(csum, 1); // Flush on last byte of packet
            }

            // Wait for ACK
            c = _inbyte(PACKET_TIMEOUT);
            if (c == ACK)
            {
                break;
            }
            else if (c == CAN)
            {
                XmodemFail("Cancelled by remote", fnbr);
                return;
            }
            else if (c == NAK)
            {
                // Receiver wants us to resend - retry
                continue;
            }
            // Timeout - retry
        }

        if (retry >= XMAXRETRANS)
        {
            _outbyte(CAN, 0);
            _outbyte(CAN, 0);
            _outbyte(CAN, 1); // Flush on last byte
            XmodemFail("Too many errors", fnbr);
            return;
        }

        packet_num = (packet_num + 1) & 0xFF;
    }

    // Send EOT
    for (retry = 0; retry < 10; retry++)
    {
        _outbyte(EOT, 1);
        c = _inbyte(PACKET_TIMEOUT);
        if (c == ACK)
        {
            return; // Success
        }
    }

    // Timeout on EOT, but transfer is probably complete anyway
    return;
}