/***********************************************************************************************************************
PicoMite MMBasic

FrameBuffer.c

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
 * @file FrameBuffer.c
 * @author Geoff Graham, Peter Mather
 * @brief Source for the FRAMEBUFFER MMBasic command: framebuffer/layer
 *        creation and switching, the frame-to-LCD mirroring path and the
 *        core1 merge support. Both implementations live here — the
 *        LCD-panel builds (!PICOMITEVGA) and the VGA/HDMI builds — split
 *        out of Draw.c.
 */
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "Memory.h"
#include "DrawInternal.h"

// a bare buffer letter (FRAMEBUFFER WRITE F) is the whole argument, perhaps with a comment: checkstring() alone takes
// l$ or f(1) for the letter, whatever they hold, and those belong to the string form (issue #112)
static int BufferLetter(unsigned char *p, const char *letter)
{
    unsigned char *tp = checkstring(p, (unsigned char *)letter);
    return tp != NULL && (*tp == 0 || *tp == '\'');
}
#if !defined(PICOMITEWEB) || defined(PICOMITEPICOCALC) || defined(PICOMITEWEBUSB)
#include "pico/multicore.h"
extern mutex_t frameBufferMutex;
#endif
#if PICOMITERP2350
#include "VGA222.h"
#endif
#ifndef PICOMITEVGA
extern int map[16];
#else
extern volatile int QVgaScanLine;
#endif /*                                                                \
        * @cond                                                          \
        * The following section will be excluded from the documentation. \
        */
#if !defined(PICOMITEVGA) || defined(rp2350)
/* Word-wide transparency merge, one lane per pixel. A word of layer[] is
   compared lane-by-lane against t (the transparent colour replicated into
   every lane); lanes that differ come from the layer, the rest from the
   frame. low is every lane's bits below its top bit, high is every lane's
   top bit, shift moves a lane's top bit to its bit 0 and lanemax is one
   full lane of ones. The zero test is the classic SWAR one: a lane of
   (z & low) + low has its top bit set exactly when the low bits are not
   all zero, ORing z itself in covers a set top bit, and the lanes never
   carry into each other. Lanes: 4-bit (0x77777777, 0x88888888, 3, 0xF),
   8-bit (0x7F7F7F7F, 0x80808080, 7, 0xFF), 16-bit (0x7FFF7FFF,
   0x80008000, 15, 0xFFFF). The big framebuffers live in PSRAM, so
   reading them a word at a time is what makes the merge fast. */
static void merge_words(uint32_t *d, const uint32_t *f, const uint32_t *l, int n, uint32_t t, uint32_t low, uint32_t high, int shift, uint32_t lanemax)
{
    while (n--)
    {
        uint32_t v = *l++;
        uint32_t z = v ^ t;
        uint32_t mask = ((((z & low) + low) | z) & high) >> shift;
        mask *= lanemax;
        *d++ = (v & mask) | (*f++ & ~mask);
    }
}
#endif

#if defined(PICOMITEVGA) && defined(rp2350)
/* Whole-buffer merge for FRAMEBUFFER MERGE on VGA/HDMI. F and 2 are usually
   in PSRAM (GetMemory sends anything over half the heap there), and reading
   two PSRAM streams alternately in one loop defeats the QMI's sequential
   bursts: measured 16-21 ms for a 150 KB mode 3 merge against a 4.4 ms
   memcpy of one buffer. Staging each source through SRAM with memcpy, then
   merging from SRAM, gets close to the two-memcpy floor. 256 bytes per
   stage keeps the stack cost small (core 0 only). */
#define MERGE_STAGE_BYTES 256
static void merge_buffers(uint8_t *d, const uint8_t *f, const uint8_t *l, int bytes, uint32_t t, uint32_t low, uint32_t high, int shift, uint32_t lanemax)
{
    uint32_t fs[MERGE_STAGE_BYTES / 4], ls[MERGE_STAGE_BYTES / 4];
    while (bytes > 0)
    {
        int n = bytes > MERGE_STAGE_BYTES ? MERGE_STAGE_BYTES : bytes;
        memcpy(fs, f, n);
        memcpy(ls, l, n);
        merge_words((uint32_t *)d, fs, ls, n >> 2, t, low, high, shift, lanemax);
        d += n;
        f += n;
        l += n;
        bytes -= n;
    }
}
#elif !defined(PICOMITEVGA)
/* Composite one run of RGB121 (two pixels per byte) pixels: each nibble of
   layer[] whose value is the transparent colour is replaced by the matching
   nibble of frame[], everything else comes from layer[]. dst may alias frame
   (in-place merge) because frame is read before dst is written. Used by the
   LCD merge()/blitmerge() paths. */
static void merge_scanline(uint8_t *dst, const uint8_t *frame, const uint8_t *layer, int width, uint8_t colour)
{
    uint8_t highcolour = colour << 4;
    int x = 0;

    /* All three word-aligned (the full-width LCD merge and every VGA/HDMI
       call): do the bulk four bytes at a time, then finish any tail below.
       An unaligned region (blitmerge at an odd x0) takes the byte loop;
       the M0+ cannot do unaligned word loads. */
    if (!(((uintptr_t)dst | (uintptr_t)frame | (uintptr_t)layer) & 3))
    {
        merge_words((uint32_t *)dst, (const uint32_t *)frame, (const uint32_t *)layer, width >> 2, colour * 0x11111111u, 0x77777777u, 0x88888888u, 3, 0xFu);
        x = width & ~3;
    }
    for (; x < width; x++)
    {
        uint8_t f = frame[x];
        uint8_t s = layer[x];
        uint8_t top = s & 0xF0;
        uint8_t bottom = s & 0x0F;
        if (top == highcolour)
            top = f & 0xF0;
        if (bottom == colour)
            bottom = f & 0x0F;
        dst[x] = top | bottom;
    }
}
#endif

#ifndef PICOMITEVGA
/* The displays a framebuffer, a layer and a BLIT MEMORY to the screen work with: the SPI colour panels, the parallel
   (SSD1963 type) panels and, on the RP2350, VGA222 and the buffered SPI panels.  On any other, FRAMEBUFFER WRITE F
   drew on the panel as before, and copyframetoscreen took its SSD1963 branch, which with no SSD1963 set up wrote the
   pixels to the outputs of GP0-GP15 (an SSD1306I2C on an RP2040 driving a PLC's outputs, V7.00.00RC7). */
