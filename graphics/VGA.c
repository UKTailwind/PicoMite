/* ============================================================================
 * VGA.c - PIO-based VGA (QVGA) core1 scanout
 *
 * Split out of PicoMite.c. Compiled only for VGA variants (see CMakeLists).
 * QVgaCore() is the core1 entry point, launched from PicoMite.c via
 * multicore_launch_core1_with_stack(). Was the #ifndef HDMI (VGA) branch of the
 * PICOMITEVGA scanout block. Shared core0<->core1 state is declared in
 * graphics/VGA.h.
 * ============================================================================ */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "VGA.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/sio.h"
#include "pico/multicore.h"
#include "pico/sem.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#ifdef MURMULATOR_M2_VGA222
#include "PicoMiteVGA222.pio.h"
#define qvga_program qvga222_program
#define qvga_program_get_default_config qvga222_program_get_default_config
#define qvga_offset_entry qvga222_offset_entry
#define qvga_offset_hsync qvga222_offset_hsync
#define qvga_offset_vsync qvga222_offset_vsync
#define qvga_offset_vhsync qvga222_offset_vhsync
#define qvga_offset_dark qvga222_offset_dark
#define qvga_offset_output qvga222_offset_output
#else
#include "PicoMiteVGA.pio.h"
#endif
#include "PicoMiteI2S.pio.h"

#if defined(PICOMITEVGA) && !defined(HDMI)

    // ****************************************************************************
    //
    //                                  QVGA
    //
    // ****************************************************************************
    // VGA resolution:
    // - 640x480 pixels
    // - vertical frequency 60 Hz
    // - horizontal frequency 31.4685 kHz
    // - pixel clock 25.175 MHz
    //
    // QVGA resolution:
    // - 320x240 pixels
    // - vertical double image scanlines
    // - vertical frequency 60 Hz
    // - horizontal frequency 31.4685 kHz
    // - pixel clock 12.5875 MHz
    //
    // VGA vertical timings:
    // - 525 scanlines total
    // - line 1,2: (2) vertical sync
    // - line 3..35: (33) dark
    // - line 36..515: (480) image lines 0..479
    // - line 516..525: (10) dark
    //
    // VGA horizontal timings:
    // - 31.77781 total scanline in [us] (800 pixels, QVGA 400 pixels)
    // - 0.63556 H front porch (after image, before HSYNC) in [us] (16 pixels, QVGA 8 pixels)
    // - 3.81334 H sync pulse in [us] (96 pixels, QVGA 48 pixels)
    // - 1.90667 H back porch (after HSYNC, before image) in [us] (48 pixels, QVGA 24 pixels)
    // - 25.42224 H full visible in [us] (640 pixels, QVGA 320 pixels)
    // - 0.0397222625 us per pixel at VGA, 0.079444525 us per pixel at QVGA
    //
    // We want reach 25.175 pixel clock (at 640x480). Default system clock is 125 MHz, which is
    // approx. 5x pixel clock. We need 25.175*5 = 125.875 MHz. We use nearest frequency 126 MHz.
    //	126000, 1512000, 126, 6, 2,     // 126.00MHz, VC0=1512MHz, FBDIV=126, PD1=6, PD2=2
    //	126000, 504000, 42, 4, 1,       // 126.00MHz, VC0=504MHz, FBDIV=42, PD1=4, PD2=1
    //	sysclk=126.000000 MHz, vco=504 MHz, fbdiv=42, pd1=4, pd2=1
    //	sysclk=126.000000 MHz, vco=504 MHz, fbdiv=42, pd1=2, pd2=2
    //	sysclk=126.000000 MHz, vco=756 MHz, fbdiv=63, pd1=6, pd2=1
    //	sysclk=126.000000 MHz, vco=756 MHz, fbdiv=63, pd1=3, pd2=2
    //	sysclk=126.000000 MHz, vco=1008 MHz, fbdiv=84, pd1=4, pd2=2 !!!!!
    //	sysclk=126.000000 MHz, vco=1260 MHz, fbdiv=105, pd1=5, pd2=2
    //	sysclk=126.000000 MHz, vco=1512 MHz, fbdiv=126, pd1=6, pd2=2
    //	sysclk=126.000000 MHz, vco=1512 MHz, fbdiv=126, pd1=4, pd2=3
    // Pixel clock is now:
    //      5 system clock ticks per pixel at VGA ... pixel clock = 25.2 MHz, 0.039683 us per pixel
    //     10 system clock ticks per pixel at QVGA ... pixel clock = 12.6 MHz, 0.079365 us per pixel
    //
    // - active image is 640*5=3200 clock ticks = 25.3968 us (QVGA: 1600 clock ticks)
    // - total scanline is 126*31.77781=4004 clock ticks (QVGA: 2002 clock ticks)
    // - H front porch = 82 clock ticks (QVGA: 41 clock ticks)
    // - H sync pulse = 480 clock ticks (QVGA: 240 clock ticks)
    // - H back porch = 242 clock ticks (QVGA: 121 clock ticks)

    // in case of system clock = 125 MHz
    // - PIO clock = system clock / 2
    // - 5 PIO clocks per pixel = 10 system clocks per pixel
    // - PIO clock = 62.5 MHz
    // - pixel clock = 12.5 MHz
    // - active image (320 pixels): 320*5 = 1600 PIO clocks = 3200 system ticks = 25.6 us (2.2 pixels stays invisible)
    // - total scanline: 125*31.77781 = 3972 system clocks = 1986 PIO clocks
    // - H front porch = 34 PIO clk
    // - H sync = 238 PIO clk
    // - H back = 114 PIO clk

    extern volatile int VGAscrolly;

// PIO command (jmp=program address, num=loop counter)
#define QVGACMD(jmp, num) (((uint32_t)((jmp) + QVGAOff) << 27) | (uint32_t)(num))

    // display frame buffer

    // pointer to current frame buffer
    uint QVGAOff; // offset of QVGA PIO program
    // Scanline data buffers (commands sent to PIO)
    uint32_t ScanLineImg[3];  // image: HSYNC ... back porch ... image command
    uint32_t ScanLineFp;      // front porch
    uint32_t ScanLineDark[2]; // dark: HSYNC ... back porch + dark + front porch
    uint32_t ScanLineSync[2]; // vertical sync: VHSYNC ... VSYNC(back porch + dark + front porch)

// Scanline control buffers
#define CB_MAX 8                     // size of one scanline control buffer (1 link to data buffer requires 2x uint32_t)
    uint32_t ScanLineCB[2 * CB_MAX]; // 2 control buffers
    int QVgaBufInx;                  // current running control buffer
    uint32_t *ScanLineCBNext;        // next control buffer

    // handler variables
    volatile int QVgaScanLine;   // current processed scan line 0... (next displayed scan line)
    volatile uint32_t QVgaFrame; // frame counter
#ifdef MURMULATOR_M2_VGA222
    // Max width is 848: ceil(848 / 5) = 170 packed RGB222 words per line.
    // Rendering uses the SAME memory as a 4-bit byte stream, then expands
    // it in place from the end so no second full scanline is allocated.
    uint32_t fbuff[2][170] = {{0}};
#elif defined(rp2350)
    uint16_t fbuff[2][212] = {0};
#else
    uint16_t fbuff[2][180] = {0};
#endif
    volatile int X_TILE = 80, Y_TILE = 40;
    // saved integer divider state