static bool framebuffer_display(void)
{
#if PICOMITERP2350
    if (Option.DISPLAY_TYPE >= VGA222)
        return true;
#endif
    return (Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel) ||
           (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE < VIRTUAL);
}
// FRAMEBUFFER CREATE and LAYER: a display, and one of those (with no display the buffer was 0 bytes: "Not enough
// memory for 0 bytes"). The I2C and buffered monochrome panels keep a copy of the screen already: AUTOREFRESH OFF
// draws on it unseen and REFRESH shows it.
static void framebuffer_check(void)
{
    if (!Option.DISPLAY_TYPE || !HRes || !VRes)
        error("Display not configured");
    if (Option.DISPLAY_TYPE <= I2C_PANEL || (Option.DISPLAY_TYPE >= BufferedPanel && Option.DISPLAY_TYPE <= ST7920))
        error("Not on this display: use OPTION AUTOREFRESH OFF and REFRESH");
    if (!framebuffer_display())
        StandardError(1);
}
void restorepanel(void)
{
#ifdef GUICONTROLS
    /* Will rebind drawing primitives and (often) clear WriteBuf. Drop
       the cursor's save-buffer reference first so a later restore
       doesn't leak stale pixels onto the panel. */
    CursorHide();
#endif
    if (IS_VIRTUAL_DISPLAY(Option.DISPLAY_TYPE))
    {
        InitDisplayVirtual();
        return;
    }
    if (Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel)
    {
        if (Option.DISPLAY_ORIENTATION == PORTRAIT)
        {
            DrawRectangle = DrawRectangleSPISCR;
            DrawBitmap = DrawBitmapSPISCR;
            DrawBuffer = DrawBufferSPISCR;
            DrawPixel = DrawPixelNormal;
            ScrollLCD = ScrollLCDSPISCR;
            DrawBLITBuffer = DrawBufferSPISCR;
            if (Option.DISPLAY_TYPE == ILI9341 || Option.DISPLAY_TYPE == ST7796SP || Option.DISPLAY_TYPE == ST7796S || Option.DISPLAY_TYPE == ILI9488 || Option.DISPLAY_TYPE == ILI9488P || Option.DISPLAY_TYPE == ST7789B || Option.DISPLAY_TYPE == ST7365P)
            {
                ReadBuffer = ReadBufferSPISCR;
                ReadBLITBuffer = ReadBufferSPISCR;
            }
            else
            {
                /* A panel with no read-back must go back to "not readable".
                   setframebuffer() had bound the readers to ReadBuffer16, which
                   reads WriteBuf, and WriteBuf is about to be NULLed below: left
                   bound, the next SAVE IMAGE / BLIT READ / PIXEL passed the
                   DisplayNotSet test and read through a null pointer. */
                ReadBuffer = (void (*)(int, int, int, int, unsigned char *))DisplayNotSet;
                ReadBLITBuffer = (void (*)(int, int, int, int, unsigned char *))DisplayNotSet;
            }
        }
        else
        {
            DrawRectangle = DrawRectangleSPI;
            DrawBitmap = DrawBitmapSPI;
            DrawBuffer = DrawBufferSPI;
            DrawBLITBuffer = DrawBufferSPI;
            DrawPixel = DrawPixelNormal;
            if (Option.DISPLAY_TYPE == ILI9341 || Option.DISPLAY_TYPE == ST7796SP || Option.DISPLAY_TYPE == ST7796S || Option.DISPLAY_TYPE == ILI9488 || Option.DISPLAY_TYPE == ILI9488P || Option.DISPLAY_TYPE == ST7789B || Option.DISPLAY_TYPE == ST7365P)
            {
                ReadBLITBuffer = ReadBufferSPI;
                ReadBuffer = ReadBufferSPI;
                ScrollLCD = ScrollLCDSPI;
            }
            else
            {
                /* see the portrait branch above */
                ReadBuffer = (void (*)(int, int, int, int, unsigned char *))DisplayNotSet;
                ReadBLITBuffer = (void (*)(int, int, int, int, unsigned char *))DisplayNotSet;
            }
        }
    }
    else if (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE < VIRTUAL)
    {
        if (screen320)
        {
            DrawRectangle = DrawRectangle320;
            DrawBitmap = DrawBitmap320;
            DrawBuffer = DrawBuffer320;
            ReadBuffer = ReadBuffer320;
        }
        else
        {
            DrawRectangle = DrawRectangleSSD1963;
            DrawBitmap = DrawBitmapSSD1963;
            DrawBuffer = DrawBufferSSD1963;
            ReadBuffer = ReadBufferSSD1963;
            if (SSD16TYPE || Option.DISPLAY_TYPE == IPS_4_16)
            {
                DrawBLITBuffer = DrawBLITBufferSSD1963;
                ReadBLITBuffer = ReadBLITBufferSSD1963;
            }
            else
            {
                DrawBLITBuffer = DrawBufferSSD1963;
                ReadBLITBuffer = ReadBufferSSD1963;
            }
        }
        DrawPixel = DrawPixelNormal;
        if (!(Option.DISPLAY_TYPE == ILI9341_8 || Option.DISPLAY_TYPE == ILI9341_16 || Option.DISPLAY_TYPE == IPS_4_16))
            ScrollLCD = ScrollSSD1963;
        else
            ScrollLCD = ScrollLCDSPI;
#if PICOMITERP2350
    }
    else if (Option.DISPLAY_TYPE >= VGA222 && Option.DISPLAY_TYPE < NEXTGEN)
    {
        DrawRectangle = DrawRectangle222;
        DrawBitmap = DrawBitmap222;
        DrawBuffer = DrawBuffer222;
        ReadBuffer = ReadBuffer222;
        DrawBLITBuffer = DrawBuffer222;
        ReadBLITBuffer = ReadBuffer222;
        ScrollLCD = ScrollLCD222;
        DrawPixel = DrawPixel222;
    }
    else if (Option.DISPLAY_TYPE > NEXTGEN)
    {
        DrawRectangle = DrawRectangleMEM332;
        DrawBitmap = DrawBitmapMEM332;
        DrawBuffer = DrawBufferMEM332;
        ReadBuffer = ReadBufferMEM332;
        DrawBLITBuffer = DrawBlitBufferMEM332;
        ReadBLITBuffer = ReadBlitBufferMEM332;
        ScrollLCD = ScrollLCDMEM332;
        DrawPixel = DrawPixelMEM332;
#endif
    }
    WriteBuf = NULL;
}
void setframebuffer(void)
{
    if (!framebuffer_display())
        return;
    DrawRectangle = DrawRectangle16;
    DrawBitmap = DrawBitmap16;
    ScrollLCD = ScrollLCD16;
    DrawBuffer = DrawBuffer16;
    ReadBLITBuffer = ReadBuffer16;
    DrawBLITBuffer = DrawBuffer16;
    ReadBuffer = ReadBuffer16;
    DrawBufferFast = DrawBuffer16Fast;
    ReadBufferFast = ReadBuffer16Fast;
    DrawPixel = DrawPixel16;
}
void closeframebuffer(char layer)
{
#ifdef GUICONTROLS
    /* About to flip WriteBuf and possibly free framebuffer memory.
       Restore cursor pixels to the current WriteBuf first. */
    CursorHide();
#endif
#ifdef PICOMITE
    if (mergerunning)
    {
        multicore_fifo_push_blocking(0xFF);
        busy_wait_ms(mergetimer + 200);
        if (mergerunning)
        {
            SoftReset(SOFT_RESET);
        }
    }
#endif
    if (FrameBuf)
        FreeMemory(FrameBuf);
    if (LayerBuf)
        FreeMemory(LayerBuf);
    if (FrameBuf || LayerBuf)
        restorepanel();
    FrameBuf = NULL;
    WriteBuf = NULL;
}
#ifdef USE_THREADS
/* A thread switch: the next thread's FRAMEBUFFER WRITE target, set as FRAMEBUFFER WRITE N, F or L sets it (Thread.c,
   ScreenLoad, only when it differs from the running one's). While FRAMEBUFFER MERGE ,R has the panel, a thread that
   draws on N draws in F, as MERGE ,R makes the thread that starts it do. */
void ThreadWriteTarget(unsigned char *buf)
{
#ifdef GUICONTROLS
    CursorHide();
#endif
#ifdef PICOMITE
    if (mergerunning && (buf == NULL || (buf != FrameBuf && buf != LayerBuf)))
        buf = FrameBuf;
#endif
    if (buf != NULL && (buf == FrameBuf || buf == LayerBuf))
    {
        WriteBuf = buf;
        setframebuffer();
    }
    else
        restorepanel();
}
// FRAMEBUFFER CLOSE: not a buffer another thread writes to (Thread.c)
static void CloseInUse(unsigned char *buf)
{
    int n;
    if (ThreadCount && (n = ThreadPageInUse(buf)) >= 0)
        error("Framebuffer in use by thread %", n);
}
#else
#define CloseInUse(buf)
#endif
#include <stdint.h>
#include <string.h>

#include <stdint.h>

#include <stdint.h>

#include <stdint.h>

// External globals
extern uint8_t *ScreenBuffer; // RGB222 framebuffer
extern short HRes, VRes;      // screen resolution

// 4-bit RGB121 → 6-bit RGB222 lookup table
static uint8_t rgb121_to_rgb222_lut[16];
static int lut_initialized = 0;

static inline uint32_t pack5(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 6) |
           ((uint32_t)p[2] << 12) |
           ((uint32_t)p[3] << 18) |
           ((uint32_t)p[4] << 24);
}

// Read-modify-write helper for arbitrary X
static inline void store_pixel_rmw(uint32_t *dst_line, int x, uint8_t pix6)
{
    int word = x / 5;
    int bit = (x % 5) * 6;
    uint32_t mask = (uint32_t)0x3F << bit;
    uint32_t val = ((uint32_t)pix6 << bit);
    dst_line[word] = (dst_line[word] & ~mask) | (val & mask);
}

void copy_rgb121_to_rgb222(uint8_t *s, int xstart, int xend, int ystart, int yend, int odd)
{
    // Initialize lookup table once
    if (!lut_initialized)
    {
        for (int i = 0; i < 16; ++i)
        {
            uint32_t r = ((i >> 3) & 0x1) * 3; // 1-bit → 2-bit
            uint32_t g = ((i >> 1) & 0x3);     // 2-bit unchanged
            uint32_t b = ((i >> 0) & 0x1) * 3; // 1-bit → 2-bit
            rgb121_to_rgb222_lut[i] = (uint8_t)((r << 4) | (g << 2) | b);
        }
        lut_initialized = 1;
    }

    // Clamp bounds
    if (xstart < 0)
        xstart = 0;
    if (ystart < 0)
        ystart = 0;
    if (xend >= (int)HRes)
        xend = HRes - 1;
    if (yend >= (int)VRes)
        yend = VRes - 1;
    if (xstart > xend || ystart > yend)
        return;

    // --- FAST PATH: full-frame copy, aligned, odd==0 ---
    if (xstart == 0 && ystart == 0 && xend == HRes - 1 && yend == VRes - 1 && odd == 0)
    {
        uint32_t *src = (uint32_t *)s;
        uint32_t *dst = (uint32_t *)(void *)ScreenBuffer;

        int total_pixels = (int)HRes * (int)VRes;
        int blocks = total_pixels / 40;

        for (int blk = 0; blk < blocks; blk++)
        {
            uint32_t sv[5];
            for (int i = 0; i < 5; i++)
                sv[i] = *src++;

            uint8_t p[40];
            int k = 0;
            for (int i = 0; i < 5; i++)
            {
                uint32_t v = sv[i];
                for (int n = 0; n < 8; n++, v >>= 4)
                    p[k++] = rgb121_to_rgb222_lut[v & 0xF];
            }

            for (int i = 0; i < 8; i++)
                *dst++ = pack5(&p[i * 5]);
        }

        // Handle leftovers if total pixels not multiple of 40
        int leftover = total_pixels % 40;
        if (leftover)
        {
            uint8_t *srcb = s + (blocks * 20); // each 40 pixels = 20 bytes (40 nibbles)
            int nibstate = 0;
            for (int i = 0; i < leftover; i++)
            {
                uint8_t nib;
                if (nibstate == 0)
                {
                    nib = (*srcb & 0x0F);
                    nibstate = 1;
                }
                else
                {
                    nib = (*srcb >> 4);
                    srcb++;
                    nibstate = 0;
                }
                uint8_t pix6 = rgb121_to_rgb222_lut[nib];
                int pix_index = (blocks * 40) + i;
                int y = pix_index / HRes;
                int x = pix_index % HRes;
                uint32_t *dst_line = (uint32_t *)(void *)(ScreenBuffer + (y * ((HRes + 4) / 5) * 4));
                store_pixel_rmw(dst_line, x, pix6);
            }
        }
        return;
    }

    // --- GENERAL PATH: arbitrary subrectangle and/or odd nibble start ---
    uint8_t *src = s;
    int dst_words_per_line = ((int)HRes + 4) / 5;

    for (int y = ystart; y <= yend; ++y)
    {
        uint32_t *dst_line = (uint32_t *)(void *)(ScreenBuffer + (y * dst_words_per_line * 4));
        int x = xstart;
        while (x <= xend)
        {
            uint8_t pix6buf[5];
            int cnt = 0;

            for (; cnt < 5 && x <= xend; ++cnt, ++x)
            {
                uint8_t nib;
                if (odd == 0)
                {
                    nib = (*src) & 0x0F; // low nibble
                    odd = 1;             // next read high nibble
                }
                else
                {
                    nib = ((*src) >> 4) & 0x0F; // high nibble
                    src++;
                    odd = 0; // next read low nibble
                }
                pix6buf[cnt] = rgb121_to_rgb222_lut[nib];
            }

            if (cnt == 5)
            {
                int word_index = (x - 5) / 5;
                dst_line[word_index] = pack5(pix6buf);
            }
            else
            {
                int startx = x - cnt;
                for (int i = 0; i < cnt; ++i)
                    store_pixel_rmw(dst_line, startx + i, pix6buf[i]);
            }
        }
    }
}
void copyframetoscreen(uint8_t *s, int xstart, int xend, int ystart, int yend, int odd)
{
    if (!framebuffer_display()) // (before any pin is touched: see framebuffer_display. Core 1's merges never get here
        StandardError(1);       // with another display: MERGE and COPY's B refuse them first)
#if !defined(PICOMITEWEB) || defined(PICOMITEPICOCALC) || defined(PICOMITEWEBUSB)
#if PICOMITERP2350
    if (Option.DISPLAY_TYPE >= VGA222 && Option.DISPLAY_TYPE < NEXTGEN)
    {
        copy_rgb121_to_rgb222(s, xstart, xend, ystart, yend, odd);
        return;
    }
#endif
#endif
    unsigned char col[3] = {0};
    uint64_t c;
    if (Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel)
        DefineRegionSPI(xstart, ystart, xend, yend, 1);
    else if (Option.DISPLAY_TYPE == ILI9341_8)
    {
        SetAreaILI9341(xstart, ystart, xend, yend, 1);
    }
    else if (Option.DISPLAY_TYPE == ILI9341_16 || Option.DISPLAY_TYPE == ILI9486_16)
    {
        if (Option.DISPLAY_TYPE == ILI9486_16)
        {
            Write16bitCommand(ILI9341_PIXELFORMAT);
            WriteData16bit(0x55);
        }
        SetAreaILI9341(xstart, ystart, xend, yend, 1);
    }
    else if (Option.DISPLAY_TYPE == IPS_4_16)
    {
        if (LCDAttrib == 1)
            WriteCmdDataIPS_4_16(0x3A00, 1, 0x55);
        if (screen320)
        {
            SetAreaIPS_4_16(xstart + 80, ystart * 2, xend * 2 - xstart + 81, yend * 2 + 1, 1); // setup the area to be filled
        }
        else
        {
            SetAreaIPS_4_16(xstart, ystart, xend, yend, 1); // setup the area to be filled
        }
#if PICOMITERP2350
    }
    else if (Option.DISPLAY_TYPE >= VGA222)
    {
        // nothing to do
#endif
    }
    else
    {
        if (screen320)
        {
            if (Option.DISPLAY_TYPE != SSD1963_4_16)
                SetAreaSSD1963(xstart + 80, ystart * 2, xend * 2 - xstart + 81, yend * 2 + 1); // setup the area to be filled
            else
                SetAreaSSD1963(xstart + 80, ystart + 16, xend + 80, yend + 16);
        }
        else
        {
            SetAreaSSD1963(xstart, ystart, xend, yend); // setup the area to be filled
        }
        WriteComand(CMD_WR_MEMSTART);
    }
    int i;
    int cnt = 2;
    if (Option.DISPLAY_TYPE == ILI9488 || Option.DISPLAY_TYPE == ILI9488P || Option.DISPLAY_TYPE == ILI9481IPS || (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE <= SSD_PANEL_8))
    {
        cnt = 3;
    }
    /* map[] is in the format of the display type it was made for: MODE 400/800 (SSD1963.c) changes the type, so a
       cache made in one mode gave the other mode's copies the wrong colours (RGB332 sent as RGB565: shades of blue) */
#if PICOMITERP2350
    static int mapType = -1;
    if (map[15] == 0 || mapType != Option.DISPLAY_TYPE)
    {
        mapType = Option.DISPLAY_TYPE;
#else
    if (map[15] == 0)
    {
#endif
        for (i = 0; i < 16; i++)
        {
            if (Option.DISPLAY_TYPE == ILI9488 || Option.DISPLAY_TYPE == ILI9488P || Option.DISPLAY_TYPE == ILI9481IPS)
            {
                col[0] = (RGB121map[i] >> 16);
                col[1] = (RGB121map[i] >> 8) & 0xFF;
                col[2] = (RGB121map[i] & 0xFF);
            }
            else if (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE <= SSD_PANEL_8)
            {
                col[2] = (RGB121map[i] >> 16);
                col[1] = (RGB121map[i] >> 8) & 0xFF;
                col[0] = (RGB121map[i] & 0xFF);
#if PICOMITERP2350
            }
            else if (Option.DISPLAY_TYPE > SSD_PANEL_8 && Option.DISPLAY_TYPE < NEXTGEN)
            {
#else
            }
            else if (Option.DISPLAY_TYPE > SSD_PANEL_8)
            {
#endif
                map[i] = ((RGB121map[i] >> 8) & 0xf800) | ((RGB121map[i] >> 5) & 0x07e0) | ((RGB121map[i] >> 3) & 0x001f);
                continue;
#if PICOMITERP2350
            }
            else if (Option.DISPLAY_TYPE >= NEXTGEN)
            {
                map[i] = RGB332(RGB121map[i]);
                continue;
#endif
            }
            else
            {
                col[0] = ((RGB121map[i] >> 16) & 0b11111000) | ((RGB121map[i] >> 13) & 0b00000111);
                col[1] = ((RGB121map[i] >> 5) & 0b11100000) | ((RGB121map[i] >> 3) & 0b00011111);
            }
            if (Option.DISPLAY_TYPE == GC9A01)
            {
                col[0] = ~col[0];
                col[1] = ~col[1];
            }
            map[i] = col[0] | (col[1] << 8) | (col[2] << 16);
        }
    }
    i = (xend - xstart + 1) * (yend - ystart + 1);
    if (Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel)
    {
#if PICOMITERP2350
        if (PinDef[Option.LCD_CLK].mode & SPI0SCK)
        {
#else
        if (PinDef[Option.SYSTEM_CLK].mode & SPI0SCK)
        {
#endif
            if (odd)
            {
                c = map[(*s & 0xF0) >> 4];
                spi_write_fast(spi0, (uint8_t *)&c, cnt);
                s++;
                i--;
            }
            while (i > 0)
            {
                c = map[*s & 0xF];
                spi_write_fast(spi0, (uint8_t *)&c, cnt);
                if (i > 1)
                {
                    c = map[(*s & 0xF0) >> 4];
                    spi_write_fast(spi0, (uint8_t *)&c, cnt);
                }
                s++;
                i -= 2;
            }
        }
        else
        {
            if (odd)
            {
                c = map[(*s & 0xF0) >> 4];
                spi_write_fast(spi1, (uint8_t *)&c, cnt);
                s++;
                i--;
            }
            while (i > 0)
            {
                c = map[*s & 0xF];
                spi_write_fast(spi1, (uint8_t *)&c, cnt);
                if (i > 1)
                {
                    c = map[(*s & 0xF0) >> 4];
                    spi_write_fast(spi1, (uint8_t *)&c, cnt);
                }
                s++;
                i -= 2;
            }
        }
#if PICOMITERP2350
        if (PinDef[Option.LCD_CLK].mode & SPI0SCK)
            spi_finish(spi0);
#else
        if (PinDef[Option.SYSTEM_CLK].mode & SPI0SCK)
            spi_finish(spi0);
#endif
        else
            spi_finish(spi1);
        ClearCS(Option.LCD_CS); // set CS high
#if PICOMITERP2350
    }
    else if (Option.DISPLAY_TYPE >= VGA222 && Option.DISPLAY_TYPE < NEXTGEN)
    {
    }
    else if (Option.DISPLAY_TYPE >= NEXTGEN)
    {
        unsigned char *screen = (unsigned char *)(ScreenBuffer);
        for (int y = ystart; y <= yend; y++)
        {
            // the row as the panel's drawing (mem332_scroll_y) and its copy to the glass (copybuffertoscreen) place it:
            // in RLANDSCAPE the scroll counts the other way, and this took y + ScrollStart (Peter, 9 December 2026)
            int row = (Option.DISPLAY_ORIENTATION == RLANDSCAPE) ? y + (VRes - ScrollStart) : y + ScrollStart;
            if (row >= VRes)
                row -= VRes;
            unsigned char *p = screen + row * HRes;
            for (int x = xstart; x <= xend; x++)
            {
                if (odd)
                {
                    c = map[(*s & 0xF0) >> 4];
                    s++;
                    odd ^= 1;
                }
                else
                {
                    c = map[*s & 0xF];
                    odd ^= 1;
                }
                p[x] = c;
            }
        }
#endif
    }
    else
    {
        if (screen320 && Option.DISPLAY_TYPE != SSD1963_4_16)
        {
            unsigned char *q = buff320;
            HRes = 720;
            VRes = 480;
            uint16_t *pp = (uint16_t *)q;
            if (odd)
            { // only used for a single line
                if (odd)
                {
                    c = map[(*s & 0xF0) >> 4];
                    *pp++ = c;
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)c << SSD1963data);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    s++;
                    i--;
                    int x = 1;
                    while (x <= xend - xstart)
                    {
                        c = map[*s & 0xF];
                        *pp++ = c;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)c << SSD1963data);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                        if (i > 1)
                        {
                            c = map[(*s & 0xF0) >> 4];
                            *pp++ = c;
                            gpio_put(SSD1963_WR_GPPIN, 0);
                            gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)c << SSD1963data);
                            nop;
                            gpio_put(SSD1963_WR_GPPIN, 1);
                            nop;
                            gpio_put(SSD1963_WR_GPPIN, 0);
                            nop;
                            gpio_put(SSD1963_WR_GPPIN, 1);
                        }
                        s++;
                        i -= 2;
                        x += 2;
                    }
                    pp = (uint16_t *)q;
                    for (int x = xstart; x <= xend; x++)
                    {
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)(*pp++) << SSD1963data);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                    }
                }
            }
            else
            {
                for (int y = ystart; y <= yend; y++)
                {
                    pp = (uint16_t *)q;
                    int x = 0;
                    while (x <= xend - xstart)
                    {
                        c = map[*s & 0xF];
                        *pp++ = c;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)c << SSD1963data);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                        if (i > 1)
                        {
                            c = map[(*s & 0xF0) >> 4];
                            *pp++ = c;
                            gpio_put(SSD1963_WR_GPPIN, 0);
                            gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)c << SSD1963data);
                            nop;
                            gpio_put(SSD1963_WR_GPPIN, 1);
                            nop;
                            gpio_put(SSD1963_WR_GPPIN, 0);
                            nop;
                            gpio_put(SSD1963_WR_GPPIN, 1);
                        }
                        s++;
                        i -= 2;
                        x += 2;
                    }
                    pp = (uint16_t *)q;
                    for (int x = xstart; x <= xend; x++)
                    {
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)(*pp++) << SSD1963data);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                    }
                }
            }
            HRes = 320;
            VRes = 240;
        }
        else
        {
            if (Option.DISPLAY_TYPE > SSD_PANEL_8)
            {
                if (odd)
                {
                    c = map[(*s & 0xF0) >> 4];
                    gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)c << SSD1963data);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    s++;
                    i--;
                }
                while (i > 0)
                {
                    c = map[*s & 0xF];
                    gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)c << SSD1963data);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    if (i > 1)
                    {
                        c = map[(*s & 0xF0) >> 4];
                        gpio_put_masked64((uint64_t)0xFFFF << SSD1963data, (uint64_t)c << SSD1963data);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        nop;
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                    }
                    s++;
                    i -= 2;
                }
            }
            else
            {
                if (odd)
                {
                    c = map[(*s & 0xF0) >> 4];
                    gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)((c >> 16) & 0xff) << SSD1963data);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)((c >> 8) & 0xff) << SSD1963data);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    nop;
                    gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)(c & 0xff) << SSD1963data);
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    s++;
                    i--;
                }
                while (i > 0)
                {
                    c = map[*s & 0xF];
                    gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)((c >> 16) & 0xff) << SSD1963data);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)((c >> 8) & 0xff) << SSD1963data);
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    nop;
                    gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)(c & 0xff) << SSD1963data);
                    gpio_put(SSD1963_WR_GPPIN, 0);
                    nop;
                    nop;
                    gpio_put(SSD1963_WR_GPPIN, 1);
                    if (i > 1)
                    {
                        c = map[(*s & 0xF0) >> 4];
                        gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)((c >> 16) & 0xff) << SSD1963data);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        nop;
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                        gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)((c >> 8) & 0xff) << SSD1963data);
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        nop;
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                        nop;
                        gpio_put_masked64((uint64_t)0b11111111 << SSD1963data, (uint64_t)(c & 0xff) << SSD1963data);
                        gpio_put(SSD1963_WR_GPPIN, 0);
                        nop;
                        nop;
                        gpio_put(SSD1963_WR_GPPIN, 1);
                    }
                    s++;
                    i -= 2;
                }
            }
        }
    }
    /* What is written is added to what waits to be sent to a buffered panel (the 1 ms tick's, or REFRESH's), and
       only once it is in the buffer. This set the rectangle to its own, before writing: so a merge's batches left
       only the last one to be sent, a CLS just before was lost, and a tick in the middle of a copy sent it half
       written and forgot the rest (Peter, 9 December 2026). */
    if (xstart < low_x)
        low_x = xstart;
    if (ystart < low_y)
        low_y = ystart;
    if (xend > high_x)
        high_x = xend;
    if (yend > high_y)
        high_y = yend;
}
/* Scanline accumulation buffer for merge()/blitmerge(), sized in BYTES rather
   than in lines.  Both run on core 1 when the merge is done in the background
   (FRAMEBUFFER MERGE ...,B) and core 1's entire stack is 2048 bytes -
   core1stack[] in PicoMite.c.  A buffer of 8 * (HRes / 2) therefore grew with
   the panel width and overflowed that stack on anything wider than about 448
   pixels (480 x 320 needs 1920 bytes of the 2044 available, before the frames
   of merge(), copyframetoscreen() and DefineRegionSPI()).  A fixed byte budget
   makes the stack cost the same at every resolution: 1280 bytes keeps the full
   8-line batch on a 320-wide screen, gives 5 lines at 480 and 3 at 800, and
   still holds a whole scanline up to HRes 2560 - far beyond any panel. */