#ifdef MURMULATOR_M2_VGA222
    // RGB121 bits [R G1 G0 B] -> RGB222 bits [R R G1 G0 B B].
    // The PIO consumes 5 six-bit pixels per 32-bit word (30 used bits).
    static const uint8_t m2_rgb121_to_222[16] = {
        0x00, 0x03, 0x04, 0x07, 0x08, 0x0b, 0x0c, 0x0f,
        0x30, 0x33, 0x34, 0x37, 0x38, 0x3b, 0x3c, 0x3f
    };

    static inline __attribute__((always_inline)) void m2_expand_rgb121_scanline(uint32_t *line, int pixels)
    {
        uint8_t *src = (uint8_t *)line;
        // Reverse traversal prevents expanded words from overwriting
        // unconsumed 4-bit source pixels in the same buffer.
        for (int word = (pixels + 4) / 5; word-- > 0;)
        {
            uint32_t packed = 0;
            int first = word * 5;
            for (int k = 0; k < 5 && first + k < pixels; k++)
            {
                int pixel = first + k;
                uint8_t rgb121 = (src[pixel >> 1] >> ((pixel & 1) * 4)) & 0xf;
                packed |= (uint32_t)m2_rgb121_to_222[rgb121] << (k * 6);
            }
            line[word] = packed;
        }
    }