#define MERGE_BATCH_BYTES 1280

void merge(uint8_t colour)
{
    if (LayerBuf == NULL || FrameBuf == NULL)
        return;
    uint8_t *s = LayerBuf;
    uint8_t *d = FrameBuf;
    int bytes_per_line = HRes / 2;

    // Batch buffer for multiple scanlines - as many as the fixed budget holds.
    // Word-aligned so merge_scanline can take its word-wide path.
    uint8_t BatchBuf[MERGE_BATCH_BYTES] __attribute__((aligned(4)));
    int batch_lines = MERGE_BATCH_BYTES / bytes_per_line;
    if (batch_lines < 1)
        batch_lines = 1;

#if defined(PICOMITE) || defined(PICOMITEMIN)
    bool core0 = get_core_num() == 0; // (core 1's UpdateCore has the mutex already: PicoMite.c)
    if (core0)
        mutex_enter_blocking(&frameBufferMutex);
#endif

    if (Option.DISPLAY_TYPE == ILI9341 || Option.DISPLAY_TYPE == ST7796SP ||
        Option.DISPLAY_TYPE == ST7796S || Option.DISPLAY_TYPE == ST7789B ||
        Option.DISPLAY_TYPE == ILI9488 || Option.DISPLAY_TYPE == ILI9488P)
    {
        while (GetLineILI9341() != 0)
        {
        }
    }

    // Process in batches
    for (int y = 0; y < VRes; y += batch_lines)
    {
        int batch_size = (y + batch_lines > VRes) ? (VRes - y) : batch_lines;

        // Process batch of scanlines
        for (int i = 0; i < batch_size; i++)
        {
            int curr_y = y + i;
            uint8_t *dst_line = BatchBuf + i * bytes_per_line;
            uint8_t *src_line = s + curr_y * bytes_per_line;
            uint8_t *frame_line = d + curr_y * bytes_per_line;

            // Merge the layer over the framebuffer line straight into the batch buffer
            merge_scanline(dst_line, frame_line, src_line, bytes_per_line, colour);
        }

        // Send entire batch to screen in one call
        int y_start = y;
        int y_end = y + batch_size - 1;
        copyframetoscreen(BatchBuf, 0, HRes - 1, y_start, y_end, 0);
#ifdef PICOMITE
        if (FlashHold) // (only core 1 sees it set: core 0 is writing the flash, or waiting to)
            Core1Enter();
#endif
    }

#if defined(PICOMITE) || defined(PICOMITEMIN)
    if (core0)
        mutex_exit(&frameBufferMutex);
    mergedone = true;
    __dmb();
    low_x = 0;
    low_y = 0;
    high_x = HRes - 1;
    high_y = VRes - 1;
#endif
}

void blitmerge(int x0, int y0, int w, int h, uint8_t colour)
{
    if (LayerBuf == NULL || FrameBuf == NULL)
        return;

    uint8_t *s = LayerBuf;
    uint8_t *d = FrameBuf;
    int bytes_per_line = HRes / 2;
    int x0_bytes = x0 / 2;
    int w_bytes = (x0 + w - 1) / 2 - x0_bytes + 1; // every byte the region touches (an odd x or width: half a byte)

    // Batch buffer for multiple scanlines - as many as the fixed budget holds
    uint8_t BatchBuf[MERGE_BATCH_BYTES];
    int batch_lines = MERGE_BATCH_BYTES / bytes_per_line;
    if (batch_lines < 1)
        batch_lines = 1;

#ifdef PICOMITE
    bool core0 = get_core_num() == 0; // (as in merge)
    if (core0)
        mutex_enter_blocking(&frameBufferMutex);
#endif

    if (Option.DISPLAY_TYPE == ILI9341 || Option.DISPLAY_TYPE == ST7796SP ||
        Option.DISPLAY_TYPE == ST7796S || Option.DISPLAY_TYPE == ST7789B ||
        Option.DISPLAY_TYPE == ILI9488 || Option.DISPLAY_TYPE == ILI9488P)
    {
        while (GetLineILI9341() != 0)
        {
        }
    }

    int y_end = (y0 + h > VRes) ? VRes : (y0 + h);

    // Process in batches
    for (int y = y0; y < y_end; y += batch_lines)
    {
        int batch_size = (y + batch_lines > y_end) ? (y_end - y) : batch_lines;

        // Process batch of scanlines
        for (int i = 0; i < batch_size; i++)
        {
            int curr_y = y + i;
            uint8_t *dst_line = BatchBuf + i * bytes_per_line;
            uint8_t *src_line = s + curr_y * bytes_per_line;
            uint8_t *frame_line = d + curr_y * bytes_per_line;

            // Copy entire framebuffer line to batch buffer
            memcpy(dst_line, frame_line, bytes_per_line);

            // Merge only the specified region
            merge_scanline(dst_line + x0_bytes, dst_line + x0_bytes, src_line + x0_bytes, w_bytes, colour);
        }

        // Send the batch a line at a time: copyframetoscreen takes its pixels as one run, and a region narrower than
        // the screen is not one run in the batch, whose lines are whole; an odd x starts on a byte's high nibble.
        // (The batch's lines sent as one region gave every line after the first from the wrong place: Peter,
        // 9 December 2026.)
        for (int i = 0; i < batch_size; i++)
            copyframetoscreen(&BatchBuf[i * bytes_per_line + x0_bytes], x0, x0 + w - 1, y + i, y + i, x0 & 1);
#ifdef PICOMITE
        if (FlashHold) // (as in merge)
            Core1Enter();
#endif
    }

#ifdef PICOMITE
    if (core0)
        mutex_exit(&frameBufferMutex);
    mergedone = true;
    __dmb();
#endif
}
/*  @endcond */
void cmd_framebuffer(void)
{
    unsigned char *p = NULL;
    if ((p = checkstring(cmdline, (unsigned char *)"CREATE")))
    {
        if (FrameBuf == NULL)
        {
            framebuffer_check();
            FrameBuf = GetMemory(HRes * VRes / 2);
        }
        else
            error("Framebuffer already exists");
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"WRITE")))
    {
#ifdef GUICONTROLS
        /* Hide the cursor before WriteBuf flips. If the cursor's save
           buffer references the old buffer, restoring later would
           leak old pixels onto the new buffer. */
        CursorHide();
#endif
        if (BufferLetter(p, "N"))
        {
#ifdef PICOMITE
            if (mergerunning)
                error("Display in use for merged operation");
#endif
            restorepanel();
            return;
        }
        else if (BufferLetter(p, "L"))
        {
            if (!LayerBuf)
                error("Layer buffer not created");
            WriteBuf = LayerBuf;
            setframebuffer();
            return;
        }
        else if (BufferLetter(p, "F"))
        {
            if (!FrameBuf)
                StandardError(38);
            WriteBuf = FrameBuf;
            setframebuffer();
            return;
        }
        {
            getcsargs(&p, 1);
            if (argc != 1)
                SyntaxError();
            ;
            char *q = (char *)getCstring(argv[0]);
            if (strcasecmp(q, "N") == 0)
            {
#ifdef PICOMITE
                if (mergerunning)
                    error("Display in use for merged operation");
#endif
                restorepanel();
            }
            else if (strcasecmp(q, "L") == 0)
            {
                if (!LayerBuf)
                    error("Layer buffer not created");
                WriteBuf = LayerBuf;
                setframebuffer();
            }
            else if (strcasecmp(q, "F") == 0)
            {
                if (!FrameBuf)
                    StandardError(38);
                WriteBuf = FrameBuf;
                setframebuffer();
            }
            else
                SyntaxError();
            ;
        }
#ifndef PICOMITEVGA
#ifdef PICOMITE
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"SYNC")))
    { // merge the layer onto the physical display
        uint64_t time = time_us_64() + 100000;
        mergedone = false;
        while (mergedone == false && time_us_64() < time)
        {
            CheckAbort();
        }
#endif
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"MERGE")))
    { // merge the layer onto the physical display
        if (!LayerBuf)
            error("Layer not created");
        if (!FrameBuf)
            error("Framebuffer not created");
        uint8_t colour = 0;
        getcsargs(&p, 5);
        if (argc >= 1 && *argv[0])
        {
            colour = getint(argv[0], 0, 15);
        }
#ifdef PICOMITE
        uint8_t background = 0;
        if (argc >= 3 && *argv[2])
        {
            if (checkstring(argv[2], (unsigned char *)"B"))
                background = 1;
            else if (checkstring(argv[2], (unsigned char *)"R"))
                background = 2;
            else if (checkstring(argv[2], (unsigned char *)"A"))
                background = 3;
            else
                SyntaxError();
            ;
        }
#if defined(rp2350)
        if (Option.DISPLAY_TYPE >= VGA222 && Option.DISPLAY_TYPE < NEXTGEN)
            background = 0;
        if (background == 1)
        {
            if (!(((Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel) || Option.DISPLAY_TYPE >= VGA222 || (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE < VIRTUAL))))
                StandardError(1);
            ;
#else
        if (background == 1)
        {
            if (!(((Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel) || (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE < VIRTUAL))))
                StandardError(1);
            ;
#endif
            if (diskchecktimer < 200 && SPIatRisk)
                diskchecktimer = 200;
            multicore_fifo_push_blocking(2);
            multicore_fifo_push_blocking((uint32_t)colour);
        }
        else if (background == 2)
        {
            mergetimer = 0;
            if (argc == 5)
                mergetimer = getint(argv[4], 0, 60 * 10 * 1000);
            if (!(((Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel) || (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE < VIRTUAL))))
                StandardError(1);
            ;
            if (WriteBuf == NULL)
                WriteBuf = FrameBuf;
            setframebuffer();
            multicore_fifo_push_blocking(3);
            multicore_fifo_push_blocking((uint32_t)colour);
            multicore_fifo_push_blocking((uint32_t)mergetimer * 1000);
        }
        else if (background == 3)
        {
            if (mergerunning)
            {
                multicore_fifo_push_blocking(0xFF);
                busy_wait_ms(mergetimer + 200);
                if (mergerunning)
                {
                    SoftReset(SOFT_RESET);
                }
            }
        }
        else
#endif
            merge(colour);

#endif
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"LAYER")))
    {
        if (LayerBuf == NULL)
        {
            framebuffer_check();
            LayerBuf = GetMemory(HRes * VRes / 2);
        }
        else
            error("Layer already exists");
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"WAIT")))
    {
        FrameWait();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"CLOSE")))
    {
        if (checkstring(p, (unsigned char *)"F"))
        {
            CloseInUse(FrameBuf);
#ifdef PICOMITE
            if (mergerunning)
            {
                multicore_fifo_push_blocking(0xFF);
                busy_wait_ms(mergetimer + 200);
                if (mergerunning)
                {
                    SoftReset(SOFT_RESET);
                }
            }
#endif
            if (WriteBuf != LayerBuf)
                restorepanel();
            if (FrameBuf)
                FreeMemory(FrameBuf);
            FrameBuf = NULL;
        }
        else if (checkstring(p, (unsigned char *)"L"))
        {
            CloseInUse(LayerBuf);
#ifdef PICOMITE
            if (mergerunning)
            {
                multicore_fifo_push_blocking(0xFF);
                busy_wait_ms(mergetimer + 200);
                if (mergerunning)
                {
                    SoftReset(SOFT_RESET);
                }
            }
#endif
            if (WriteBuf != FrameBuf)
                restorepanel();
            if (LayerBuf)
                FreeMemory(LayerBuf);
            LayerBuf = NULL;
        }
        else
        {
            CloseInUse(FrameBuf);
            CloseInUse(LayerBuf);
            closeframebuffer('A');
        }
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"COPY")))
    {
#ifdef PICOMITE
        int complex = 0, background = 0;
        unsigned char *buff = WriteBuf;
        getcsargs(&p, 5);
        if (!(argc == 3 || argc == 5))
            SyntaxError();
        ;
        if (argc == 5)
        {
            if (checkstring(argv[4], (unsigned char *)"B"))
                background = 1;
            else
                SyntaxError();
            ;
        }
#else
        int complex = 0;
        unsigned char *buff = WriteBuf;
        getcsargs(&p, 3);
        if (!(argc == 3))
            SyntaxError();
        ;
#endif
        uint8_t *s = NULL, *d = NULL;
        if (checkstring(argv[0], (unsigned char *)"N"))
        {
            complex = 1;
            if ((void *)ReadBuffer == (void *)DisplayNotSet)
                StandardError(11);
        }
        else if (checkstring(argv[0], (unsigned char *)"L"))
            s = LayerBuf;
        else if (checkstring(argv[0], (unsigned char *)"F"))
            s = FrameBuf;
        else
            SyntaxError();
        ;
        if (checkstring(argv[2], (unsigned char *)"N"))
        {
            complex = 2;
        }
        else if (checkstring(argv[2], (unsigned char *)"L"))
            d = LayerBuf;
        else if (checkstring(argv[2], (unsigned char *)"F"))
            d = FrameBuf;
        else
            SyntaxError();
        ;

        if (complex != 1)
        {
            if (s == NULL)
                error("Source buffer not created");
        }
        if (complex != 2)
        {
            if (d == NULL)
                error("Destination buffer not created");
        }

        if (d != s)
        {
            if (!complex)
                memcpy(d, s, HRes * VRes / 2);
            else
            {
                if (complex == 1)
                { // copying from the real display
                    char *LCDBuffer = GetTempMainMemory(HRes * 3);
                    WriteBuf = d;
                    for (int y = 0; y < VRes; y++)
                    {
                        restorepanel();
                        ReadBuffer(0, y, HRes - 1, y, (unsigned char *)LCDBuffer);
                        WriteBuf = d;
                        setframebuffer();
                        DrawBuffer(0, y, HRes - 1, y, (unsigned char *)LCDBuffer);
                    }
                    // Always restore panel callbacks after temporarily switching
                    // to framebuffer primitives inside the loop.
                    restorepanel();
                }
                else
                { // copying to the real display
#ifdef PICOMITE
                    if (background)
                    {
#ifdef rp2350
                        if (!(((Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel) || Option.DISPLAY_TYPE >= NEXTGEN || (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE < VIRTUAL))))
                            StandardError(1);
                        ;
#else
                        if (!(((Option.DISPLAY_TYPE > I2C_PANEL && Option.DISPLAY_TYPE < BufferedPanel) || (Option.DISPLAY_TYPE >= SSDPANEL && Option.DISPLAY_TYPE < VIRTUAL))))
                            StandardError(1);
                        ;
#endif
                        if (diskchecktimer < 100 && SPIatRisk)
                            diskchecktimer = 100;
                        multicore_fifo_push_blocking(1);
                        multicore_fifo_push_blocking((uint32_t)s);
                    }
                    else
                    {
#endif
                        copyframetoscreen(s, 0, HRes - 1, 0, VRes - 1, 0);
#ifdef PICOMITE
                    }
#endif
                }
            }
        }
        WriteBuf = buff;
    }
    else
        SyntaxError();
    ;
}
#endif