#endif

    // VGA DMA handler - called on end of every scanline
    static int VGAnextbuf = 0, VGAnowbuf = 1, tile = 0, tc = 0;

    void MIPS32 __not_in_flash_func(QVgaLine1)()
    {
        int i, line;
        uint8_t l, d;
        uint8_t transparent16 = (uint8_t)transparent;
#ifdef rp2350
        uint8_t s;
        uint8_t transparent16s = (uint8_t)transparents;
#endif
        // Clear the interrupt request for DMA control channel
        dma_hw->ints0 = (1u << QVGA_DMA_PIO);

        // update DMA control channel and run it
        dma_channel_set_read_addr(QVGA_DMA_CB, ScanLineCBNext, true);
        // save integer divider state
        //	hw_divider_save_state(&SaveDividerState);

        // prepare control buffer to be processed
        uint32_t *cb = &ScanLineCB[QVgaBufInx * CB_MAX];
        // switch current buffer index (bufinx = current preparing buffer, MiniVgaBufInx = current running buffer)
        QVgaBufInx ^= 1;
        ScanLineCBNext = cb;

        // increment scanline (1..)
        line = QVgaScanLine + 1; // current scanline
                                 //	line++; 		// new current scanline
        if (line >= QVGA_VTOT)   // last scanline?
        {
            QVgaFrame++; // increment frame counter
#ifdef USE_THREADS
            FrameCount++; // (the threads' frame waits: Thread.c)
            if (ThreadFrameWaiters)
                ThreadFrameDue = 1;
#endif
            line = 0;    // restart scanline
            tile = 0;
            tc = 0;
        }
        QVgaScanLine = line; // store new scanline

        // check scanline
        line -= QVGA_VSYNC;
        if (line < 0)
        {
            // VSYNC
            *cb++ = 2;
            *cb++ = (uint32_t)&ScanLineSync[0];
        }
        else
        {
            // front porch and back porch
            line -= QVGA_VBACK;
            if ((line < 0) || (line >= QVGA_VACT))
            {
                // dark line
                *cb++ = 2;
                *cb++ = (uint32_t)&ScanLineDark[0];
            }

            // image scanlines
            else
            {
                // prepare image line
                if (DISPLAY_TYPE == SCREENMODE1)
                {
                    uint16_t *q = (uint16_t *)fbuff[VGAnextbuf];
                    volatile unsigned char *p = &DisplayBuf[line * vgaloop8];
                    volatile unsigned char *pp = &LayerBuf[line * vgaloop8];
                    if (tc == ytileheight)
                    {
                        tile++;
                        tc = 0;
                    }
                    tc++;
                    register int pos = tile * X_TILE;
                    for (i = 0; i < vgaloop16; i++)
                    {
                        register int d = *p++ | *pp++;
                        register int low = d & 0xF;
                        register int high = d >> 4;
                        *q++ = (M_Foreground[low] & tilefcols[pos]) | (M_Background[low] & tilebcols[pos]);
                        *q++ = (M_Foreground[high] & tilefcols[pos]) | (M_Background[high] & tilebcols[pos]);
                        pos++;
                        d = *p++ | *pp++;
                        low = d & 0xF;
                        high = d++ >> 4;
                        *q++ = (M_Foreground[low] & tilefcols[pos]) | (M_Background[low] & tilebcols[pos]);
                        *q++ = (M_Foreground[high] & tilefcols[pos]) | (M_Background[high] & tilebcols[pos]);
                        pos++;
                    }
#ifdef rp2350
                }
                else if (DISPLAY_TYPE == SCREENMODE3)
                {
                    register unsigned char *p = &DisplayBuf[line * vgaloop2];
                    register unsigned char *q = &LayerBuf[line * vgaloop2];
                    register int low, high, low2, high2;
                    register uint8_t *r = (uint8_t *)fbuff[VGAnextbuf];
                    for (int i = 0; i < vgaloop2; i++)
                    {
                        low = map16[p[i] & 0xF];
                        high = map16[(p[i] & 0xF0) >> 4];
                        low2 = map16[q[i] & 0xF];
                        high2 = map16[(q[i] & 0xF0) >> 4];
                        if (low2 != transparent16)
                            low = low2;
                        if (high2 != transparent16)
                            high = high2;
                        *r++ = low | (high << 4);
                    }
#endif
                }
                else
                { // mode 2
                    line >>= 1;
                    register unsigned char *dd = &DisplayBuf[line * vgaloop4];
                    register unsigned char *ll = &LayerBuf[line * vgaloop4];
#ifdef rp2350
                    register unsigned char *ss = &SecondLayer[line * vgaloop4];
                    if (ss == dd)
                    {
                        ss = ll;
                        transparent16s = transparent16;
                    }
                    register int low3, high3;
#endif
                    register int low, high, low2, high2;
                    register uint16_t *r = (uint16_t *)fbuff[VGAnextbuf];
                    for (int i = 0; i < vgaloop4; i += 2)
                    {
                        d = *dd++;
                        l = *ll++;
                        low = map16[d & 0xF];
                        d >>= 4;
                        high = map16[d];
                        low2 = map16[l & 0xF];
                        l >>= 4;
                        high2 = map16[l];
#ifdef rp2350
                        s = *ss++;
                        low3 = map16[s & 0xF];
                        s >>= 4;
                        high3 = map16[s];
#endif
                        if (low2 != transparent16)
                            low = low2;
                        if (high2 != transparent16)
                            high = high2;
#ifdef rp2350
                        if (low3 != transparent16s)
                            low = low3;
                        if (high3 != transparent16s)
                            high = high3;
#endif
                        *r++ = (low | (low << 4) | (high << 8) | (high << 12));
                        d = *dd++;
                        l = *ll++;
                        low = map16[d & 0xF];
                        d >>= 4;
                        high = map16[d];
                        low2 = map16[l & 0xF];
                        l >>= 4;
                        high2 = map16[l];
#ifdef rp2350
                        s = *ss++;
                        low3 = map16[s & 0xF];
                        s >>= 4;
                        high3 = map16[s];
#endif
                        if (low2 != transparent16)
                            low = low2;
                        if (high2 != transparent16)
                            high = high2;
#ifdef rp2350
                        if (low3 != transparent16s)
                            low = low3;
                        if (high3 != transparent16s)
                            high = high3;
#endif
                        *r++ = (low | (low << 4) | (high << 8) | (high << 12));
                    }
                }
                VGAnextbuf ^= 1;
                VGAnowbuf ^= 1;
#ifdef MURMULATOR_M2_VGA222
                m2_expand_rgb121_scanline((uint32_t *)fbuff[VGAnowbuf], QVGA_HACT);
#endif

                // HSYNC ... back porch ... image command
                *cb++ = 3;
                *cb++ = (uint32_t)&ScanLineImg[0];

                // image data
#ifdef MURMULATOR_M2_VGA222
                *cb++ = (QVGA_HACT + 4) / 5;
#else
                *cb++ = vgaloop8;
#endif
                *cb++ = (uint32_t)fbuff[VGAnowbuf];

                // front porch
                *cb++ = 1;
                *cb++ = (uint32_t)&ScanLineFp;
            }
        }

        // end mark
        *cb++ = 0;
        *cb = 0;

        // restore integer divider state
        //	hw_divider_restore_state(&SaveDividerState);
    }

    void QVgaPioInit()
    {
        int i;
        if (TIMING_640_60HZ)
        {
            QVGA_TOTAL = 4000; // total clock ticks (= QVGA_HSYNC + QVGA_BP + WIDTH*QVGA_CPP[1600] + QVGA_FP)
            QVGA_HSYNC = 480;  // horizontal sync clock ticks
            QVGA_HACT = 640;
            QVGA_BP = 240; // back porch clock ticks
            QVGA_FP = 80;  // front porch clock ticks
            // QVGA vertical timings
            QVGA_VACT = 480;  // V active scanlines (= 2*HEIGHT)
            QVGA_VFRONT = 10; // V front porch
            QVGA_VSYNC = 2;   // length of V sync (number of scanlines)
            QVGA_VBACK = 33;  // V back porch
            QVGA_VTOT = 525;  // total scanlines (= QVGA_VSYNC + QVGA_VBACK + QVGA_VACT + QVGA_VFRONT)
        }
        else if (Option.Resolution == R848x480)
        {
            QVGA_TOTAL = 1088 * 5; // total clock ticks (= QVGA_HSYNC + QVGA_BP + WIDTH*QVGA_CPP[1600] + QVGA_FP)
            QVGA_HSYNC = 112 * 5;  // horizontal sync clock ticks
            QVGA_HACT = 848;
            QVGA_BP = 112 * 5; // back porch clock ticks
            QVGA_FP = 16 * 5;  // front porch clock ticks
            // QVGA vertical timings
            QVGA_VACT = 480; // V active scanlines (= 2*HEIGHT)
            QVGA_VFRONT = 8; // V front porch
            QVGA_VSYNC = 6;  // length of V sync (number of scanlines)
            QVGA_VBACK = 23; // V back porch
            QVGA_VTOT = 517; // total scanlines (= QVGA_VSYNC + QVGA_VBACK + QVGA_VACT + QVGA_VFRONT)
        }
        else if (Option.Resolution == R800x600)
        {
            QVGA_TOTAL = 1024 * 5; // total clock ticks (= QVGA_HSYNC + QVGA_BP + WIDTH*QVGA_CPP[1600] + QVGA_FP)
            QVGA_HSYNC = 72 * 5;   // horizontal sync clock ticks
            QVGA_HACT = 800;
            QVGA_BP = 128 * 5; // back porch clock ticks
            QVGA_FP = 24 * 5;  // front porch clock ticks
            // QVGA vertical timings
            QVGA_VACT = 600; // V active scanlines (= 2*HEIGHT)
            QVGA_VFRONT = 1; // V front porch
            QVGA_VSYNC = 2;  // length of V sync (number of scanlines)
            QVGA_VBACK = 22; // V back porch
            QVGA_VTOT = 625; // total scanlines (= QVGA_VSYNC + QVGA_VBACK + QVGA_VACT + QVGA_VFRONT)
        }
        else if (Option.Resolution == R720x400)
        {
            QVGA_TOTAL = 900 * 5; // total clock ticks (= QVGA_HSYNC + QVGA_BP + WIDTH*QVGA_CPP[1600] + QVGA_FP)
            QVGA_HSYNC = 108 * 5; // horizontal sync clock ticks
            QVGA_HACT = 720;
            QVGA_BP = 54 * 5; // back porch clock ticks
            QVGA_FP = 18 * 5; // front porch clock ticks
            // QVGA vertical timings
            QVGA_VACT = 400;  // V active scanlines (= 2*HEIGHT)
            QVGA_VFRONT = 12; // V front porch
            QVGA_VSYNC = 2;   // length of V sync (number of scanlines)
            QVGA_VBACK = 35;  // V back porch
            QVGA_VTOT = 449;  // total scanlines (= QVGA_VSYNC + QVGA_VBACK + QVGA_VACT + QVGA_VFRONT)
        }
        else
        {
            QVGA_TOTAL = 4200; // total clock ticks (= QVGA_HSYNC + QVGA_BP + WIDTH*QVGA_CPP[1600] + QVGA_FP)
            QVGA_HSYNC = 320;  // horizontal sync clock ticks
            QVGA_HACT = 640;
            QVGA_BP = 600; // back porch clock ticks
            QVGA_FP = 80;  // front porch clock ticks
            // QVGA vertical timings
            QVGA_VACT = 480; // V active scanlines (= 2*HEIGHT)
            QVGA_VFRONT = 1; // V front porch
            QVGA_VSYNC = 3;  // length of V sync (number of scanlines)
            QVGA_VBACK = 16; // V back porch
            QVGA_VTOT = 500; // total scanlines (= QVGA_VSYNC + QVGA_VBACK + QVGA_VACT + QVGA_VFRONT)
        }
        // load PIO program
#ifdef rp2350
        if (piomap[QVGA_PIO_NUM] & (uint64_t)0xFFFF00000000)
            pio_set_gpio_base(QVGA_PIO, 16);
#endif
        I2SOff = pio_add_program(QVGA_PIO, &i2s_program);
        QVGAOff = pio_add_program(QVGA_PIO, &qvga_program);
        // configure GPIOs for use by PIO
        for (i = QVGA_GPIO_FIRST; i <= QVGA_GPIO_LAST; i++)
        {
            pio_gpio_init(QVGA_PIO, i);
            gpio_set_drive_strength(i, GPIO_DRIVE_STRENGTH_8MA);
        }
        pio_gpio_init(QVGA_PIO, QVGA_GPIO_HSYNC);
        pio_gpio_init(QVGA_PIO, QVGA_GPIO_VSYNC);

        // set pin direction to output
        pio_sm_set_consecutive_pindirs(QVGA_PIO, QVGA_SM, QVGA_GPIO_FIRST, QVGA_GPIO_NUM, true);
        pio_sm_set_consecutive_pindirs(QVGA_PIO, QVGA_SM, QVGA_GPIO_HSYNC, 2, true);

        // negate HSYNC and VSYNC output
        if (!(Option.Resolution == R848x480 || Option.Resolution == R800x600))
        {
            gpio_set_outover(QVGA_GPIO_HSYNC, GPIO_OVERRIDE_INVERT);
            gpio_set_outover(QVGA_GPIO_VSYNC, GPIO_OVERRIDE_INVERT);
        }

        // prepare default PIO program config
        pio_sm_config cfg = qvga_program_get_default_config(QVGAOff);

        // map state machine's OUT and MOV pins
        sm_config_set_out_pins(&cfg, QVGA_GPIO_FIRST, QVGA_GPIO_NUM);

        // set sideset pins (HSYNC and VSYNC)
        sm_config_set_sideset_pins(&cfg, QVGA_GPIO_HSYNC);

        // join FIFO to send only
        sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_TX);

        // PIO clock divider
        sm_config_set_clkdiv(&cfg, QVGA_CLKDIV);

        // shift right, autopull, pull threshold