/*
 * @cond
 * The following section will be excluded from the documentation.
 */

#ifdef PICOMITEVGA
/* Release one framebuffer/layer allocation, but ONLY if it came from the
   MMBasic heap. Buffers small enough to fit are placed INSIDE the static
   framebuffer pool (DisplayBuf + N * ScreenSize) by CREATE / CREATE 2 /
   LAYER / LAYER TOP; those must never reach FreeMemory. Testing the pointer
   against the pool is allocation-agnostic, so the close path can no longer
   drift out of step with the per-mode allocation conditions — it had, and
   the mode 5 layer and the mode 2 / mode 5 top layer were never freed at
   all. DisplayBuf is always FRAMEBUFFER, so the pool test also covers the
   "not allocated" case. */
static void freeframebuffer(unsigned char *p)
{
    if (p < FRAMEBUFFER || p >= FRAMEBUFFER + framebuffersize)
        FreeMemory((void *)p);
}
#ifdef rp2350
/* The pool slot framebuffer 2 and the layer share, whichever is created first, or NULL when the pool has no room for
   it. It is slot 1, except in MODE 1 at the HDMI resolutions with RGB332 tiles: settiles() keeps the tile colours at
   the start of slot 1 there, so it is slot 3, the top layer's, which MODE 1 refuses. Slot 3 fits only where the pool
   holds four MODE 1 screens: 800x600, 848x480 and 800x480 on the full HDMI builds. */
static unsigned char *shared_slot(void)
{
#ifdef HDMI
    if (DISPLAY_TYPE == SCREENMODE1 && !FullColour)
        return 4 * ScreenSize <= framebuffersize ? DisplayBuf + 3 * ScreenSize : NULL;
#endif
    return ScreenSize < framebuffersize / 2 ? DisplayBuf + ScreenSize : NULL;
}
#endif

#ifdef USE_THREADS
/* A thread switch: the next thread's FRAMEBUFFER WRITE target, as FRAMEBUFFER WRITE sets it (Thread.c, ScreenLoad,
   only when it differs from the running one's). */
void ThreadWriteTarget(unsigned char *buf)
{
    CursorHide();
    WriteBuf = buf;
}
// FRAMEBUFFER CLOSE: not a buffer another thread writes to (Thread.c)
static void CloseInUse(unsigned char *buf)
{
    int n;
    if (ThreadCount && buf != DisplayBuf && (n = ThreadPageInUse(buf)) >= 0)
        error("Framebuffer in use by thread %", n);
}
#else
#define CloseInUse(buf)
#endif
void closeframebuffer(char layer)
{
#ifdef PICOMITEVGA
    /* About to flip WriteBuf and possibly free framebuffer memory.
       Restore cursor pixels to the current WriteBuf first. */
    CursorHide();
#endif
    if (layer == 'A')
        WriteBuf = DisplayBuf;
    if (FrameBuf != DisplayBuf && (layer == 'A' || layer == 'F'))
    {
        if (WriteBuf == FrameBuf)
            WriteBuf = DisplayBuf;
        freeframebuffer(FrameBuf);
        FrameBuf = DisplayBuf;
    }
    if (LayerBuf != DisplayBuf && (layer == 'A' || layer == 'L'))
    {
        if (WriteBuf == LayerBuf)
            WriteBuf = DisplayBuf;
        freeframebuffer(LayerBuf);
        LayerBuf = DisplayBuf;
        transparent = 0;
    }
    if (SecondFrame != DisplayBuf && (layer == 'A' || layer == '2'))
    {
        if (WriteBuf == SecondFrame)
            WriteBuf = DisplayBuf;
        freeframebuffer(SecondFrame);
        SecondFrame = DisplayBuf;
    }
    if (SecondLayer != DisplayBuf && (layer == 'A' || layer == 'T'))
    {
        /* Was testing WriteBuf against LayerBuf, so closing the top layer
           while writing to it left WriteBuf pointing at freed memory. */
        if (WriteBuf == SecondLayer)
            WriteBuf = DisplayBuf;
        freeframebuffer(SecondLayer);
        SecondLayer = DisplayBuf;
        transparents = 0;
    }
    /* Only a full close resets everything. This used to run unconditionally,
       so FRAMEBUFFER CLOSE F/L/T/2 silently dropped the pointers to the
       buffers it had NOT closed — leaking them and making them vanish from
       the display. Each block above now restores its own pointer. */
    if (layer == 'A')
    {
        WriteBuf = (unsigned char *)FRAMEBUFFER;
        DisplayBuf = (unsigned char *)FRAMEBUFFER;
        LayerBuf = (unsigned char *)FRAMEBUFFER;
        FrameBuf = (unsigned char *)FRAMEBUFFER;
        SecondLayer = (unsigned char *)FRAMEBUFFER;
        SecondFrame = (unsigned char *)FRAMEBUFFER;
        transparent = 0;
    }
}
/*  @endcond */

void cmd_warp(unsigned char *p, int vertical); // FRAMEBUFFER WARPH and WARPV (Warp.c)
void cmd_span(unsigned char *p);               // FRAMEBUFFER SPAN (Warp.c)
void cmd_affine(unsigned char *p);             // FRAMEBUFFER AFFINE (Warp.c)

void cmd_framebuffer(void)
{
    /*
    RP2040 supports just modes 1 and 2. RP2350 supports modes 1-5.

    Every mode can have a framebuffer (CREATE) and a layer buffer
    (LAYER); only modes 2 and 5 composite the layer over the main
    display automatically — in other modes the layer is just another
    offscreen surface to BLIT from. For VGA/HDMI all buffers have the
    same resolution as the main display (unlike SPI TFT panels).

    Memory: each build statically allocates a framebuffer pool sized
    for its display layout (see Memory.c — typically the largest
    framebuffer plus, for VGA/HDMI mode 1, the tile-colour arrays).
    cmd_framebuffer's allocator tries to place extra buffers inside
    that pool when the per-mode ScreenSize × N fits within
    framebuffersize, otherwise it falls back to GetMemory() which
    pulls from the MMBasic heap. The exact resolution / pool budget
    is build-specific; resolution-specific tables that used to live
    here got stale and were removed — read the Memory.c declarations
    of AllMemory[] and framebuffersize for the current build's
    layout.

    On RP2350 builds with PSRAM enabled, GetMemory() may return a
    pointer into external PSRAM; the LAYER / LAYER TOP commands
    explicitly reject that for modes that need tightly-coupled RAM
    bandwidth (SCREENMODE3, SCREENMODE5, and the post-allocation
    check below).
    */
    unsigned char *p;
#ifdef rp2350
    if ((p = checkstring(cmdline, (unsigned char *)"CREATE 2")))
    {
        int colour = 0;
        if (SecondFrame == DisplayBuf)
        {
            getcsargs(&p, 1);
            switch (DISPLAY_TYPE)
            {
            /* Framebuffer 2 and the layer share a pool slot
               (shared_slot()): MERGE is the alternative to a live layer, so
               whichever is created first takes the slot and the other one
               falls back to the heap. A layer that then lands in PSRAM is
               refused by LAYER's own check below. */
            case SCREENMODE2:
            case SCREENMODE1:
#ifdef HDMI
            case SCREENMODE5:
#endif
                if (shared_slot() && LayerBuf != shared_slot())
                    SecondFrame = shared_slot();
                else
                    SecondFrame = GetMemory(ScreenSize);
                break;
#ifdef rp2350
            case SCREENMODE3:
                SecondFrame = GetMemory(ScreenSize);
                break;
#ifdef HDMI
            case SCREENMODE4:
                SecondFrame = GetMemory(ScreenSize);
                break;
#endif
#endif
            }
        }
        else
            error("Framebuffer 2 already exists");
        memset((void *)SecondFrame, colour, ScreenSize);
    }
    else
#endif
        if ((p = checkstring(cmdline, (unsigned char *)"CREATE")))
    {
        if (FrameBuf == DisplayBuf)
        {
            switch (DISPLAY_TYPE)
            {
            case SCREENMODE1:
            case SCREENMODE2:
#ifdef rp2350
                if (ScreenSize < framebuffersize / 3)
                    FrameBuf = DisplayBuf + 2 * ScreenSize;
                else
                    FrameBuf = GetMemory(ScreenSize);
#else
                FrameBuf = GetMemory(ScreenSize);
#endif
                break;
#ifdef rp2350
            case SCREENMODE3:
                FrameBuf = GetMemory(ScreenSize);
                break;
#ifdef HDMI
            case SCREENMODE4:
            case SCREENMODE5:
                FrameBuf = GetMemory(ScreenSize);
                break;
#endif
#endif
            }
        }
        else
            error("Framebuffer already exists");
        memset((void *)FrameBuf, 0, ScreenSize);

#ifdef rp2350
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"LAYER TOP")))
    {
        int colour = 0;
        if (SecondLayer == DisplayBuf)
        {
            getcsargs(&p, 1);
            switch (DISPLAY_TYPE)
            {
            case SCREENMODE2:
                if (argc == 1)
                    transparents = getint(argv[0], 0, 15);
                colour = transparents | (transparents << 4);
                if (ScreenSize < framebuffersize / 4)
                    SecondLayer = DisplayBuf + 3 * ScreenSize;
                else
                    SecondLayer = GetMemory(ScreenSize);
                break;
            case SCREENMODE1:
                StandardError(40); // no MODE 1 scanout shows a top layer
            case SCREENMODE3:
                if (argc == 1)
                    transparents = getint(argv[0], 0, 15);
                /* A layer is read at pixel rate, so it must be in SRAM.
                   GetSystemMemory takes the SRAM heap without GetMemory's
                   rule that sends any block over half the heap to PSRAM,
                   and goes to PSRAM only when the SRAM heap is really full:
                   that is the one case the check below refuses. */
                SecondLayer = GetSystemMemory(ScreenSize);
                if (SecondLayer >= (uint8_t *)PSRAMbase && SecondLayer < (uint8_t *)(PSRAMbase + 1024 * 1024 * 16))
                {
                    FreeMemory((void *)SecondLayer);
                    SecondLayer = DisplayBuf;
                    error("Not enough RAM for the second layer (% bytes)", ScreenSize);
                }
                colour = transparents | (transparents << 4);
                break;
#ifdef HDMI
            case SCREENMODE4:
                SecondLayer = GetMemory(ScreenSize);
                break;
            case SCREENMODE5:
                if (argc == 1) // (before the memory is taken: an error left a layer that was never cleared)
                    transparents = getint(argv[0], 0, 255);
                SecondLayer = GetSystemMemory(ScreenSize); // SRAM, as for MODE 3 above
                if (SecondLayer >= (uint8_t *)PSRAMbase && SecondLayer < (uint8_t *)(PSRAMbase + 1024 * 1024 * 16))
                {
                    FreeMemory((void *)SecondLayer);
                    SecondLayer = DisplayBuf;
                    error("Not enough RAM for the second layer (% bytes)", ScreenSize);
                }
                colour = transparents;
                break;
#endif
            }
        }
        else
            error("Framebuffer already exists");
        memset((void *)SecondLayer, colour, ScreenSize);
#endif
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"LAYER")))
    {
        int colour = 0;
        if (LayerBuf == DisplayBuf)
        {
            getcsargs(&p, 1);
            switch (DISPLAY_TYPE)
            {
            case SCREENMODE2:
                if (argc == 1)
                    transparent = getint(argv[0], 0, 15);
                colour = transparent | (transparent << 4);
            case SCREENMODE1:
#ifdef rp2350
                /* The layer must be in SRAM (the check after this switch):
                   GetSystemMemory takes the SRAM heap without GetMemory's
                   rule that sends any block over half the heap to PSRAM,
                   and goes to PSRAM only when the SRAM heap is really full. */
                if (shared_slot() && SecondFrame != shared_slot())
                    LayerBuf = shared_slot();
                else
                    LayerBuf = GetSystemMemory(ScreenSize);
#else
                LayerBuf = GetMemory(ScreenSize);
#endif
                break;
#ifdef rp2350
            case SCREENMODE3:
                if (argc == 1)
                    transparent = getint(argv[0], 0, 15);
                LayerBuf = GetSystemMemory(ScreenSize);
                colour = transparent | (transparent << 4);
                break;
#ifdef HDMI
            case SCREENMODE4:
                RGBtransparent = argc == 1 ? RGB555(getColour((char *)argv[0], 0)) : 0; // (before the memory, as above)
                LayerBuf = GetSystemMemory(ScreenSize);
                break;
            case SCREENMODE5:
                if (argc == 1)
                    transparent = getint(argv[0], 0, 255);
                if (shared_slot() && SecondFrame != shared_slot())
                    LayerBuf = shared_slot();
                else
                    LayerBuf = GetSystemMemory(ScreenSize);
                colour = transparent;
                break;
#endif
#endif
            }
#ifdef rp2350
            if (LayerBuf >= (uint8_t *)PSRAMbase && LayerBuf < (uint8_t *)(PSRAMbase + 1024 * 1024 * 16))
            { // only when the SRAM heap could not hold it (see SCREENMODE1 above)
                FreeMemory((void *)LayerBuf);
                LayerBuf = DisplayBuf;
                error("Not enough RAM for the layer (% bytes)", ScreenSize);
            }
#endif
        }
        else
            error("Framebuffer already exists");
        if (DISPLAY_TYPE != SCREENMODE4)
            memset((void *)LayerBuf, colour, ScreenSize);
        else
        {
            uint16_t *p = (uint16_t *)LayerBuf;
            for (int i = 0; i < HRes * VRes; i++)
                *p++ = RGBtransparent;
        }
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"CLOSE")))
    {
        if (checkstring(p, (unsigned char *)"F"))
        {
            CloseInUse(FrameBuf);
            closeframebuffer('F');
        }
        else if (checkstring(p, (unsigned char *)"L"))
        {
            /* 'L' is the layer buffer and 'T' the top layer - these two were
               transposed, so each freed the other's allocation. */
            CloseInUse(LayerBuf);
            closeframebuffer('L');
#ifdef rp2350
        }
        else if (checkstring(p, (unsigned char *)"T"))
        {
            CloseInUse(SecondLayer);
            closeframebuffer('T');
        }
        else if (checkstring(p, (unsigned char *)"2"))
        {
            CloseInUse(SecondFrame);
            closeframebuffer('2');
#endif
        }
        else
        {
            CloseInUse(FrameBuf);
            CloseInUse(LayerBuf);
            CloseInUse(SecondLayer);
            CloseInUse(SecondFrame);
            closeframebuffer('A');
        }
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"WRITE")))
    {
#ifdef PICOMITEVGA
        /* Restore cursor pixels to the current WriteBuf before flipping
           it to a different layer/frame buffer. Otherwise the cursor
           leaves a ghost on the old buffer and the next refresh saves
           the wrong pixels on the new buffer. */
        CursorHide();
#endif
        if (BufferLetter(p, "N"))
            WriteBuf = DisplayBuf;
        else if (BufferLetter(p, "L"))
        {
            if (LayerBuf == DisplayBuf)
                error("Layer not created");
            WriteBuf = LayerBuf;
        }
#ifdef rp2350
        else if (BufferLetter(p, "T"))
        {
            if (SecondLayer == DisplayBuf)
                error("Layer 2 not created");
            WriteBuf = SecondLayer;
        }
        else if (BufferLetter(p, "2"))
        {
            if (SecondFrame == DisplayBuf)
                error("Frame 2 not created");
            WriteBuf = SecondFrame;
        }
#endif
        else if (BufferLetter(p, "F"))
        {
            if (FrameBuf == DisplayBuf)
                StandardError(38);
            WriteBuf = FrameBuf;
        }
        else
        {
            getcsargs(&p, 1);
            char *q = (char *)getCstring(argv[0]);
            if (strcasecmp(q, "N") == 0)
                WriteBuf = DisplayBuf;
            else if (strcasecmp(q, "L") == 0)
            {
                if (LayerBuf == DisplayBuf)
                    error("Layer not created");
                WriteBuf = LayerBuf;
            }
            else if (strcasecmp(q, "F") == 0)
            {
                if (FrameBuf == DisplayBuf)
                    StandardError(38);
                WriteBuf = FrameBuf;
            }
            else if (strcasecmp(q, "2") == 0)
            {
                if (SecondFrame == DisplayBuf)
                    error("Frame buffer 2 not created");
                WriteBuf = SecondFrame;
            }
            else if (strcasecmp(q, "T") == 0)
            {
                if (SecondLayer == DisplayBuf)
                    error("Layer Top not created");
                WriteBuf = SecondLayer;
            }
            else
                SyntaxError();
            ;
        }
    }