#ifdef MURMULATOR_M2_VGA222
        sm_config_set_out_shift(&cfg, true, true, 30);
#else
        sm_config_set_out_shift(&cfg, true, true, 32);
#endif

        // initialize state machine
        pio_sm_init(QVGA_PIO, QVGA_SM, QVGAOff + qvga_offset_entry, &cfg);
    }

    // initialize scanline buffers
    void QVgaBufInit()
    {
        // image scanline data buffer: HSYNC ... back porch ... image command
        ScanLineImg[0] = QVGACMD(qvga_offset_hsync, QVGA_HSYNC - 3); // HSYNC
        ScanLineImg[1] = QVGACMD(qvga_offset_dark, QVGA_BP - 4);     // back porch
#ifdef MURMULATOR_M2_VGA222
        // FIFO words always hold five pixels. At 848 pixels, output two
        // black padding pixels; compensate for their 10 PIO clocks in the
        // front porch to preserve the horizontal timing.
        int out_pixels = ((QVGA_HACT + 4) / 5) * 5;
        ScanLineImg[2] = QVGACMD(qvga_offset_output, out_pixels - 2);
        ScanLineFp = QVGACMD(qvga_offset_dark, QVGA_FP - 4 - (out_pixels - QVGA_HACT) * 5);
#else
        ScanLineImg[2] = QVGACMD(qvga_offset_output, QVGA_HACT - 2); // image

        // front porch
        ScanLineFp = QVGACMD(qvga_offset_dark, QVGA_FP - 4); // front porch
#endif

        // dark scanline: HSYNC ... back porch + dark + front porch
        ScanLineDark[0] = QVGACMD(qvga_offset_hsync, QVGA_HSYNC - 3);             // HSYNC
        ScanLineDark[1] = QVGACMD(qvga_offset_dark, QVGA_TOTAL - QVGA_HSYNC - 4); // back porch + dark + front porch

        // vertical sync: VHSYNC ... VSYNC(back porch + dark + front porch)
        ScanLineSync[0] = QVGACMD(qvga_offset_vhsync, QVGA_HSYNC - 3);             // VHSYNC
        ScanLineSync[1] = QVGACMD(qvga_offset_vsync, QVGA_TOTAL - QVGA_HSYNC - 3); // VSYNC(back porch + dark + front porch)

        // control buffer 1 - initialize to VSYNC
        ScanLineCB[0] = 2;                          // send 2x uint32_t (send ScanLineSync)
        ScanLineCB[1] = (uint32_t)&ScanLineSync[0]; // VSYNC data buffer
        ScanLineCB[2] = 0;                          // stop mark
        ScanLineCB[3] = 0;                          // stop mark

        // control buffer 1 - initialize to VSYNC
        ScanLineCB[CB_MAX + 0] = 2;                          // send 2x uint32_t (send ScanLineSync)
        ScanLineCB[CB_MAX + 1] = (uint32_t)&ScanLineSync[0]; // VSYNC data buffer
        ScanLineCB[CB_MAX + 2] = 0;                          // stop mark
        ScanLineCB[CB_MAX + 3] = 0;                          // stop mark
    }

    // initialize QVGA DMA
    //   control blocks aliases:
    //                  +0x0        +0x4          +0x8          +0xC (Trigger)
    // 0x00 (alias 0):  READ_ADDR   WRITE_ADDR    TRANS_COUNT   CTRL_TRIG
    // 0x10 (alias 1):  CTRL        READ_ADDR     WRITE_ADDR    TRANS_COUNT_TRIG
    // 0x20 (alias 2):  CTRL        TRANS_COUNT   READ_ADDR     WRITE_ADDR_TRIG
    // 0x30 (alias 3):  CTRL        WRITE_ADDR    TRANS_COUNT   READ_ADDR_TRIG ... we use this!
    void QVgaDmaInit()
    {

        // ==== prepare DMA control channel
        // prepare DMA default config
        dma_channel_config cfg = dma_channel_get_default_config(QVGA_DMA_CB);

        // increment address on read from memory
        channel_config_set_read_increment(&cfg, true);

        // increment address on write to DMA port
        channel_config_set_write_increment(&cfg, true);

        // each DMA transfered entry is 32-bits
        channel_config_set_transfer_data_size(&cfg, DMA_SIZE_32);

        // write ring - wrap to 8-byte boundary (TRANS_COUNT and READ_ADDR_TRIG of data DMA)
        channel_config_set_ring(&cfg, true, 3);

        // DMA configure
        dma_channel_configure(
            QVGA_DMA_CB,                                  // channel
            &cfg,                                         // configuration
            &dma_hw->ch[QVGA_DMA_PIO].al3_transfer_count, // write address
            &ScanLineCB[0],                               // read address - as first, control buffer 1 will be sent out
            2,                                            // number of transfers in uint32_t (number of transfers per one request from data DMA)
            false                                         // do not start yet
        );

        // ==== prepare DMA data channel

        // prepare DMA default config

        cfg = dma_channel_get_default_config(QVGA_DMA_PIO);

        // increment address on read from memory
        channel_config_set_read_increment(&cfg, true);

        // do not increment address on write to PIO
        channel_config_set_write_increment(&cfg, false);

        // each DMA transfered entry is 32-bits
        channel_config_set_transfer_data_size(&cfg, DMA_SIZE_32);

        // DMA data request for sending data to PIO
        channel_config_set_dreq(&cfg, pio_get_dreq(QVGA_PIO, QVGA_SM, true));

        // chain channel to DMA control block
        channel_config_set_chain_to(&cfg, QVGA_DMA_CB);

        // raise the IRQ flag when 0 is written to a trigger register (end of chain)
        channel_config_set_irq_quiet(&cfg, true);

        // set high priority
        cfg.ctrl |= DMA_CH0_CTRL_TRIG_HIGH_PRIORITY_BITS;

        // DMA configure
        dma_channel_configure(
            QVGA_DMA_PIO,            // channel
            &cfg,                    // configuration
            &QVGA_PIO->txf[QVGA_SM], // write address
            NULL,                    // read address
            0,                       // number of transfers in uint32_t
            false                    // do not start immediately
        );

        // ==== initialize IRQ0, raised from DMA data channel

        // enable DMA channel IRQ0
        dma_channel_set_irq0_enabled(QVGA_DMA_PIO, true);

        // set DMA IRQ handler
        irq_set_exclusive_handler(DMA_IRQ_0, QVgaLine1);
        vgaloop4 = QVGA_HACT / 4;
        vgaloop8 = QVGA_HACT / 8;
        vgaloop16 = QVGA_HACT / 16;
        vgaloop2 = QVGA_HACT / 2;
        MODE1SIZE = QVGA_HACT * QVGA_VACT / 8;
        MODE2SIZE = (QVGA_HACT / 2) * (QVGA_VACT / 2) / 2;
        MODE3SIZE = QVGA_HACT * QVGA_VACT / 2;
        HRes = QVGA_HACT;
        VRes = QVGA_VACT;
        // set highest IRQ priority
        irq_set_priority(DMA_IRQ_0, 0);
    }

    // initialize QVGA (can change system clock)
    void QVgaInit()
    {
        X_TILE = Option.X_TILE;
        Y_TILE = Option.Y_TILE;
        ytileheight = (X_TILE == 80 || X_TILE == 90 || X_TILE == 106 || X_TILE == 100) ? 12 : 16;
        // initialize PIO
        QVgaPioInit();

        // initialize scanline buffers
        QVgaBufInit();

        // initialize DMA
        QVgaDmaInit();

        // initialize parameters
        QVgaScanLine = 0;                     // currently processed scanline
        QVgaBufInx = 0;                       // at first, control buffer 1 will be sent out
        QVgaFrame = 0;                        // current frame
        ScanLineCBNext = &ScanLineCB[CB_MAX]; // send control buffer 2 next

        // enable DMA IRQ
        irq_set_enabled(DMA_IRQ_0, true);

        // start DMA
        dma_channel_start(QVGA_DMA_CB);

        // run state machine
        pio_sm_set_enabled(QVGA_PIO, QVGA_SM, true);
    }

    void (*volatile Core1Fnc)() = NULL; // core 1 remote function

    // QVGA core
    void __not_in_flash_func(QVgaCore)()
    {
        // initialize QVGA
        QVgaInit();

        // infinite loop
        while (true)
        {
            /* The lines are drawn by the DMA interrupt; this loop only takes core 0's commands. Asleep until there
               is one (a FIFO push ends a WFE, and a push just before it is remembered) or an interrupt, instead of
               spinning: see HDMIWaitLine (HDMI.c, 12 December 2026). */
            if (!multicore_fifo_rvalid())
                __wfe();
            // data memory barrier
            __dmb();
            if (multicore_fifo_rvalid())
            {
                int command = multicore_fifo_pop_blocking_inline(); // (the SDK's multicore_fifo_pop_blocking is in the flash)
                if (command == 0x5555)
                {
                    irq_set_enabled(DMA_IRQ_0, false);
                };
                if (command == 0xAAAA)
                {
                    irq_set_enabled(DMA_IRQ_0, true);
                }
            }
        }
    }

#endif // PICOMITEVGA && !HDMI