#ifdef rp2350
    else if ((p = checkstring(cmdline, (unsigned char *)"MERGE")))
    {
        /* FRAMEBUFFER MERGE [colour] [,B]
           Composite framebuffer 2 over framebuffer F, treating pixels of
           "colour" in 2 as transparent, and write the result to the display
           buffer N in one pass. This is the VGA/HDMI counterpart of the LCD
           MERGE: the live layers L and T are untouched and core 1 still
           composites them over N. The transparency rule for each mode is
           the one the core 1 scanline loops apply to the layer buffer
           (VGA.c / HDMI.c), so MERGE and LAYER look identical. ",B" waits
           for the vertical blank first; N is then rewritten top-down ahead
           of the beam, which avoids tearing whenever the merge outruns the
           frame. */
        if (FrameBuf == DisplayBuf)
            StandardError(38);
        if (SecondFrame == DisplayBuf)
            error("Frame buffer 2 not created");
        getcsargs(&p, 3);
        int colour = 0;
        if (argc >= 1 && *argv[0])
        {
            switch (DISPLAY_TYPE)
            {
            case SCREENMODE2:
            case SCREENMODE3:
                colour = getint(argv[0], 0, 15);
                break;
#ifdef HDMI
            case SCREENMODE4:
                colour = RGB555(getColour((char *)argv[0], 0));
                break;
            case SCREENMODE5:
                colour = getint(argv[0], 0, 255);
                break;
#endif
            default:
                /* mode 1 has no transparency: the two buffers are ORed */
                break;
            }
        }
        if (argc == 3)
        {
            if (!checkstring(argv[2], (unsigned char *)"B"))
                SyntaxError();
            FrameWait();
        }
        /* N is rewritten underneath the GUI cursor: erase it first, and hold
           the periodic refresh off for the whole pass so its save buffer is
           taken from the finished image, not a half-merged one. */
        CursorHide();
        CursorSuspend = true;
        switch (DISPLAY_TYPE)
        {
        /* ScreenSize is a whole number of words in every mode/resolution
           (MODEnSIZE in Screens.h), so there is no byte tail. */
        case SCREENMODE2:
        case SCREENMODE3: /* RGB121, one pixel per nibble lane */
            merge_buffers(DisplayBuf, FrameBuf, SecondFrame, ScreenSize, (uint32_t)colour * 0x11111111u, 0x77777777u, 0x88888888u, 3, 0xFu);
            break;
#ifdef HDMI
        case SCREENMODE4: /* RGB555, one pixel per 16-bit lane */
            merge_buffers(DisplayBuf, FrameBuf, SecondFrame, ScreenSize, (uint32_t)colour * 0x00010001u, 0x7FFF7FFFu, 0x80008000u, 15, 0xFFFFu);
            break;
        case SCREENMODE5: /* RGB332, one pixel per byte lane */
            merge_buffers(DisplayBuf, FrameBuf, SecondFrame, ScreenSize, (uint32_t)colour * 0x01010101u, 0x7F7F7F7Fu, 0x80808080u, 7, 0xFFu);
            break;
#endif
        default: /* SCREENMODE1: 1 bit per pixel, OR the buffers */
        {
            uint32_t *d = (uint32_t *)DisplayBuf, *f = (uint32_t *)FrameBuf, *s = (uint32_t *)SecondFrame;
            for (int i = 0; i < ScreenSize / 4; i++)
                d[i] = f[i] | s[i];
            break;
        }
        }
        CursorSuspend = false;
    }
#endif
    else if ((p = checkstring(cmdline, (unsigned char *)"WARPH"))) // each row moved by its own offset (Warp.c)
        cmd_warp(p, 0);
    else if ((p = checkstring(cmdline, (unsigned char *)"WARPV"))) // each column
        cmd_warp(p, 1);
    else if ((p = checkstring(cmdline, (unsigned char *)"AFFINE"))) // each row read along a line of the source (Warp.c)
        cmd_affine(p);
    else if ((p = checkstring(cmdline, (unsigned char *)"SPAN"))) // each row between its own two columns
        cmd_span(p);
    else if ((p = checkstring(cmdline, (unsigned char *)"WAIT")))
    {
        FrameWait();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"COPY")))
    {
        getcsargs(&p, 5);
        if (!(argc == 3 || argc == 5))
            SyntaxError();
        ;
        volatile uint8_t *s = NULL, *d = NULL;
        if (checkstring(argv[0], (unsigned char *)"N"))
            s = DisplayBuf;
        else if (checkstring(argv[0], (unsigned char *)"L"))
            s = LayerBuf;
        else if (checkstring(argv[0], (unsigned char *)"F"))
            s = FrameBuf;
        else if (checkstring(argv[0], (unsigned char *)"2"))
            s = SecondFrame;
        else if (checkstring(argv[0], (unsigned char *)"T"))
            s = SecondLayer;
        else
            SyntaxError();
        ;
        if (checkstring(argv[2], (unsigned char *)"N"))
            d = DisplayBuf;
        else if (checkstring(argv[2], (unsigned char *)"L"))
            d = LayerBuf;
        else if (checkstring(argv[2], (unsigned char *)"F"))
            d = FrameBuf;
        else if (checkstring(argv[2], (unsigned char *)"2"))
            d = SecondFrame;
        else if (checkstring(argv[2], (unsigned char *)"T"))
            d = SecondLayer;
        else
            SyntaxError();
        ;
        if (argc == 5)
        {
            if (checkstring(argv[4], (unsigned char *)"B"))
            {
                FrameWait();
            }
            else
                SyntaxError();
            ;
        }
        if (d != s)
            //            #ifdef rp2350
            //                _Z10copy_wordsPKmPmm((uint32_t *)s, (uint32_t *)d, ScreenSize>>2);
            //            #else
            memcpy((void *)d, (void *)s, ScreenSize);
        //            #endif
        else
            error("Buffer not created");
    }
    else
        SyntaxError();
    ;
}
#endif

/*  @endcond */
