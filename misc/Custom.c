/***********************************************************************************************************************
PicoMite MMBasic

custom.c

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
 * @file Custom.c
 * @author Geoff Graham, Peter Mather
 * @brief Source for PIO, JSON and WEB MMBasic commands and function
 */
/**
 * @cond
 * The following section will be excluded from the documentation.
 */
#include <stdio.h>

#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "hardware/dma.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/dma.h"
#include "hardware/structs/pio.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#ifdef PICOMITEWEB
#include "cJSON.h" // its nesting limit is set where cJSON.c is compiled (CMakeLists.txt), 128
#endif
#define STATIC static

/*************************************************************************************************************************
**************************************************************************************************************************
IMPORTANT:
This module is empty and should be used for your special functions and commands.  In the standard distribution this file
will never be changed, so your code should be safe here.  You should avoid placing commands and functions in other files as
they may be changed and you would then need to re insert your changes in a new release of the source.

**************************************************************************************************************************
**************************************************************************************************************************/

/********************************************************************************************************************************************
 custom commands and functions
 each function is responsible for decoding a command
 all function names are in the form cmd_xxxx() (for a basic command) or fun_xxxx() (for a basic function) so, if you want to search for the
 function responsible for the NAME command look for cmd_name

 There are 4 items of information that are setup before the command is run.
 All these are globals.

 int cmdtoken	This is the token number of the command (some commands can handle multiple
                                statement types and this helps them differentiate)

 unsigned char *cmdline	This is the command line terminated with a zero unsigned char and trimmed of leading
                                spaces.  It may exist anywhere in memory (or even ROM).

 unsigned char *nextstmt	This is a pointer to the next statement to be executed.  The only thing a
                                command can do with it is save it or change it to some other location.

 unsigned char *CurrentLinePtr  This is read only and is set to NULL if the command is in immediate mode.

 The only actions a command can do to change the program flow is to change nextstmt or
 execute longjmp(mark, 1) if it wants to abort the program.

 ********************************************************************************************************************************************/
/*
 * Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "pico/stdlib.h"
#include "hardware/irq.h"
#include "hardware/claim.h"
#define CLKMIN ((Option.CPU_Speed * 125) >> 13)
#define CLKMAX (Option.CPU_Speed * 1000)

#include "hardware/pio.h"
#include "hardware/pio_instructions.h"
char *pioRXinterrupts[4][3] = {0};
char *pioTXinterrupts[4][3] = {0};
uint8_t pioTXlast[4][3] = {0};
char *DMAinterruptRX = NULL;
char *DMAinterruptTX = NULL;
uint32_t dma_rx_chan = PIO_RX_DMA;
uint32_t dma_tx_chan = PIO_TX_DMA;
uint32_t dma_rx_chan2 = PIO_RX_DMA2;
uint32_t dma_tx_chan2 = PIO_TX_DMA2;
uint32_t dma_tx_chan3 = PIO_TX_DMA3;
int dma_tx_pio;
int dma_tx_sm;
int dma_rx_pio;
int dma_rx_sm;
/* The PicoMitePicoCalc and the WebMite USB define PICOMITE too, but their PIO flags are the WebMite's (below): the
   CYW43 radio is on PIO2. */
#if defined(PICOMITE) && !defined(PICOMITEPICOCALC) && (!defined(PICOMITEWEBUSB) || defined(USBWIFI)) // (USBWIFI: no radio on a PIO)
#ifdef rp2350
bool PIO0 = true;
bool PIO1 = true;
#if defined(PICOMITEBT) || defined(PICOMITEBTH)
// PIO2 carries the CYW43 radio and, if configured, I2S audio (see
// InitCYW43PIO) - a user PIO PROGRAM / PIO CLEAR on it would break both.
bool PIO2 = false;
#else
bool PIO2 = true;
#endif
#else
bool PIO0 = true;
bool PIO1 = true;
bool PIO2 = false;
#endif
#endif
/* HDMIWEB also defines PICOMITEVGA, but its PIO flags must come from the
   PICOMITEWEB block below (cyw43 WiFi SPI and I2S audio share PIO2, hidden
   from MMBasic). Exclude it here so PIO0/PIO1/PIO2 aren't defined twice. */
#if defined(PICOMITEVGA) && (!defined(PICOMITEHDMIWEB) || defined(USBWIFI)) // (USBWIFI: no radio on a PIO)
#ifdef rp2350
#ifdef HDMI
bool PIO0 = true;
#else
bool PIO0 = false;
#endif
bool PIO1 = true;
#ifdef PICOMITEHDMIBTH
// PIO2 carries the CYW43 radio and, if configured, I2S audio (see
// InitCYW43PIO) - a user PIO PROGRAM / PIO CLEAR on it would break both.
bool PIO2 = false;
#else
bool PIO2 = true;
#endif
#else
bool PIO0 = false;
bool PIO1 = true;
bool PIO2 = false;
#endif
#endif
#ifdef PICOMITEWEB
#if defined(USBWIFI)
// (the PIO flags are the HDMI build's or the PicoMite's, above: the network is on the USB)
#elif defined(rp2350)
// WEBRP2350 / HDMIWEB: the cyw43 SPI driver claims the highest-numbered PIO
// with a free SM (SDK scans PIO2 -> PIO1 -> PIO0) so it lands on PIO2, and
// I2S audio shares that block on another SM (start_i2s(2, 1)). PIO2 must be
// hidden from MMBasic - a user PIO PROGRAM / PIO STOP would clear the
// instruction memory and disable all SMs on it, breaking the WiFi link and
// the audio output mid-run. PIO0 and PIO1 are free for user programs.
bool PIO0 = true;
bool PIO1 = true;
bool PIO2 = false;
#else
// RP2040 has only 2 PIOs; cyw43 lands on PIO1 (highest) and I2S audio
// shares it on another SM (start_i2s(1, 1)).
bool PIO0 = true;
bool PIO1 = false;
bool PIO2 = false;
#endif
volatile bool TCPreceived = false;
char *TCPreceiveInterrupt = NULL;
#endif
#ifdef rp2350
// ---------------- Globals ----------------
static const uint32_t *g_Tadd = NULL; // table of source addresses
static uint32_t g_N = 0;              // number of entries (lines)
static uint32_t g_M = 0;              // words per transfer
volatile uint32_t g_index = 0;

static uint g_dma_chan = 0;
static PIO g_pio = NULL;
static uint g_sm = 0;
uint64_t piomap[NUM_PIOS] = {0}; // GPIOs in use on each PIO block, for the GPIOBASE window checks
#endif
#define MAXLABEL 16
static int sidepins = 0, sideopt = 0, sidepinsdir = 0, PIOlinenumber = 0, PIOstart = 0, p_wrap = 31, p_wrap_target = 0;
static int delaypossible = 5;
static int checksideanddelay = 0;
int dirOK = 2;
static int *instructions = NULL;
static char *labelsfound = NULL, *labelsneeded = NULL;
int piointerrupt = 0;
uint8_t nextline[4] = {0};
static int pioinuse = 99;
extern bool PIO2, PIO1, PIO0;
extern void on_pwm_wrap(void);
PIO pioi2s;
uint8_t i2ssm;
// #if defined( PICOMITEVGA) && !defined(HDMI)
#include "PicoMiteI2S.pio.h"
// #endif
#ifdef rp2350
// ------------ DMA IRQ handler ------------
static void __not_in_flash_func(dma_line_complete_irq)(void)
{
        // acknowledge interrupt
        dma_hw->ints0 = 1u << g_dma_chan;

        // advance line index
        g_index++;
        if (g_index >= g_N)
                g_index = 0;

        // next line address
        uint32_t src_addr = g_Tadd[g_index];

        // write directly to al3_read_addr_trig to restart DMA safely
        dma_hw->ch[g_dma_chan].al3_read_addr_trig = src_addr;
}
void setup_dma_pio_lines(
    PIO pio, uint sm,
    uint dma_chan,
    const uint32_t *Tadd, uint32_t N,
    uint32_t M)
{

        g_pio = pio;
        g_sm = sm;
        g_dma_chan = dma_chan;
        g_Tadd = Tadd;
        g_N = N;
        g_M = M;
        g_index = 0;

        // Configure DMA
        dma_channel_config c = dma_channel_get_default_config(dma_chan);
        channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
        channel_config_set_read_increment(&c, true);
        channel_config_set_write_increment(&c, false);
        channel_config_set_dreq(&c, pio_get_dreq(pio, sm, true));
        channel_config_set_high_priority(&c, true);
        volatile void *pio_fifo = &pio->txf[sm];

        dma_channel_configure(
            dma_chan, &c,
            pio_fifo,
            (const void *)Tadd[0],
            M,
            false);

        dma_channel_set_irq0_enabled(dma_chan, true);
        irq_set_exclusive_handler(DMA_IRQ_0, dma_line_complete_irq);
        irq_set_priority(DMA_IRQ_0, 0); // highest priority
        irq_set_enabled(DMA_IRQ_0, true);

        //        pio_sm_set_enabled(pio, sm, true);

        // start first line
        dma_hw->ch[dma_chan].al3_read_addr_trig = (uint32_t)Tadd[0];
}

#endif
static inline uint32_t pio_sm_calc_wrap(uint wrap_target, uint wrap)
{
        uint32_t calc = 0;
        //    valid_params_if(PIO, wrap < PIO_INSTRUCTION_COUNT);
        //    valid_params_if(PIO, wrap_target < PIO_INSTRUCTION_COUNT);
        return (calc & ~(PIO_SM0_EXECCTRL_WRAP_TOP_BITS | PIO_SM0_EXECCTRL_WRAP_BOTTOM_BITS)) |
               (wrap_target << PIO_SM0_EXECCTRL_WRAP_BOTTOM_LSB) |
               (wrap << PIO_SM0_EXECCTRL_WRAP_TOP_LSB);
}
int calcsideanddelay(char *p, int sidepins, int maxdelaybits)
{
        int data = 0;
        char *pp;
        if ((pp = fstrstr(p, "side ")))
        {
                pp += 5;
                skipspace(pp);
                char *ss = pp;
                char save = 0;
                if ((*ss >= '0' && *ss <= '9') || *ss == '&')
                {
                        char *ppp = ss;
                        if (*ss == '&')
                        {
                                if (!(mytoupper(ss[1]) == 'B' || mytoupper(ss[1]) == 'H' || mytoupper(ss[1]) == 'O'))
                                        SyntaxError();
                                ;
                                ppp += 2;
                        }
                        while (*ppp >= '0' && *ppp <= '9' && *ppp)
                        {
                                ppp++;
                        }
                        if (*ppp)
                        {
                                save = *ppp;
                                *ppp = ',';
                        }
                        data = (int)(getint((unsigned char *)ss, 0, ((1 << sidepins) - 1)) << (8 + maxdelaybits));
                        if (sideopt)
                                data |= 0x1000;
                        *ppp = save;
                }
                else
                        SyntaxError();
                ;
        }
        if ((pp = fstrstr(p, "[")))
        {
                pp++;
                char *s = strstr(pp, "]");
                *s = ' ';
                data |= (getint((unsigned char *)pp, 0, (1 << maxdelaybits) - 1)) << 8;
        }
        return data;
}
int getirqnum(char *p)
{
        int data = 0;
        char *pp = p;
        int rel = 0;
#ifdef rp2350
        int prev = 0, next = 0;
#endif
        skipspace(pp);
        char *ppp = pp;
        char save = 0;
        while (*ppp >= '0' && *ppp <= '9' && *ppp)
        {
                ppp++;
        }
        if (*ppp)
        {
                save = *ppp;
                *ppp = ',';
        }
        data = (int)getint((unsigned char *)pp, 0, 7);
        if (*ppp == ',')
                *ppp = save;
        if ((pp = fstrstr(p, " rel")) && (pp[4] == 0 || pp[4] == ' ' || pp[4] == ';'))
                rel = 1;
#ifdef rp2350
        if ((pp = fstrstr(p, " prev")) && (pp[5] == 0 || pp[5] == ' ' || pp[5] == ';'))
                prev = 1;
        if ((pp = fstrstr(p, " next")) && (pp[5] == 0 || pp[5] == ' ' || pp[5] == ';'))
                next = 1;
        if (next)
                data |= 0b11;
        if (prev)
                data |= 0b01;
#endif
        if (rel)
        {
                data |= 0x10;
        }
        return data;
}
void startPIO(PIO pio, int sm)
{
        pio_sm_set_enabled(pio, sm, false);
        pio_sm_clear_fifos(pio, sm);
        pio_sm_restart(pio, sm);
        pio_sm_clkdiv_restart(pio, sm);
        pio_sm_exec(pio, sm, pio_encode_out(pio_null, 32));
        pio_sm_set_enabled(pio, sm, true);
}
void syncPIO(int pio, int my, int prev, int next)
{
        uint32_t mask = (my << 8); // define the statemachines to be synched in the current PIO
        if (prev)
        {
                mask |= (1 << 26);
                mask |= (prev << 16);
        }
        if (next)
        {
                mask |= (1 << 26);
                mask |= (next << 20);
        }
        // The reference PIO must be the one whose CTRL is written: my<<8 restarts
        // that block's own dividers, and the prev/next masks are resolved relative
        // to it (prev = next lower block, wrapping to the highest; next = the
        // higher one, wrapping to PIO0). PIO_INSTANCE() derives the block address
        // from the number, so this needs no per-PIO branch and no rp2350 guard.
        // Previously pio == 1 wrote pio0_hw, which on RP2350 made "prev" resolve
        // to PIO2 rather than PIO0, and on RP2040 restarted PIO0's dividers
        // instead of PIO1's (RP2040 has no NEXTPREV bits at all).
        hw_set_bits(&PIO_INSTANCE(pio)->ctrl, mask);
        return;
}
void configurePIO(PIO pio, int sm, int clock,
                  int startaddress, int base,
                  int sidesetbase, int sidesetno, int sidesetout, int setbase, int setno, int setout,
                  int outbase, int outno, int outout, int inbase,
                  int jmppin, int wraptarget, int wrap, int sideenable, int sidepindir,
                  int pushthreshold, int pullthreshold, int autopush, int autopull, int inshiftdir, int outshiftdir,
                  int joinrxfifo, int jointxfifo
#ifdef rp2350
                  ,
                  int joinrxfifoget, int joinrxfifoput
#endif
)
{

#ifdef PIODIAG
        MMPrintString(pio == pio0 ? "pio0" : pio == pio1 ? "pio1"
                                                         : "pio2");
        PIntComma(sm);
        PIntComma(clock);
        PIntComma(startaddress);
        PIntComma(base);
        PIntComma(sidesetbase);
        PIntComma(sidesetno);
        PIntComma(sidesetout);
        PIntComma(setbase);
        PIntComma(setno);
        PIntComma(setout);
        PIntComma(outbase);
        PIntComma(outno);
        PIntComma(outout);
        PIntComma(inbase);
        PIntComma(jmppin);
        PIntComma(wraptarget);
        PIntComma(wrap);
        PIntComma(sideenable);
        PIntComma(sidepindir);
        PIntComma(pushthreshold);
        PIntComma(pullthreshold);
        PIntComma(autopush);
        PIntComma(autopull);
        PIntComma(inshiftdir);
        PIntComma(outshiftdir);
        PIntComma(joinrxfifo);
        PIntComma(jointxfifo);
        PIntComma(joinrxfifoget);
        PIntComma(joinrxfifoput);
        PRet();
#endif
#ifdef rp2350
        base = pio_get_gpio_base(pio);
#endif
        pio_set_gpio_base(pio, base);
        pio_sm_config cfg = pio_get_default_sm_config();
        sm_config_set_in_pin_base(&cfg, inbase);
        if (jointxfifo)
                sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_TX);
        if (joinrxfifo)
                sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_RX);
        if (outno)
                sm_config_set_out_pins(&cfg, outbase, outno);
        if (sidesetno)
        {
                sm_config_set_sideset_pins(&cfg, sidesetbase);
                sm_config_set_sideset(&cfg, sidesetno + sideenable, sideenable, sidepindir);
        }
        if (setno)
        {
                sm_config_set_set_pin_base(&cfg, setbase);
                sm_config_set_set_pin_count(&cfg, setno);
        }
        if (jmppin >= 0)
                sm_config_set_jmp_pin(&cfg, jmppin);
        sm_config_set_wrap(&cfg, wraptarget, wrap);
        sm_config_set_in_shift(&cfg, inshiftdir, autopush, pushthreshold);
        sm_config_set_out_shift(&cfg, outshiftdir, autopull, pullthreshold);
#ifdef rp2350
        if (joinrxfifoget && !joinrxfifoput)
                sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_TXGET);
        if (!joinrxfifoput && joinrxfifoput)
                sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_TXPUT);
        if (joinrxfifoput && joinrxfifoput)
                sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_PUTGET);
#endif
        sm_config_set_clkdiv(&cfg, (Option.CPU_Speed * 1000.0f) / clock);
        pio_sm_set_config(pio, sm, &cfg);
        pio_sm_init(pio, sm, startaddress, &cfg);
        if (sidesetout && sidesetno)
                pio_sm_set_consecutive_pindirs(pio, sm, sidesetbase, sidesetno, true);
        if (setout && setno)
                pio_sm_set_consecutive_pindirs(pio, sm, setbase, setno, true);
        if (outout && outno)
                pio_sm_set_consecutive_pindirs(pio, sm, outbase, outno, true);
}
void pio_init(int pior, int sm, uint32_t pinctrl, uint32_t execctrl, uint32_t shiftctrl, int start, float clock, bool sideout, bool setout, bool outout)
{
        pio_sm_config cfg = pio_get_default_sm_config();
#ifdef rp2350
        PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
        PIO pio = (pior == 0 ? pio0 : pio1);
#endif
        sm_config_set_clkdiv(&cfg, (Option.CPU_Speed * 1000.0f) / clock);
        int sidebase = (pinctrl & 0b111110000000000) >> 10;
        int setbase = (pinctrl & 0b1111100000) >> 5;
        int outbase = (pinctrl & 0b11111);
        int sidecount = (pinctrl & 0xE0000000) >> 29;
        int setcount = (pinctrl & 0x1C000000) >> 26;
        int outcount = (pinctrl & 0x3F00000) >> 20;
        //        int inbase=(pinctrl & 0xF8000)>>15;
        int opt = (execctrl >> 30) & 1;
        cfg.execctrl = execctrl;
        cfg.shiftctrl = shiftctrl;
        cfg.pinctrl = pinctrl;
#ifdef rp2350
        for (int i = 1; i < (rp2350a ? 44 : NBRPINS); i++)
        {
#else
        for (int i = 1; i < (NBRPINS); i++)
        {
#endif
                if (CheckPin(i, CP_NOABORT | CP_IGNORE_INUSE | CP_IGNORE_RESERVED))
                { // don't reset invalid or boot reserved pins
                        gpio_set_input_enabled(PinDef[i].GPno, true);
                }
        }
#ifdef rp2350
        cfg.pinhi = 0xFFF07C1F;
#endif
        pio_sm_set_config(pio, sm, &cfg);
        pio_sm_init(pio, sm, start, &cfg);
        if (sidecount && sideout)
                pio_sm_set_consecutive_pindirs(pio, sm, sidebase, sidecount - opt, true);
        if (outcount && outout)
                pio_sm_set_consecutive_pindirs(pio, sm, outbase, outcount, true);
        if (setcount && setout)
                pio_sm_set_consecutive_pindirs(pio, sm, setbase, setcount, true);
}
int checkblock(char *p)
{
        int data = 0;
        char *pp;
        if ((pp = fstrstr(p, "IFFULL")))
        {
                if (!(pp[6] == ' ' || pp[6] == 0))
                        SyntaxError();
                ;
                data = 0b1000000;
        }
        if ((pp = fstrstr(p, "NOBLOCK")))
        {
                if (!(pp[7] == ' ' || pp[7] == 0))
                        SyntaxError();
                ;
                return data;
        }
        if ((pp = fstrstr(p, "BLOCK")))
        {
                if (!(pp[5] == ' ' || pp[5] == 0))
                        SyntaxError();
                ;
                data = 0b100000;
        }
        return data;
}
extern uint I2SOff;
extern void start_vga_i2s(void);
extern void start_i2s(int pio, int sm);

void start_i2s(int pior, int sm)
{
        if (!Option.audio_i2s_bclk)
                return;
        i2ssm = sm;
#ifdef rp2350
        pioi2s = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
        pioi2s = (pior == 0 ? pio0 : pio1);
#endif
#if defined(CYW43_ON_BOARD)
        /* I2S shares the CYW43 radio's PIO block. The radio's SM is claimed
           through the SDK, which hands out the lowest unclaimed SM - including
           to a second bus start after a failed one - so claim this one too. */
        if (!pio_sm_is_claimed(pioi2s, sm))
                pio_sm_claim(pioi2s, sm);
#endif
#if !defined(PICOMITEVGA) || defined(HDMI)
#ifdef rp2350
        if (PinDef[Option.audio_i2s_bclk].GPno + 1 > 31 || PinDef[Option.audio_i2s_data].GPno > 31)
                pio_set_gpio_base(pioi2s, 16);
#endif
        I2SOff = pio_add_program(pioi2s, &i2s_program);

#endif
        gpio_set_input_enabled(PinDef[Option.audio_i2s_data].GPno, true);
        gpio_set_input_enabled(PinDef[Option.audio_i2s_bclk].GPno, true);
        gpio_set_input_enabled(PinDef[Option.audio_i2s_bclk].GPno + 1, true);
#ifdef rp2350
        gpio_set_function(PinDef[Option.audio_i2s_bclk].GPno, pior == 0 ? GPIO_FUNC_PIO0 : (pior == 1 ? GPIO_FUNC_PIO1 : GPIO_FUNC_PIO2));
        gpio_set_function(PinDef[Option.audio_i2s_data].GPno, pior == 0 ? GPIO_FUNC_PIO0 : (pior == 1 ? GPIO_FUNC_PIO1 : GPIO_FUNC_PIO2));
        gpio_set_function(PinDef[Option.audio_i2s_bclk].GPno + 1, pior == 0 ? GPIO_FUNC_PIO0 : (pior == 1 ? GPIO_FUNC_PIO1 : GPIO_FUNC_PIO2));
#else
        gpio_set_function(PinDef[Option.audio_i2s_bclk].GPno, pior == 0 ? GPIO_FUNC_PIO0 : GPIO_FUNC_PIO1);
        gpio_set_function(PinDef[Option.audio_i2s_data].GPno, pior == 0 ? GPIO_FUNC_PIO0 : GPIO_FUNC_PIO1);
        gpio_set_function(PinDef[Option.audio_i2s_bclk].GPno + 1, pior == 0 ? GPIO_FUNC_PIO0 : GPIO_FUNC_PIO1);
#endif
        ExtCfg(Option.audio_i2s_bclk, EXT_BOOT_RESERVED, 0);
        ExtCfg(Option.audio_i2s_data, EXT_BOOT_RESERVED, 0);
        ExtCfg(PINMAP[PinDef[Option.audio_i2s_bclk].GPno + 1], EXT_BOOT_RESERVED, 0);

        // prepare default PIO program config
        pio_sm_config cfg = i2s_program_get_default_config(I2SOff);

        // map state machine's OUT and MOV pins
        sm_config_set_out_pins(&cfg, PinDef[Option.audio_i2s_data].GPno, 1);

        // set sideset pins (BCLK and LCLK)
        sm_config_set_sideset_pins(&cfg, PinDef[Option.audio_i2s_bclk].GPno);
        sm_config_set_sideset(&cfg, 2, false, false);

        // join FIFO to send only
        sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_TX);

        // PIO clock divider
        float clockdiv = (Option.CPU_Speed * 1000.0f) / (float)(44100 * 128);
        //        pio_sm_set_clkdiv(pioi2s,i2ssm,clockdiv);
        sm_config_set_clkdiv(&cfg, clockdiv);
        sm_config_set_out_shift(&cfg, false, false, false);
        sm_config_set_in_shift(&cfg, false, false, false);

        // initialize state machine
        pio_sm_init(pioi2s, sm, I2SOff, &cfg);
        pio_sm_set_consecutive_pindirs(pioi2s, sm, PinDef[Option.audio_i2s_data].GPno, 1, true);
        pio_sm_set_consecutive_pindirs(pioi2s, sm, PinDef[Option.audio_i2s_bclk].GPno, 2, true);
        pio_sm_set_enabled(pioi2s, sm, true);

        AUDIO_SLICE = Option.AUDIO_SLICE;
        AUDIO_WRAP = (Option.CPU_Speed * 10) / 441 - 1;
        pwm_set_wrap(AUDIO_SLICE, AUDIO_WRAP);
        pwm_clear_irq(AUDIO_SLICE);
        irq_set_exclusive_handler(PWM_IRQ_WRAP, on_pwm_wrap);
        irq_set_enabled(PWM_IRQ_WRAP, true);
        irq_set_priority(PWM_IRQ_WRAP, 255);
        pwm_set_enabled(AUDIO_SLICE, true);
        if (pior == 2)
                PIO2 = false;
        else if (pior == 1)
                PIO1 = false;
        else
                PIO0 = false;
}
#if CYW43_PIN_WL_DYNAMIC
#include "pico/cyw43_driver.h"
/* OPTION CYW43 PINS. The radio's WL_ON, WL_D, WL_CS and WL_CLK as GP numbers:
   the board's own (Pico 2 W), or the option's once ReserveCYW43Pins() has
   accepted them at boot. WL_D carries data both ways and the chip's
   interrupt, so it is the SDK's DATA_OUT, DATA_IN and HOST_WAKE at once. */
uint8_t cyw43_gp[4] = {CYW43_DEFAULT_PIN_WL_REG_ON, CYW43_DEFAULT_PIN_WL_DATA_OUT, CYW43_DEFAULT_PIN_WL_CS, CYW43_DEFAULT_PIN_WL_CLOCK};
const char *cyw43_pins_refused;

/* The rules a set of CYW43 pins (GP numbers, in cyw43_gp[] order) must meet
   beyond each pin being free: NULL if it can be used, else why not. WL_D and
   WL_CLK are PIO pins, and I2S audio shares the radio's PIO, so they and the
   I2S pins must all fit one PIO GPIO window, GP0-31 or GP16-47. */
const char *CheckCYW43Pins(const int gp[4])
{
        for (int i = 0; i < 4; i++)
                for (int j = i + 1; j < 4; j++)
                        if (gp[i] == gp[j])
                                return "The same pin is given twice";
        uint64_t map = ((uint64_t)1 << gp[1]) | ((uint64_t)1 << gp[3]);
        if ((map & (uint64_t)0xFFFF) && (map & (uint64_t)0xFFFF00000000))
                return "WL_D and WL_CLK must both be in GP0-31 or both in GP16-47";
        if (Option.audio_i2s_bclk)
        {
                map |= (uint64_t)1 << PinDef[Option.audio_i2s_data].GPno;
                map |= (uint64_t)1 << PinDef[Option.audio_i2s_bclk].GPno;
                map |= (uint64_t)1 << (PinDef[Option.audio_i2s_bclk].GPno + 1);
                if ((map & (uint64_t)0xFFFF) && (map & (uint64_t)0xFFFF00000000))
                        return "I2S, WL_D and WL_CLK pins must all be in GP0-31 or GP16-47"; // < MAXERRMSG
        }
        return NULL;
}

/* Boot, at the end of InitReservedIO(): take the saved OPTION CYW43 PINS if
   they are still valid and free of the other options' pins (OPTION DISK LOAD
   doesn't check them), else stay on the board's own and say why after the
   banner. Then reserve the four, so nothing can drive them. */
void ReserveCYW43Pins(void)
{
        if (Option.CYW43_ON)
        {
                int pin[4] = {Option.CYW43_ON, Option.CYW43_D, Option.CYW43_CS, Option.CYW43_CLK}, gp[4];
                for (int i = 0; i < 4 && !cyw43_pins_refused; i++)
                {
                        if (IsInvalidPin(pin[i]) || !CheckPin(pin[i], CP_NOABORT))
                                cyw43_pins_refused = "a pin is invalid or in use by another option";
                        else
                                gp[i] = PinDef[pin[i]].GPno;
                }
                if (!cyw43_pins_refused)
                        cyw43_pins_refused = CheckCYW43Pins(gp);
                if (!cyw43_pins_refused)
                        for (int i = 0; i < 4; i++)
                                cyw43_gp[i] = gp[i];
        }
#if defined(PICOMITEPC3) || defined(PICOMITEPICOCALC)
        if (!PC3_RADIO_USED) /* OPTION RADIO NONE: the chip is never started and its pins are ordinary I/O */
                return;
#endif
        for (int i = 0; i < 4; i++)
                if (CheckPin(PINMAP[cyw43_gp[i]], CP_NOABORT))
                        ExtCfg(PINMAP[cyw43_gp[i]], EXT_BOOT_RESERVED, 0);
}

/* PIO2 is shared by the CYW43 radio and, if configured, I2S audio. Its GPIO
   window (GPIOBASE: GP0-31 or GP16-47) belongs to the whole block, and the
   SDK refuses to move it once a program is loaded, so it is chosen here, at
   boot before either program loads, from both sets of pins. Recording the
   radio's pins in piomap[2] also makes OPTION AUDIO I2S refuse I2S pins that
   the radio's window can't reach. The radio's pins are handed to the SDK
   here too: before any cyw43_arch_init(), which attaches the host-wake
   interrupt to whatever WL_D is at that moment. */
void InitCYW43PIO(void)
{
        uint pins[CYW43_PIN_INDEX_WL_COUNT];
        piomap[2] = 0;
#if defined(PICOMITEPC3) || defined(PICOMITEPICOCALC)
        if (PC3_RADIO_USED) /* OPTION RADIO NONE: no radio on PIO2, so I2S alone chooses its window */
#endif
        {
                pins[CYW43_PIN_INDEX_WL_REG_ON] = cyw43_gp[0];
                pins[CYW43_PIN_INDEX_WL_DATA_OUT] = pins[CYW43_PIN_INDEX_WL_DATA_IN] = pins[CYW43_PIN_INDEX_WL_HOST_WAKE] = cyw43_gp[1];
                pins[CYW43_PIN_INDEX_WL_CS] = cyw43_gp[2];
                pins[CYW43_PIN_INDEX_WL_CLOCK] = cyw43_gp[3];
                cyw43_set_pins_wl(pins);
                piomap[2] = ((uint64_t)1 << cyw43_gp[1]) | ((uint64_t)1 << cyw43_gp[3]);
        }
        if (Option.audio_i2s_bclk)
        {
                piomap[2] |= (uint64_t)1 << PinDef[Option.audio_i2s_data].GPno;
                piomap[2] |= (uint64_t)1 << PinDef[Option.audio_i2s_bclk].GPno;
                piomap[2] |= (uint64_t)1 << (PinDef[Option.audio_i2s_bclk].GPno + 1);
        }
        pio_set_gpio_base(pio2, (piomap[2] & (uint64_t)0xFFFF00000000) ? 16 : 0);
}

#include "pico/cyw43_arch.h"
static bool cyw43_failed;

/* The radio didn't start - wrong OPTION CYW43 PINS, or no radio. The
   driver's own shutdown skips the bus when it never came up, which leaves
   the PIO state machine and the two DMA channels the attempt claimed, so
   they are released here. The four pins go back to inputs: they may not be
   the radio's at all. */
void CYW43Failed(void)
{
        cyw43_ll_deinit(&cyw43_state.cyw43_ll);
        for (int i = 0; i < 4; i++)
                gpio_init(cyw43_gp[i]);
        cyw43_failed = true;
}

/* After cyw43_arch_init(), which doesn't touch the chip (for Bluetooth
   either: the firmware loads at the first HCI power-on): a radio that isn't
   on its pins would only fail at its first use - for WiFi again at every use
   (the heartbeat LED each second), each a 70 ms power cycle that claims
   another PIO state machine and two more DMA channels. So bring it up now,
   once, LED off - the work its first use would do anyway; if it doesn't
   answer, shut the driver down for good. */
bool CYW43Responds(void)
{
        if (cyw43_gpio_set(&cyw43_state, CYW43_WL_GPIO_LED_PIN, false) == 0)
                return true;
        cyw43_arch_deinit();
        CYW43Failed();
        return false;
}

void CYW43Report(void)
{
        if (cyw43_failed)
        {
                char buff[96];
                sprintf(buff, "CYW43 radio failed to start on GP%d,GP%d,GP%d,GP%d (OPTION CYW43 PINS)\r\n",
                        cyw43_gp[0], cyw43_gp[1], cyw43_gp[2], cyw43_gp[3]);
                MMPrintString(buff);
        }
}
#ifdef PICOMITEPICOCALC
/* PicoMitePicoCalc (Peter, 3 December 2026): the module in the PicoCalc is told by where its radio answers, and
   a module without one gets OPTION RADIO NONE (as the PC3 build gives the PC2): its four pins are then ordinary
   I/O and the heartbeat is GP25. The Pimoroni Pico Plus 2 W has the radio on the SDK's pins (GP23, GP24, GP25,
   GP29: OPTION CYW43 PINS DEFAULT, saved as 0s), the Waveshare RP2350B-Plus-W on GP36-GP39. Called at boot
   after the radio was tried; nothing to do unless it failed. On the default pins: the Waveshare's are saved and
   the board restarts to try them (the audio moves to GP40/GP41 with them, below). On any other pins: OPTION RADIO NONE is saved (with the default pins back if
   they were the Waveshare's, so that OPTION RADIO WEB starts again from the first), the pins this boot
   reserved for the radio are freed and the boot goes on as with NONE. So at most one restart. */
void PicoCalcRadioMissing(void)
{
        char buff[96];
        if (!cyw43_failed)
                return;
        if (!Option.CYW43_ON)
        {
                Option.CYW43_ON = PINMAP[36];
                Option.CYW43_D = PINMAP[37];
                Option.CYW43_CS = PINMAP[38];
                Option.CYW43_CLK = PINMAP[39];
                /* and the PicoCalc's audio with them: the Waveshare's header has GP40/GP41 where a Pico's has
                   GP26/GP27 (the PICOCALC preset's) */
                if (Option.AUDIO_L == PINMAP[26] && Option.AUDIO_R == PINMAP[27])
                {
                        Option.AUDIO_L = PINMAP[40];
                        Option.AUDIO_R = PINMAP[41];
                        Option.AUDIO_SLICE = PinDef[PINMAP[40]].slice & 0xf; /* (as checkslice: GP40/GP41 are 8A/8B) */
                }
                SaveOptions();
                sprintf(buff, "No radio on GP%d,GP%d,GP%d,GP%d: trying GP36,GP37,GP38,GP39\r\n", cyw43_gp[0], cyw43_gp[1],
                        cyw43_gp[2], cyw43_gp[3]);
                MMPrintString(buff);
                uSec(100000);
                SoftReset(SOFT_RESET);
        }
        if (Option.CYW43_ON == PINMAP[36] && Option.CYW43_D == PINMAP[37] && Option.CYW43_CS == PINMAP[38] &&
            Option.CYW43_CLK == PINMAP[39])
                Option.CYW43_ON = Option.CYW43_D = Option.CYW43_CS = Option.CYW43_CLK = 0;
        Option.Radio = RADIO_WIFI_OFF | RADIO_BT_OFF;
        SaveOptions();
        sprintf(buff, "No radio on GP%d,GP%d,GP%d,GP%d: OPTION RADIO NONE\r\n", cyw43_gp[0], cyw43_gp[1], cyw43_gp[2],
                cyw43_gp[3]);
        MMPrintString(buff);
        cyw43_failed = false; /* (said here, not by CYW43Report) */
        for (int i = 0; i < 4; i++)
                if (ExtCurrentConfig[PINMAP[cyw43_gp[i]]] == EXT_BOOT_RESERVED)
                        ExtCurrentConfig[PINMAP[cyw43_gp[i]]] = EXT_NOT_CONFIG;
        if (!Option.NoHeartbeat && ExtCurrentConfig[PINMAP[PC3_HEARTBEAT_GP]] == EXT_NOT_CONFIG)
        { /* the heartbeat on GP25, as the boot does with NONE (PicoMite.c) */
                gpio_init(PC3_HEARTBEAT_GP);
                gpio_set_dir(PC3_HEARTBEAT_GP, GPIO_OUT);
                ExtCurrentConfig[PINMAP[PC3_HEARTBEAT_GP]] = EXT_HEARTBEAT;
        }
}
#endif
#endif
int getGPpin(unsigned char *pinarg, int pio, int base)
{
        int pin;
        pin = getpinarg(pinarg);
        if ((ExtCurrentConfig[pin] == EXT_PIO0_OUT && pio != 0) ||
            (ExtCurrentConfig[pin] == EXT_PIO1_OUT && pio != 1)
#ifdef rp2350
            || (ExtCurrentConfig[pin] == EXT_PIO2_OUT && pio != 2)
#endif
            || ExtCurrentConfig[pin] == EXT_BOOT_RESERVED)
                error("Pin in use");
        if (PinDef[pin].GPno < base || PinDef[pin].GPno > base + 31)
                error("Pin out of range for base %", base); // (the base was missing: issue #111)
        return PinDef[pin].GPno;
}

/*  @endcond */
// Return true if a user PIO state machine is currently running. The PIO0/PIO1/
// PIO2 flags are true only for PIOs available to MMBasic; every internal user
// (I2S audio sets its flag false in start_i2s(); cyw43 and VGA/HDMI are
// statically false) hides its PIO, so any enabled SM on a still-"true" PIO must
// be a user program (custom PIO, WS2812/BITSTREAM, etc.). Used to block a
// runtime CPU-speed change, which would silently corrupt user PIO timing - the
// clkdiv was computed by the user's program and cannot be re-derived.
bool UserPIOActive(void)
{
        if (PIO0 && (pio0->ctrl & 0xfu))
                return true;
        if (PIO1 && (pio1->ctrl & 0xfu))
                return true;
#ifdef rp2350
        if (PIO2 && (pio2->ctrl & 0xfu))
                return true;
#endif
        return false;
}
void MIPS16 cmd_pio(void)
{
        unsigned char *tp;
#ifdef rp2350
        int dims[MAXDIM] = {0};
#else
        short dims[MAXDIM] = {0};
#endif
        tp = checkstring(cmdline, (unsigned char *)"EXECUTE");
        if (tp)
        {
                int i;
                getcsargs(&tp, (MAX_ARG_COUNT * 2) - 1);
                if ((argc & 0x01) == 0)
                        SyntaxError();
                ;
                if (argc < 5)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int sm = getint(argv[2], 0, 3);
                for (i = 4; i < argc; i += 2)
                {
                        pio_sm_exec(pio, sm, getint(argv[i], 0, 65535));
                }
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"WRITE");
        if (tp)
        {
                int i = 6;
                getcsargs(&tp, (MAX_ARG_COUNT * 2) - 1);
                if ((argc & 0x01) == 0)
                        SyntaxError();
                ;
                if (argc < 5)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int sm = getint(argv[2], 0, 3);
                int count = getint(argv[4], 0, MAX_ARG_COUNT - 3);
                while (count--)
                {
                        pio_sm_put_blocking(pio, sm, getint(argv[i], 0, (int64_t)0xFFFFFFFF));
                        i += 2;
                }
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"DMA RX");
        if (tp)
        {
                getcsargs(&tp, 13);
                if (checkstring(argv[0], (unsigned char *)"OFF"))
                {
                        dma_hw->abort = ((1u << dma_rx_chan2) | (1u << dma_rx_chan));
                        if (dma_channel_is_busy(dma_rx_chan))
                                dma_channel_abort(dma_rx_chan);
                        if (dma_channel_is_busy(dma_rx_chan2))
                                dma_channel_abort(dma_rx_chan2);
                        return;
                }
                if (DMAinterruptRX || dma_channel_is_busy(dma_rx_chan) || dma_channel_is_busy(dma_rx_chan2))
                {
                        dma_hw->abort = ((1u << dma_rx_chan2) | (1u << dma_rx_chan));
                        if (dma_channel_is_busy(dma_rx_chan))
                                dma_channel_abort(dma_rx_chan);
                        if (dma_channel_is_busy(dma_rx_chan2))
                                dma_channel_abort(dma_rx_chan2);
                }
                if (argc < 7)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int sm = getint(argv[2], 0, 3);
                dma_rx_pio = pior;
                dma_rx_sm = sm;
                /* Unsigned (Gerad, 7.00.00 review C7): as an int, a count of &H20000000 or more shifted by the
                   transfer size passed the array test below as negative or 0, and the DMA wrote past the array. Any
                   count stays allowed - a ring, or a transfer size of 1, never leaves the array, whatever the count
                   (the logic analyser's long captures) - except that on the RP2350 the top 4 bits are the count's
                   mode: &HFFFFFFFF is endless, and the others above &H0FFFFFFF are reserved or self-triggering. */
                uint32_t nbr = getint(argv[4], 0, 0xFFFFFFFF);
#ifdef rp2350
                if (nbr > 0x0FFFFFFF && nbr != 0xFFFFFFFF)
                        error("Count must be up to @H\\, or @H\\", '&', (int64_t)0x0FFFFFFF, '&', (int64_t)0xFFFFFFFF); // (& is a float in error())
#endif
                uint32_t s_nbr = nbr;
                static uint32_t *a1int = NULL;
                int64_t *aint = NULL;
                int toarraysize = parseintegerarray(argv[6], &aint, 4, 1, dims, true, NULL);
                RequireGlobal(aint); // DMA uses it after the command returns
                a1int = (uint32_t *)aint;
                if (argc >= 9 && *argv[8])
                {
                        if (nbr == 0)
                                error("Interrupt incopmpatible with continuous running");
                        DMAinterruptRX = (char *)GetIntAddress(argv[8]);
                        IntReady.poll |= INT_POLL_SCAN;
                }
                int dmasize = DMA_SIZE_32;
                if (argc >= 11 && *argv[10])
                {
                        dmasize = getinteger(argv[10]);
                        if (!(dmasize == 8 || dmasize == 16 || dmasize == 32))
                                error("Invalid transfer size");
                        if (dmasize == 8)
                                dmasize = DMA_SIZE_8;
                        else if (dmasize == 16)
                                dmasize = DMA_SIZE_16;
                        else if (dmasize == 32)
                                dmasize = DMA_SIZE_32;
                }
                dma_channel_config c = dma_channel_get_default_config(dma_rx_chan);
                channel_config_set_read_increment(&c, false);
                channel_config_set_transfer_data_size(&c, dmasize);
                // pio_get_dreq() derives the PIO number from the instance address and
                // the SDK static_asserts the DREQ layout, PIO 2 included, so it needs
                // no special case here (it yields 20 + sm for PIO 2 RX).
                channel_config_set_dreq(&c, pio_get_dreq(pio, sm, false));
                if (argc == 13)
                {
                        int size = getinteger(argv[12]);
                        if (!(size == 1 || size == 2 || size == 4 || size == 8 || size == 16 || size == 32 || size == 64 || size == 128 || size == 256 || size == 512 || size == 1024 || size == 2048 || size == 4096 || size == 8192 || size == 16384 || size == 32768))
                                error("Not power of 2");
                        if (size != 1)
                        {
                                int i = 0, j = size;
                                if (((uint32_t)a1int & (j - 1)) && nbr == 0)
                                        error("Data alignment error");
                                while (j >>= 1)
                                        i++;
                                i += dmasize;
                                if ((1 << i) > (toarraysize * 8))
                                        StandardError(17);
                                /* With a count the DMA's own ring is used (below), and it wraps on a boundary of its
                                   size in bytes: an array not aligned to that was written from the boundary below it,
                                   in whatever was there. Arrays are on 256-byte heap pages, so a ring over 256 bytes
                                   needs PIO MAKE RING BUFFER, as the manual says. (A count of 0 restarts the DMA at
                                   the array each time instead.) */
                                if (s_nbr != 0 && ((uint32_t)a1int & ((1u << i) - 1)))
                                        error("Data alignment error");
                                if (nbr == 0)
                                {
                                        nbr = size;
                                        dma_channel_config c2 = dma_channel_get_default_config(dma_rx_chan2); // Get configurations for control channel
                                        channel_config_set_transfer_data_size(&c2, DMA_SIZE_32);              // Set control channel data transfer size to 32 bits
                                        channel_config_set_read_increment(&c2, false);                        // Set control channel read increment to false
                                        channel_config_set_write_increment(&c2, false);                       // Set control channel write increment to false
                                        channel_config_set_dreq(&c2, 0x3F);
                                        dma_channel_configure(dma_rx_chan2,
                                                              &c2,
                                                              &dma_hw->ch[dma_rx_chan].al2_write_addr_trig,
                                                              &a1int,
                                                              1,
                                                              false); // Configure control channel
                                }
                                if (s_nbr != 0)
                                        channel_config_set_ring(&c, true, i);
                                channel_config_set_write_increment(&c, true);
                        }
                        else
                                channel_config_set_write_increment(&c, false);
                }
                else
                {
                        if (((uint64_t)nbr << dmasize) > (uint64_t)toarraysize * 8) // (64 bits: C7)
                                StandardError(17);
                        channel_config_set_write_increment(&c, true);
                }
                if (s_nbr == 0)
                        channel_config_set_chain_to(&c, dma_rx_chan2); // When this channel completes, it will trigger the channel indicated by chain_to
                dma_channel_configure(dma_rx_chan,
                                      &c,
                                      a1int,                      // Destination pointer
                                      &pio->rxf[sm],              // Source pointer
                                      nbr,                        // Number of transfers
                                      (s_nbr == 0 ? false : true) // Start immediately
                );
                if (s_nbr == 0)
                        dma_start_channel_mask(1u << dma_rx_chan2);
                pio_sm_restart(pio, sm);
                pio_sm_set_enabled(pio, sm, true);
                return;
        }

        tp = checkstring(cmdline, (unsigned char *)"DMA TX");
        if (tp)
        {
                getcsargs(&tp, 13);
                if (checkstring(argv[0], (unsigned char *)"OFF"))
                {
                        dma_hw->abort = ((1u << dma_tx_chan2) | (1u << dma_tx_chan));
                        if (dma_channel_is_busy(dma_tx_chan))
                                dma_channel_abort(dma_tx_chan);
                        if (dma_channel_is_busy(dma_tx_chan2))
                                dma_channel_abort(dma_tx_chan2);
                        return;
                }
                if (DMAinterruptTX || dma_channel_is_busy(dma_tx_chan) || dma_channel_is_busy(dma_tx_chan2))
                {
                        dma_hw->abort = ((1u << dma_tx_chan2) | (1u << dma_tx_chan));
                        if (dma_channel_is_busy(dma_tx_chan))
                                dma_channel_abort(dma_tx_chan);
                        if (dma_channel_is_busy(dma_tx_chan2))
                                dma_channel_abort(dma_tx_chan2);
                }
                if (argc < 7)
                        SyntaxError();

                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int sm = getint(argv[2], 0, 3);
                dma_tx_pio = pior;
                dma_tx_sm = sm;
                uint32_t nbr = getint(argv[4], 0, 0xFFFFFFFF);
#ifdef rp2350
                if (nbr > 0x0FFFFFFF && nbr != 0xFFFFFFFF) // (the top 4 bits are the RP2350's count mode: see DMA RX)
                        error("Count must be up to @H\\, or @H\\", '&', (int64_t)0x0FFFFFFF, '&', (int64_t)0xFFFFFFFF); // (& is a float in error())
#endif

                static uint32_t *a1int = NULL;
                int64_t *aint = NULL;
                int toarraysize = parseintegerarray(argv[6], &aint, 4, 1, dims, true, NULL);
                RequireGlobal(aint); // DMA uses it after the command returns
                a1int = (uint32_t *)aint;

                // Get optional size parameter (argc == 13)
                uint32_t size = 0;
                if (argc == 13)
                {
                        size = getinteger(argv[12]);
                }

                // Get optional transfer size (argc >= 11)
                int dmasize = DMA_SIZE_32;
                if (argc >= 11 && *argv[10])
                {
                        dmasize = getinteger(argv[10]);
                        if (!(dmasize == 8 || dmasize == 16 || dmasize == 32))
                                error("Invalid transfer size");
                        if (dmasize == 8)
                                dmasize = DMA_SIZE_8;
                        else if (dmasize == 16)
                                dmasize = DMA_SIZE_16;
                        else if (dmasize == 32)
                                dmasize = DMA_SIZE_32;
                }

                // Validate nbr/size combinations and set operation mode
                bool ring_mode = false;
                bool continuous_retrigger = false;

                if (nbr == 0 && size > 0)
                {
                        // Ring buffer mode: nbr=0, size specified
                        // Validate size is power of 2 (required for ring buffer)
                        if (!(size == 1 || size == 2 || size == 4 || size == 8 || size == 16 ||
                              size == 32 || size == 64 || size == 128 || size == 256 || size == 512 ||
                              size == 1024 || size == 2048 || size == 4096 || size == 8192 ||
                              size == 16384 || size == 32768))
                                error("Size must be power of 2 for ring buffer mode");
                        ring_mode = true;
                        nbr = size; // Transfer size equals ring size
                }
                else if (nbr > 0 && size == 0)
                {
                        // Single DMA transfer - no special flags needed
                }
                else if (nbr > 0 && size > 0)
                {
                        if (nbr == size)
                        {
                                // Continuous operation with retriggering
                                continuous_retrigger = true;
                        }
                        else
                        {
                                error("Incompatible transfer size");
                        }
                }
                else
                {
                        // nbr == 0 && size == 0
                        error("Must specify transfer count or size");
                }

                // Check for interrupt specification
                if (argc >= 9 && *argv[8])
                {
                        if (ring_mode || continuous_retrigger)
                                error("Interrupt incompatible with continuous running");
                        DMAinterruptTX = (char *)GetIntAddress(argv[8]);
                        IntReady.poll |= INT_POLL_SCAN;
                }

                // Validate buffer alignment and size
                if (continuous_retrigger)
                {
                        // Check alignment based on transfer size
                        uint32_t alignment = (1 << dmasize); // 1, 2, or 4 bytes
                        if ((uint32_t)a1int & (alignment - 1))
                                error("Data alignment error");

                        // Validate buffer is large enough
                        if (((uint64_t)nbr << dmasize) > (uint64_t)toarraysize * 8) // (64 bits: a count from &H40000000 wrapped - Gerad, C13)
                                StandardError(17);
                }
                else if (ring_mode)
                {
                        // Check ring buffer alignment - must align to ring size
                        uint32_t ring_bytes = size << dmasize;
                        if ((uint32_t)a1int & (ring_bytes - 1))
                                error("Data alignment error");

                        // Validate buffer is large enough for ring
                        if (ring_bytes > (toarraysize * 8))
                                StandardError(17);
                }
                else
                {
                        // Single transfer - validate buffer is large enough
                        if (((uint64_t)nbr << dmasize) > (uint64_t)toarraysize * 8) // (64 bits: a count from &H40000000 wrapped - Gerad, C13)
                                StandardError(17);
                }

                // Configure primary DMA channel
                dma_channel_config c = dma_channel_get_default_config(dma_tx_chan);
                channel_config_set_write_increment(&c, false);

                // As above: pio_get_dreq() handles PIO 2 (it yields 16 + sm for TX).
                channel_config_set_dreq(&c, pio_get_dreq(pio, sm, true));

                channel_config_set_transfer_data_size(&c, dmasize);

                if (ring_mode)
                {
                        // Ring buffer mode: read increment enabled, ring wrapping enabled, continuous operation
                        channel_config_set_read_increment(&c, true);

                        // Calculate ring size bits
                        int ring_size_bits = 0;
                        uint32_t temp_size = size;
                        while (temp_size >>= 1)
                                ring_size_bits++;
                        ring_size_bits += dmasize; // Adjust for transfer size

                        channel_config_set_ring(&c, false, ring_size_bits);
                        channel_config_set_chain_to(&c, dma_tx_chan2); // Chain to control channel for continuous operation

                        // Configure control channel for retriggering
                        dma_channel_config c2 = dma_channel_get_default_config(dma_tx_chan2);
                        channel_config_set_transfer_data_size(&c2, DMA_SIZE_32);
                        channel_config_set_read_increment(&c2, false);
                        channel_config_set_write_increment(&c2, false);
                        channel_config_set_dreq(&c2, 0x3F); // No pacing

                        dma_channel_configure(dma_tx_chan2,
                                              &c2,
                                              &dma_hw->ch[dma_tx_chan].al3_read_addr_trig,
                                              &a1int,
                                              1,
                                              false);

                        // Configure primary channel
                        dma_channel_configure(dma_tx_chan,
                                              &c,
                                              &pio->txf[sm],
                                              a1int,
                                              nbr,
                                              false); // Don't start yet

                        // Start control channel to trigger the sequence
                        dma_start_channel_mask(1u << dma_tx_chan2);
                }
                else if (continuous_retrigger)
                {
                        // Continuous retrigger mode: use control channel
                        channel_config_set_read_increment(&c, true);
                        channel_config_set_chain_to(&c, dma_tx_chan2);

                        // Configure control channel for retriggering
                        dma_channel_config c2 = dma_channel_get_default_config(dma_tx_chan2);
                        channel_config_set_transfer_data_size(&c2, DMA_SIZE_32);
                        channel_config_set_read_increment(&c2, false);
                        channel_config_set_write_increment(&c2, false);
                        channel_config_set_dreq(&c2, 0x3F); // No pacing

                        dma_channel_configure(dma_tx_chan2,
                                              &c2,
                                              &dma_hw->ch[dma_tx_chan].al3_read_addr_trig,
                                              &a1int,
                                              1,
                                              false);

                        // Configure primary channel
                        dma_channel_configure(dma_tx_chan,
                                              &c,
                                              &pio->txf[sm],
                                              a1int,
                                              nbr,
                                              false); // Don't start yet

                        // Start both channels
                        dma_start_channel_mask((1u << dma_tx_chan) | (1u << dma_tx_chan2));
                }
                else
                {
                        // Single transfer mode: read increment enabled, no chaining
                        channel_config_set_read_increment(&c, true);

                        dma_channel_configure(dma_tx_chan,
                                              &c,
                                              &pio->txf[sm],
                                              a1int,
                                              nbr,
                                              true); // Start immediately
                }

                pio_sm_restart(pio, sm);
                pio_sm_set_enabled(pio, sm, true);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"INTERRUPT");
        if (tp)
        {
                getcsargs(&tp, 7);
                if ((argc & 0x01) == 0)
                        SyntaxError();
                ;
                if (argc < 5)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
#endif
                int sm = getint(argv[2], 0, 3);
                if (*argv[4])
                {
                        if (checkstring(argv[4], (unsigned char *)"0"))
                                pioRXinterrupts[sm][pior] = NULL;
                        else
                                pioRXinterrupts[sm][pior] = (char *)GetIntAddress(argv[4]);
                }
                if (argc == 7)
                {
                        if (checkstring(argv[6], (unsigned char *)"0"))
                                pioTXinterrupts[sm][pior] = NULL;
                        else
                                pioTXinterrupts[sm][pior] = (char *)GetIntAddress(argv[6]);
                }
                piointerrupt = 0;
                for (int i = 0; i < 4; i++)
                {
                        for (int j = 0; j < PIOMAX; j++)
                        {
                                if (pioRXinterrupts[i][j] || pioTXinterrupts[i][j])
                                {
                                        piointerrupt = 1;
                                        IntReady.poll |= INT_POLL_SCAN;
                                }
                        }
                }
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"READ");
        if (tp)
        {
                //        unsigned char *p;
                unsigned int nbr;
                long long int *dd;
                getcsargs(&tp, (MAX_ARG_COUNT * 2) - 1);
                if ((argc & 0x01) == 0)
                        SyntaxError();
                ;
                if (argc < 5)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int sm = getint(argv[2], 0, 3);
                nbr = getinteger(argv[4]);
                dd = findvar(argv[6], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
                CHECK_STRUCT_MEMBER_ARRAY(); // Struct member arrays not supported here
                if (((VREC(g_VarIndex)->type & T_INT) && DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)) && DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), 1))))
                { // integer array
                        if ((((long long int *)dd - VREC(g_VarIndex)->val.ia) + nbr) > (DimElements(RAW_DIM((*VREC(g_VarIndex)), 0))))
                                error("Insufficient array size");
                }
                else if ((VREC(g_VarIndex)->type & T_INT) && DimIsScalar(RAW_DIM((*VREC(g_VarIndex)), 0)) && nbr == 1)
                {
                        // single variable
                }
                else
                        StandardError(6);

                uint32_t rxunder = 1u << (PIO_FDEBUG_RXUNDER_LSB + sm);
                while (nbr--)
                {
                        pio->fdebug = rxunder; // clear sticky underflow before the read
                        *dd = pio_sm_get(pio, sm);
                        if (pio->fdebug & rxunder) // this read drained an empty FIFO
                        {
                                *dd = -1;              // -> data is invalid, mark it
                                pio->fdebug = rxunder; // clear the flag we just consumed
                        }
                        dd++;
                }
                return;
        }
#ifdef rp2350
        tp = checkstring(cmdline, (unsigned char *)"WRITEFIFO");
        if (tp)
        {
                getcsargs(&tp, 7);
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
                int sm = getint(argv[2], 0, 3);
                int fifo = getint(argv[4], 0, 3);
                pio->rxf_putget[sm][fifo] = getint(argv[6], 0, 0xFFFFFFFF); // jmp pin
                targ = T_INT;
                return;
        }
#endif
        tp = checkstring(cmdline, (unsigned char *)"PROGRAM LINE");
        if (tp)
        {
                getcsargs(&tp, 5);
                if (argc != 5)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int slot = getint(argv[2], 0, 31);
                int instruction = getint(argv[4], 0, 0xFFFF);
                pio->instr_mem[slot] = instruction;
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"ASSEMBLE");
        if (tp)
        {
                static int wrap_target_set = 0, wrap_set = 0;
                getcsargs(&tp, 3);
                if (!argc)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                pioinuse = pior;
#ifdef rp2350
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                unsigned int ins = 0;
                char *ss;
                if (argc == 3)
                {
                        ss = (char *)getCstring(argv[2]);
                        char *comment = strchr(ss, ';');
                        if (comment)
                                *comment = 0;
                        skipspace(ss);
                        if (*ss == 0)
                                return;
                }
                else
                        return;
                if (!strncasecmp(ss, ".PROGRAM ", 9))
                {
                        if (dirOK != 2)
                                error("Program already started");
                        sidepins = 0, sideopt = 0, sidepinsdir = 0;
                        delaypossible = 5;
                        checksideanddelay = 0;
                        dirOK = 1;
                        PIOlinenumber = 0;
                        instructions = (int *)GetMemory(sizeof(int) * 32);
                        for (int i = 0; i < 32; i++)
                                instructions[i] = -1;
                        labelsfound = GetMemory(32 * MAXLABEL);
                        labelsneeded = GetMemory(32 * MAXLABEL);
                        PIOstart = 0;
                        p_wrap = 31;
                        p_wrap_target = 0;
                        wrap_target_set = 0;
                        wrap_set = 0;
                        return;
                }
                if (dirOK != 2)
                {
                        char *p;
                        if (strchr(ss, ':') && !fstrstr(ss, "::"))
                        {
                                p = strchr(ss, ':');
                                skipspace(ss);
                                *p = 0;
                                if (((uint32_t)p - (uint32_t)ss) > (MAXLABEL - 1))
                                        error("Label too long");
                                for (int j = PIOstart; j < PIOlinenumber; j++)
                                {
                                        if (strcasecmp(ss, &labelsfound[j * MAXLABEL]) == 0)
                                        {
                                                error("Duplicate label");
                                        }
                                }
                                strcpy(&labelsfound[MAXLABEL * PIOlinenumber], ss);
                                return;
                        }
                        else if (*ss != '.')
                        {
                                if (PIOlinenumber > 31)
                                        error("Program too large");
                                if (!strncasecmp(ss, "JMP ", 4))
                                {
                                        int dup = 0;
                                        checksideanddelay = 1;
                                        ss += 3;
                                        dirOK = 0;
                                        skipspace(ss);
                                        if (strncasecmp(ss, "!X", 2) == 0 && (ss[2] == ' ' || ss[2] == ','))
                                        {
                                                ins |= 0x20;
                                                dup = 1;
                                                ss += 2;
                                        }
                                        if (strncasecmp(ss, "X--", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                if (dup)
                                                        SyntaxError();
                                                ;
                                                ins |= 0x40;
                                                dup = 1;
                                                ss += 3;
                                        }
                                        if (strncasecmp(ss, "!Y", 2) == 0 && (ss[2] == ' ' || ss[2] == ','))
                                        {
                                                if (dup)
                                                        SyntaxError();
                                                ;
                                                ins |= 0x60;
                                                dup = 1;
                                                ss += 2;
                                        }
                                        if (strncasecmp(ss, "Y--", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                if (dup)
                                                        SyntaxError();
                                                ;
                                                ins |= 0x80;
                                                dup = 1;
                                                ss += 3;
                                        }
                                        if (strncasecmp(ss, "X!=Y", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                if (dup)
                                                        SyntaxError();
                                                ;
                                                ins |= 0xA0;
                                                dup = 1;
                                                ss += 4;
                                        }
                                        if (strncasecmp(ss, "PIN", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                if (dup)
                                                        SyntaxError();
                                                ;
                                                ins |= 0xC0;
                                                dup = 1;
                                                ss += 3;
                                        }
                                        if (strncasecmp(ss, "!OSRE", 5) == 0 && (ss[5] == ' ' || ss[5] == ','))
                                        {
                                                if (dup)
                                                        SyntaxError();
                                                ;
                                                ins |= 0xC0;
                                                dup = 1;
                                                ss += 5;
                                        }
                                        char save = 0;
                                        skipspace(ss);
                                        if (*ss == ',')
                                        {
                                                ss++;
                                                skipspace(ss);
                                        }
                                        if ((*ss >= '0' && *ss <= '9') || *ss == '&')
                                        {
                                                char *ppp = ss;
                                                if (*ss == '&')
                                                {
                                                        if (!(mytoupper(ss[1]) == 'B' || mytoupper(ss[1]) == 'H' || mytoupper(ss[1]) == 'O'))
                                                                SyntaxError();
                                                        ;
                                                        ppp += 2;
                                                }
                                                while (*ppp >= '0' && *ppp <= '9' && *ppp)
                                                {
                                                        ppp++;
                                                }
                                                if (*ppp)
                                                {
                                                        save = *ppp;
                                                        *ppp = ',';
                                                }

                                                ins |= getint((unsigned char *)ss, 0, 31);
                                                ins |= 0x10000;
                                                if (*ppp == ',')
                                                        *ppp = save;
                                        }
                                        else
                                        {
                                                char *ppp = ss;
                                                if (!isnamestart(*ppp))
                                                        SyntaxError();
                                                ;
                                                while (isnamechar(*ppp))
                                                {
                                                        ppp++;
                                                }
                                                if (*ppp)
                                                {
                                                        save = *ppp;
                                                        *ppp = 0;
                                                }
                                                strcpy(&labelsneeded[PIOlinenumber * MAXLABEL], ss);
                                                *ppp = save;
                                        }
                                }
                                else if (!strncasecmp(ss, "WAIT ", 5))
                                {
                                        dirOK = 0;
                                        ss += 4;
                                        bool PINCTRL_JMP_PIN = false;
                                        ins = 0x2000;
                                        checksideanddelay = 1;
                                        skipspace(ss);
                                        if (!(*ss == '1' || *ss == '0'))
                                                SyntaxError();
                                        ;
                                        if (*ss == '1')
                                                ins |= 0x80;
                                        ss++;
                                        skipspace(ss);
                                        if (*ss == ',')
                                        {
                                                ss++;
                                                skipspace(ss);
                                        }
                                        int rel = 2;
                                        if (strncasecmp(ss, "GPIO", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                        }
                                        else if (strncasecmp(ss, "PIN", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                ss += 3;
                                                ins |= 0b0100000;
                                        }
                                        else if (strncasecmp(ss, "IRQ NEXT", 8) == 0 && (ss[8] == ' ' || ss[8] == ','))
                                        {
                                                char *pp;
                                                ss += 8;
                                                rel = 0;
                                                ins |= 0b1011000;
                                                if ((pp = fstrstr(ss, " rel")) && (pp[4] == 0 || pp[4] == ' ' || pp[4] == ';'))
                                                        rel = 1;
                                        }
                                        else if (strncasecmp(ss, "IRQ PREV", 8) == 0 && (ss[8] == ' ' || ss[8] == ','))
                                        {
                                                char *pp;
                                                ss += 8;
                                                rel = 0;
                                                ins |= 0b1001000;
                                                if ((pp = fstrstr(ss, " rel")) && (pp[4] == 0 || pp[4] == ' ' || pp[4] == ';'))
                                                        rel = 1;
                                        }
                                        else if (strncasecmp(ss, "IRQ", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                char *pp;
                                                ss += 3;
                                                rel = 0;
                                                ins |= 0b1000000;
                                                if ((pp = fstrstr(ss, " rel")) && (pp[4] == 0 || pp[4] == ' ' || pp[4] == ';'))
                                                        rel = 1;
#ifdef rp2350
                                        }
                                        else if (strncasecmp(ss, "JMPPIN", 6) == 0 && (ss[6] == ' ' || ss[6] == ','))
                                        {
                                                ss += 6;
                                                ins |= 0b1100000;
                                                PINCTRL_JMP_PIN = true;
#endif
                                        }
                                        else
                                                error("syntax");
                                        skipspace(ss);
                                        if (*ss == ',')
                                        {
                                                ss++;
                                                skipspace(ss);
                                        }
                                        char save = 0;
                                        char *ppp = ss;
                                        if ((*ss >= '0' && *ss <= '9') || *ss == '&')
                                        {
                                                char *ppp = ss;
                                                if (*ss == '&')
                                                {
                                                        if (!(mytoupper(ss[1]) == 'B' || mytoupper(ss[1]) == 'H' || mytoupper(ss[1]) == 'O'))
                                                                SyntaxError();
                                                        ;
                                                        ppp += 2;
                                                }
                                                while (*ppp >= '0' && *ppp <= '9' && *ppp)
                                                {
                                                        ppp++;
                                                }
                                                if (*ppp)
                                                {
                                                        save = *ppp;
                                                        *ppp = ',';
                                                }
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                        int bits = getint((unsigned char *)ss, 0, rel == 2 ? 31 : PINCTRL_JMP_PIN ? 3
                                                                                                                  : 7);
                                        if (*ppp == ',')
                                                *ppp = save;
                                        if (rel == 1)
                                                bits |= 0x10;
                                        ins |= bits;
                                }
                                else if (!strncasecmp(ss, "IN ", 3))
                                {
                                        dirOK = 0;
                                        ss += 3;
                                        ins = 0x4000;
                                        checksideanddelay = 1;
                                        skipspace(ss);
                                        if (strncasecmp(ss, "PINS", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                        }
                                        else if (strncasecmp(ss, "X", 1) == 0 && (ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b00100000;
                                        }
                                        else if (strncasecmp(ss, "Y", 1) == 0 && (ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b01000000;
                                        }
                                        else if (strncasecmp(ss, "NULL", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                                ins |= 0b01100000;
                                        }
                                        else if (strncasecmp(ss, "ISR", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                ss += 3;
                                                ins |= 0b11000000;
                                        }
                                        else if (strncasecmp(ss, "OSR", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                ss += 3;
                                                ins |= 0b11100000;
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                        skipspace(ss);
                                        if (*ss != ',')
                                                SyntaxError();
                                        ;
                                        ss++;
                                        char save = 0;
                                        skipspace(ss);
                                        char *ppp = ss;
                                        if ((*ss >= '0' && *ss <= '9') || *ss == '&')
                                        {
                                                char *ppp = ss;
                                                if (*ss == '&')
                                                {
                                                        if (!(mytoupper(ss[1]) == 'B' || mytoupper(ss[1]) == 'H' || mytoupper(ss[1]) == 'O'))
                                                                SyntaxError();
                                                        ;
                                                        ppp += 2;
                                                }
                                                while (*ppp >= '0' && *ppp <= '9' && *ppp)
                                                {
                                                        ppp++;
                                                }
                                                if (*ppp)
                                                {
                                                        save = *ppp;
                                                        *ppp = ',';
                                                }
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                        int bits = getint((unsigned char *)ss, 1, 32);
                                        if (bits == 32)
                                                bits = 0;
                                        ins |= bits;
                                        if (*ppp == ',')
                                                *ppp = save;
                                }
                                else if (!strncasecmp(ss, "OUT ", 4))
                                {
                                        dirOK = 0;
                                        ss += 3;
                                        ins = 0x6000;
                                        checksideanddelay = 1;
                                        skipspace(ss);
                                        if (strncasecmp(ss, "PINS", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                        }
                                        else if (strncasecmp(ss, "X", 1) == 0 && (ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b00100000;
                                        }
                                        else if (strncasecmp(ss, "Y", 1) == 0 && (ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b01000000;
                                        }
                                        else if (strncasecmp(ss, "NULL", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                                ins |= 0b01100000;
                                        }
                                        else if (strncasecmp(ss, "PINDIRS", 7) == 0 && (ss[7] == ' ' || ss[7] == ','))
                                        {
                                                ss += 7;
                                                ins |= 0b10000000;
                                        }
                                        else if (strncasecmp(ss, "PC", 2) == 0 && (ss[2] == ' ' || ss[2] == ','))
                                        {
                                                ss += 2;
                                                ins |= 0b10100000;
                                        }
                                        else if (strncasecmp(ss, "ISR", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                ss += 3;
                                                ins |= 0b11000000;
                                        }
                                        else if (strncasecmp(ss, "EXEC", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                                ins |= 0b11100000;
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                        skipspace(ss);
                                        if (*ss != ',')
                                                SyntaxError();
                                        ;
                                        ss++;
                                        char save = 0;
                                        skipspace(ss);
                                        char *ppp = ss;
                                        if ((*ss >= '0' && *ss <= '9') || *ss == '&')
                                        {
                                                char *ppp = ss;
                                                if (*ss == '&')
                                                {
                                                        if (!(mytoupper(ss[1]) == 'B' || mytoupper(ss[1]) == 'H' || mytoupper(ss[1]) == 'O'))
                                                                SyntaxError();
                                                        ;
                                                        ppp += 2;
                                                }
                                                while (*ppp >= '0' && *ppp <= '9' && *ppp)
                                                {
                                                        ppp++;
                                                }
                                                if (*ppp)
                                                {
                                                        save = *ppp;
                                                        *ppp = ',';
                                                }
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                        int bits = getint((unsigned char *)ss, 1, 32);
                                        if (bits == 32)
                                                bits = 0;
                                        ins |= bits;
                                        if (*ppp == ',')
                                                *ppp = save;
                                }
                                else if (!strncasecmp(ss, "PUSH", 4) && (ss[4] == 0 || ss[4] == ' '))
                                {
                                        dirOK = 0;
                                        ss += 4;
                                        ins = 0x8000;
                                        checksideanddelay = 1;
                                        ins |= checkblock(ss);
                                }
                                else if (!strncasecmp(ss, "PULL ", 4) && (ss[4] == 0 || ss[4] == ' '))
                                {
                                        dirOK = 0;
                                        ss += 4;
                                        ins = 0x8080;
                                        checksideanddelay = 1;
                                        ins |= checkblock(ss);
                                }
                                else if (!strncasecmp(ss, "MOV ", 4))
                                {
                                        dirOK = 0;
                                        ss += 3;
                                        ins = 0xA000;
                                        checksideanddelay = 1;
                                        skipspace(ss);
                                        if (strncasecmp(ss, "PINS", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                        }
                                        else if (strncasecmp(ss, "X", 1) == 0 && (ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b00100000;
                                        }
                                        else if (strncasecmp(ss, "Y", 1) == 0 && (ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b01000000;
#ifdef rp2350
                                        }
                                        else if (strncasecmp(ss, "PINDIRS", 7) == 0 && (ss[7] == ' ' || ss[7] == ','))
                                        {
                                                ss += 7;
                                                ins |= 0b01100000;
#endif
                                        }
                                        else if (strncasecmp(ss, "EXEC", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                                ins |= 0b10000000;
                                        }
                                        else if (strncasecmp(ss, "PC", 2) == 0 && (ss[2] == ' ' || ss[2] == ','))
                                        {
                                                ss += 2;
                                                ins |= 0b10100000;
                                        }
                                        else if (strncasecmp(ss, "ISR", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                ss += 3;
                                                ins |= 0b11000000;
                                        }
                                        else if (strncasecmp(ss, "OSR", 3) == 0 && (ss[3] == ' ' || ss[3] == ','))
                                        {
                                                ss += 3;
                                                ins |= 0b11100000;
#ifdef rp2350
                                        }
                                        else if (strncasecmp(ss, "RXFIFO[", 7) == 0)
                                        { // this is really a push instruction
                                                ss += 7;
                                                ins = 0x8010;
                                                if (strncasecmp(ss, "0]", 2) == 0 && (ss[2] == ' ' || ss[2] == ','))
                                                {
                                                        ins |= 0b1000;
                                                }
                                                else if (strncasecmp(ss, "1]", 2) == 0 && (ss[2] == ' ' || ss[2] == ','))
                                                {
                                                        ins |= 0b1001;
                                                }
                                                else if (strncasecmp(ss, "2]", 2) == 0 && (ss[2] == ' ' || ss[2] == ','))
                                                {
                                                        ins |= 0b1010;
                                                }
                                                else if (strncasecmp(ss, "3]", 2) == 0 && (ss[2] == ' ' || ss[2] == ','))
                                                {
                                                        ins |= 0b1011;
                                                }
                                                else if (!(strncasecmp(ss, "Y]", 2) == 0 && (ss[2] == ' ' || ss[2] == ',')))
                                                        SyntaxError();
                                                ;
                                                ss += 2;
#endif
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                        skipspace(ss);
                                        if (*ss != ',')
                                                SyntaxError();
                                        ;
                                        ss++;
                                        skipspace(ss);
                                        if (*ss == '~' || *ss == '!')
                                        {
                                                ins |= 8;
                                                ss++;
                                        }
                                        if (*ss == ':' && ss[1] == ':')
                                        {
                                                ins |= 0x10;
                                                ss += 2;
                                        }
                                        skipspace(ss);
                                        if (strncasecmp(ss, "PINS", 4) == 0 && (ss[4] == 0 || ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                                if (!(ins & 0x2000))
                                                        SyntaxError();
                                                ;
                                        }
                                        else if (strncasecmp(ss, "X", 1) == 0 && (ss[1] == 0 || ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b001;
                                                if (!(ins & 0x2000))
                                                        SyntaxError();
                                                ;
                                        }
                                        else if (strncasecmp(ss, "Y", 1) == 0 && (ss[1] == 0 || ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b010;
                                                if (!(ins & 0x2000))
                                                        SyntaxError();
                                                ;
                                        }
                                        else if (strncasecmp(ss, "NULL", 4) == 0 && (ss[4] == 0 || ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                                ins |= 0b011;
                                                if (!(ins & 0x2000))
                                                        SyntaxError();
                                                ;
                                        }
                                        else if (strncasecmp(ss, "STATUS", 6) == 0 && (ss[6] == 0 || ss[6] == ' ' || ss[6] == ','))
                                        {
                                                ss += 6;
                                                ins |= 0b101;
                                                if (!(ins & 0x2000))
                                                        SyntaxError();
                                                ;
                                        }
                                        else if (strncasecmp(ss, "ISR", 3) == 0 && (ss[3] == 0 || ss[3] == ' ' || ss[3] == ','))
                                        {
                                                ss += 3;
                                                if (ins & 0x2000)
                                                        ins |= 0b110;
                                        }
                                        else if (strncasecmp(ss, "OSR", 3) == 0 && (ss[3] == 0 || ss[3] == ' ' || ss[3] == ','))
                                        {
                                                ss += 3;
                                                ins |= 0b111;
                                                if (!(ins & 0x2000))
                                                        SyntaxError();
                                                ;
#ifdef rp2350
                                        }
                                        else if (strncasecmp(ss, "RXFIFO", 6) == 0 && (ss[6] == '[') && ins == (0xA000 | 0b11100000))
                                        { // this is really a pull instruction
                                                ss += 7;
                                                ins = 0x8090;
                                                if (strncasecmp(ss, "0]", 2) == 0 && (ss[2] == 0 || ss[2] == ' ' || ss[2] == ','))
                                                {
                                                        ins |= 0b1000;
                                                }
                                                else if (strncasecmp(ss, "1]", 2) == 0 && (ss[2] == 0 || ss[2] == ' ' || ss[2] == ','))
                                                {
                                                        ins |= 0b1001;
                                                }
                                                else if (strncasecmp(ss, "2]", 2) == 0 && (ss[2] == 0 || ss[2] == ' ' || ss[2] == ','))
                                                {
                                                        ins |= 0b1010;
                                                }
                                                else if (strncasecmp(ss, "3]", 2) == 0 && (ss[2] == 0 || ss[2] == ' ' || ss[2] == ','))
                                                {
                                                        ins |= 0b1011;
                                                }
                                                else if (!(strncasecmp(ss, "Y]", 2) == 0 && (ss[2] == 0 || ss[2] == ' ' || ss[2] == ',')))
                                                        SyntaxError();
                                                ;
                                                ss += 2;
#endif
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                }
                                else if (!strncasecmp(ss, "NOP", 3) && (ss[3] == 0 || ss[3] == ' '))
                                {
                                        dirOK = 0;
                                        ss += 3;
                                        ins = 0xA000;
                                        ins |= 0b01000010;
                                        checksideanddelay = 1;
                                }
                                else if (!strncasecmp(ss, "IRQ SET ", 8))
                                {
                                        dirOK = 0;
                                        ss += 7;
                                        ins = 0xC000;
                                        checksideanddelay = 1;
                                        ins |= getirqnum(ss);
                                }
                                else if (!strncasecmp(ss, "IRQ WAIT ", 9))
                                {
                                        dirOK = 0;
                                        ss += 8;
                                        ins = 0xC020;
                                        checksideanddelay = 1;
                                        ins |= getirqnum(ss);
                                }
                                else if (!strncasecmp(ss, "IRQ CLEAR ", 10))
                                {
                                        dirOK = 0;
                                        ss += 9;
                                        ins = 0xC040;
                                        checksideanddelay = 1;
                                        ins |= getirqnum(ss);
                                }
                                else if (!strncasecmp(ss, "IRQ NOWAIT ", 11))
                                {
                                        dirOK = 0;
                                        ss += 10;
                                        ins = 0xC000;
                                        checksideanddelay = 1;
                                        ins |= getirqnum(ss);
                                }
                                else if (!strncasecmp(ss, "IRQ NEXT ", 9))
                                {
                                        dirOK = 0;
                                        ss += 8;
                                        ins = 0xC018;
                                        checksideanddelay = 1;
                                        ins |= getirqnum(ss);
                                }
                                else if (!strncasecmp(ss, "IRQ PREV ", 9))
                                {
                                        dirOK = 0;
                                        ss += 8;
                                        ins = 0xC008;
                                        checksideanddelay = 1;
                                        ins |= getirqnum(ss);
                                }
                                else if (!strncasecmp(ss, "IRQ ", 4))
                                {
                                        dirOK = 0;
                                        ss += 3;
                                        ins = 0xC000;
                                        checksideanddelay = 1;
                                        ins |= getirqnum(ss);
                                }
                                else if (!strncasecmp(ss, "SET ", 4))
                                {
                                        dirOK = 0;
                                        ss += 3;
                                        ins = 0xE000;
                                        checksideanddelay = 1;
                                        skipspace(ss);
                                        if (strncasecmp(ss, "PINS", 4) == 0 && (ss[4] == ' ' || ss[4] == ','))
                                        {
                                                ss += 4;
                                        }
                                        else if (strncasecmp(ss, "X", 1) == 0 && (ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b100000;
                                        }
                                        else if (strncasecmp(ss, "Y", 1) == 0 && (ss[1] == ' ' || ss[1] == ','))
                                        {
                                                ss++;
                                                ins |= 0b1000000;
                                        }
                                        else if (strncasecmp(ss, "PINDIRS", 7) == 0 && (ss[7] == ' ' || ss[7] == ','))
                                        {
                                                ss += 7;
                                                ins |= 0b10000000;
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                        skipspace(ss);
                                        if (*ss != ',')
                                                SyntaxError();
                                        ;
                                        ss++;
                                        char save = 0;
                                        skipspace(ss);
                                        char *ppp = ss;
                                        if ((*ss >= '0' && *ss <= '9') || *ss == '&')
                                        {
                                                char *ppp = ss;
                                                if (*ss == '&')
                                                {
                                                        if (!(mytoupper(ss[1]) == 'B' || mytoupper(ss[1]) == 'H' || mytoupper(ss[1]) == 'O'))
                                                                SyntaxError();
                                                        ;
                                                        ppp += 2;
                                                }
                                                while (*ppp >= '0' && *ppp <= '9' && *ppp)
                                                {
                                                        ppp++;
                                                }
                                                if (*ppp)
                                                {
                                                        save = *ppp;
                                                        *ppp = ',';
                                                }
                                        }
                                        else
                                                SyntaxError();
                                        ;
                                        ins |= getint((unsigned char *)ss, 0, 31);
                                        if (*ppp == ',')
                                                *ppp = save;
                                }
                                else
                                        error("PIO instruction not found");
                                if (checksideanddelay == 1)
                                        ins |= calcsideanddelay(ss, sidepins, delaypossible);
                                instructions[PIOlinenumber] = ins;
                                PIOlinenumber++;
                                return;
                        }
                        else
                        {
                                if (!strncasecmp(ss, ".LINE ", 5))
                                {
                                        if (!dirOK)
                                                error("Directive must appear before instructions");
                                        ss += 5;
                                        skipspace(ss);
                                        if (!strncasecmp(ss, "NEXT", 4) && (ss[4] == 0 || ss[4] == ' '))
                                                PIOlinenumber = nextline[pioinuse];
                                        else
                                                PIOlinenumber = getint((unsigned char *)ss, 0, 31);
                                        PIOstart = PIOlinenumber;
                                        return;
                                }
                                else if (!strncasecmp(ss, ".WRAP TARGET", 12))
                                {
                                        if (wrap_target_set)
                                                error("Repeat directive");
                                        p_wrap_target = PIOlinenumber;
                                        wrap_target_set = 1;
                                        return;
                                        // sort out the jmps
                                }
                                else if (!strncasecmp(ss, ".WRAP", 4))
                                {
                                        if (wrap_set)
                                                error("Repeat directive");
                                        p_wrap = PIOlinenumber - 1;
                                        if (PIOlinenumber == -1)
                                                PIOlinenumber = 31;
                                        return;
                                        // sort out the jmps
                                }
                                else if (!strncasecmp(ss, ".END PROGRAM", 12))
                                { // sort out the jmps
                                        if (dirOK == 2)
                                                error("Program not started");
                                        int totallines = 0;
                                        dirOK = 2;
                                        for (int i = PIOstart; i < 32; i++)
                                        {
                                                if (instructions[i] != -1)
                                                {
                                                        totallines++;
                                                }
                                        }
                                        for (int i = PIOstart; i < PIOstart + totallines; i++)
                                        {
                                                if (!(instructions[i] & 0x1E000))
                                                { // jmp instructions needs resolving
                                                        int notfound = 1;
                                                        for (int j = PIOstart; j < PIOstart + totallines; j++)
                                                        {
                                                                if (strcasecmp(&labelsneeded[i * MAXLABEL], &labelsfound[j * MAXLABEL]) == 0)
                                                                {
                                                                        instructions[i] |= j;
                                                                        notfound = 0;
                                                                }
                                                        }
                                                        if (notfound)
                                                                error("label not found at line %", i);
                                                }
                                                if (instructions[i] & 0x10000)
                                                        instructions[i] &= 0xFFFF;
                                        }
                                        ss += 12;
                                        skipspace(ss);
                                        for (int i = PIOstart; i < PIOstart + totallines; i++)
                                        {
                                                pio->instr_mem[i] = instructions[i];
                                                if (!strncasecmp(ss, "LIST", 4) && (ss[4] == 0 || ss[4] == ' '))
                                                {
                                                        char c[10] = {0};
                                                        PInt(i);
                                                        MMPrintString(": ");
                                                        IntToStr(c, instructions[i] + 0x10000, 16);
                                                        MMPrintString(&c[1]);
                                                        PRet();
                                                }
                                        }
                                        nextline[pioinuse] = PIOstart + totallines;
                                        nextline[3] = pioinuse;
                                        FreeMemorySafe((void **)&instructions);
                                        FreeMemorySafe((void **)&labelsneeded);
                                        FreeMemorySafe((void **)&labelsfound);
                                        pioinuse = 99;
                                        return;
                                }
                                else if (!strncasecmp(ss, ".SIDE_SET ", 10))
                                {
                                        if (!dirOK)
                                                error("Directive must appear before instructions");
                                        ss += 10;
                                        sidepins = *ss - '0';
                                        if (sidepins < 1 || sidepins > 5)
                                                error("Invalid side_set pin count");
                                        ss++;
                                        delaypossible = 5 - sidepins;
                                        ins = 0xE000;
                                        skipspace(ss);
                                        if (!strncasecmp(ss, "opt", 3) && (ss[3] == 0 || ss[3] == ' '))
                                        {
                                                sideopt = 1;
                                                delaypossible = 4 - sidepins;
                                                if (sideopt && sidepins == 5)
                                                        error("Only 4 side set pins allowed with opt set");
                                                ss += 3;
                                                skipspace(ss);
                                        }
                                        if (!strncasecmp(ss, "pindirs", 7) && (ss[7] == 0 || ss[7] == ' '))
                                                sidepinsdir = 1;
                                        return;
                                }
                                else
                                        error("PIO directive not found");
                        }
                }
                else
                        error(".program must be first statement");
        }
        tp = checkstring(cmdline, (unsigned char *)"CLEAR");
        if (tp)
        {
                getcsargs(&tp, 1);
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                for (int sm = 0; sm < 4; sm++)
                {
                        hw_clear_bits(&pio->ctrl, 1 << (PIO_CTRL_SM_ENABLE_LSB + sm));
                        pio->sm[sm].pinctrl = (5 << 26);
                        pio->sm[sm].execctrl = (0x1f << 12);
                        pio->sm[sm].shiftctrl = (3 << 18);
                        pio_sm_clear_fifos(pio, sm);
                }
                pio->irq = 255; // clear all irq in the statemachines on the pio
                pio_clear_instruction_memory(pio);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"MAKE RING BUFFER");
        if (tp)
        {
                getcsargs(&tp, 3);
                if (argc < 3)
                        SyntaxError();
                ;
                int size = getinteger(argv[2]);
                if (!(size == 256 || size == 512 || size == 1024 || size == 2048 || size == 4096 || size == 8192 || size == 16384 || size == 32768))
                        error("Not power of 2");
                findvar(argv[0], V_FIND | V_NOFIND_ERR);
                if ((VREC(g_VarIndex)->type & T_INT) && DimIsScalar(RAW_DIM((*VREC(g_VarIndex)), 0)) && VREC(g_VarIndex)->level == 0)
                {
                        // In a program this statement was spelt out into a temporary (SymExpandStatement),
                        // taken from the bottom of the heap - the first place GetAlignedMemory tries, and
                        // for a big ring often the only one.  Nothing reads it again: let it go first.
                        ClearSpecificTempMemory(cmdline);
                        VREC(g_VarIndex)->val.s = (unsigned char *)GetAlignedMemory(size);
                        VREC(g_VarIndex)->size = 255;
                        RAW_DIM((*VREC(g_VarIndex)), 0) = size / 8 - 1 + g_OptionBase;
                }
                else
                        StandardError(6);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"PROGRAM");
        if (tp)
        {
                struct pio_program program = {0}; // zero pio_version/used_gpio_ranges:
                                                  // SDK rejects the load (no instructions
                                                  // written) if pio_version is stack garbage
                getcsargs(&tp, 3);
                if (argc != 3)
                        SyntaxError();
                ;
                //        void *prt1;
                program.length = 32;
                program.origin = 0;
                int64_t *a1int = NULL;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int toarraysize = parseintegerarray(argv[2], &a1int, 2, 1, dims, true, NULL);
                if (toarraysize != 8)
                        StandardError(17);
                program.instructions = (const uint16_t *)a1int;
                for (int sm = 0; sm < 4; sm++)
                        hw_clear_bits(&pio->ctrl, 1 << (PIO_CTRL_SM_ENABLE_LSB + sm));
                pio_clear_instruction_memory(pio);
                if (pio_add_program(pio, &program) < 0) // negative = SDK refused the load
                        error("PIO program load failed");
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"SYNC");
        if (tp)
        {
                getcsargs(&tp, 7);
                int pior = getint(argv[0], 0, PIOMAX - 1);
                int prev = 0, next = 0, my = getint(argv[2], 1, 15);
                if (argc >= 5 && *argv[4])
                {
                        prev = getint(argv[4], 1, 15);
                }
                if (argc == 7)
                {
                        next = getint(argv[6], 0, 15);
                }
                syncPIO(pior, my, prev, next);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"START");
        if (tp)
        {
                getcsargs(&tp, 3);
                if (argc != 3)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int sm = getint(argv[2], 0, 3);
                startPIO(pio, sm);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"STOP");
        if (tp)
        {
                getcsargs(&tp, 3);
                if (argc != 3)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int sm = getint(argv[2], 0, 3);
                pio_sm_set_enabled(pio, sm, false);
                return;
        }
        tp = checkstring(cmdline, (unsigned char *)"INIT MACHINE");
        if (tp)
        {
                int start = 0;
                bool setout = false, sideout = false, outout = false;
                getcsargs(&tp, 19);
                if (argc < 5)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
#endif
                int sm = getint(argv[2], 0, 3);
                float clock = getnumber(argv[4]);
                if (clock < CLKMIN || clock > CLKMAX)
                        error("Clock must be in range % to %", CLKMIN, CLKMAX);
                int pinctrl = 0, execctrl = 0x1F000, shiftctrl = 0xC0000;
                if (argc > 5 && *argv[6])
                        pinctrl = getint(argv[6], 0, 0xFFFFFFFF);
                if (argc > 7 && *argv[8])
                        execctrl = getint(argv[8], 0, 0xFFFFFFFF);
                if (argc > 9 && *argv[10])
                        shiftctrl = getint(argv[10], 0, 0xFFFFFFFF);
                if (argc > 11 && *argv[12])
                        start = getint(argv[12], 0, 31);
                if (argc > 13 && *argv[14])
                        sideout = getint(argv[14], 0, 1);
                if (argc > 15 && *argv[16])
                        setout = getint(argv[16], 0, 1);
                if (argc > 17 && *argv[18])
                        outout = getint(argv[18], 0, 1);
                pio_init(pior, sm, pinctrl, execctrl, shiftctrl, start, clock, sideout, setout, outout);
                return;
        }
#ifdef rp2350
        tp = checkstring(cmdline, (unsigned char *)"SET BASE");
        if (tp)
        {
                getcsargs(&tp, 3);
                if (argc < 3)
                        SyntaxError();
                ;
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                int i = getinteger(argv[2]);
                if (!(i == 0 || i == 16))
                        error("Valid base values are 0 and 16");
                if (rp2350a && i == 16)
                        error("Invalid for 60-pin chip");
                pio_set_gpio_base(pio, i);
                return;
        }
#endif
        tp = checkstring(cmdline, (unsigned char *)"CONFIGURE");
        /*PIO Configure pio, sm, clock, startaddress,
        sidesetbase, sidesetno, sidesetout, setbase, setno, setout, outbase, outno, outout, inbase,
        jmppin, wraptarget, wrap, sideenable,sidepindir,
        pushthreshold, pullthreshold, autopush, autopull, inshiftdir, outshiftdir, joinrcfifo, jointxfifo, joinrxfifoget, joinrxfifoput
        */
        if (tp)
        {
                int startaddress = 0, base = 0;
                int sidesetbase = 0, sidesetno = 0, sidesetout = 0, setbase = 0, setno = 0, setout = 0, outbase = 0, outno = 0, outout = 0, inbase = 0;
                int jmppin = -1, wraptarget = 0, wrap = 31, sideenable = 0, sidepindir = 0;
                int pushthreshold = 0, pullthreshold = 0, autopush = 0, autopull = 0, inshiftdir = 1, outshiftdir = 1, joinrxfifo = 0, jointxfifo = 0;
#ifdef rp2350
                int joinrxfifoget = 0, joinrxfifoput = 0;
                getcsargs(&tp, 57);
#else
                getcsargs(&tp, 53);
#endif
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
                base = pio_get_gpio_base(pio);
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                if (base == 16)
                {
                        sidesetbase = 16;
                        setbase = 16;
                        outbase = 16;
                        inbase = 16;
                }
                int sm = getint(argv[2], 0, 3);
                float clock = getnumber(argv[4]);
                if (clock < CLKMIN || clock > CLKMAX)
                        error("Clock must be in range % to %", CLKMIN, CLKMAX);
                if (argc > 5 && *argv[6])
                        startaddress = getint(argv[6], 0, 31);
                if (argc > 7 && *argv[8])
                        sidesetbase = getGPpin(argv[8], pior, base);
                if (argc > 9 && *argv[10])
                        sidesetno = getint(argv[10], 0, 5);
                if (argc > 11 && *argv[12])
                        sidesetout = getint(argv[12], 0, 1);
                if (argc > 13 && *argv[14])
                        setbase = getGPpin(argv[14], pior, base);
                if (argc > 15 && *argv[16])
                        setno = getint(argv[16], 0, 5);
                if (argc > 17 && *argv[18])
                        setout = getint(argv[18], 0, 1);
                if (argc > 19 && *argv[20])
                        outbase = getGPpin(argv[20], pior, base);
                if (argc > 21 && *argv[22])
                        outno = getint(argv[22], 0, 31);
                if (argc > 23 && *argv[24])
                        outout = getint(argv[24], 0, 1);
                if (argc > 25 && *argv[26])
                        inbase = getGPpin(argv[26], pior, base);
                if (argc > 27 && *argv[28])
                        jmppin = getGPpin(argv[28], pior, base);
                if (argc > 29 && *argv[30])
                        wraptarget = getint(argv[30], 0, 31);
                if (argc > 31 && *argv[32])
                        wrap = getint(argv[32], 0, 31);
                if (argc > 33 && *argv[34])
                        sideenable = getint(argv[34], 0, 1);
                if (sideenable + sidesetno > 5)
                        error("Max 4 sideset pins with option set");
                if (argc > 35 && *argv[36])
                        sidepindir = getint(argv[36], 0, 1); // push threshold
                if (argc > 37 && *argv[38])
                        pushthreshold = getint(argv[38], 0, 31); // push threshold
                if (argc > 39 && *argv[40])
                        pullthreshold = getint(argv[40], 0, 31); // pull threshold
                if (argc > 41 && *argv[42])
                        autopush = getint(argv[42], 0, 1); // autopush
                if (argc > 43 && *argv[44])
                        autopull = getint(argv[44], 0, 1); // autopull
                if (argc > 45 && *argv[46])
                        inshiftdir = getint(argv[46], 0, 1); // IN_SHIFTDIR
                if (argc > 47 && *argv[48])
                        outshiftdir = getint(argv[48], 0, 1); // OUT_SHIFTDIR
                if (argc > 49 && *argv[50])
                        joinrxfifo = getint(argv[50], 0, 1); // FJOIN_RX
                if (argc > 51 && *argv[52])
                        jointxfifo = getint(argv[52], 0, 1); // FJOIN_TX
                if (joinrxfifo && jointxfifo)
                        error("Attempt to join both RX and TX FIFOs");
#ifdef rp2350
                if (argc > 53 && *argv[54])
                        joinrxfifoget = getint(argv[54], 0, 1); // FJOIN_RX_GET
                if (argc > 55 && *argv[56])
                        joinrxfifoput = getint(argv[56], 0, 1); // FJOIN_RX_PUT
                if (
                    (jointxfifo && joinrxfifo) ||
                    (jointxfifo && (joinrxfifoget || joinrxfifoput)) ||
                    (joinrxfifo && (joinrxfifoget || joinrxfifoput)))
                        error("Invalid FIFO configuration");
#else
                for (int i = 1; i < (NBRPINS); i++)
#endif
#ifdef rp2350
                for (int i = 1; i < (rp2350a ? 44 : NBRPINS); i++)
                {
#else
                {
#endif
                        if (CheckPin(i, CP_NOABORT | CP_IGNORE_INUSE | CP_IGNORE_RESERVED))
                        { // don't reset invalid or boot reserved pins
                                gpio_set_input_enabled(PinDef[i].GPno, true);
                        }
                }
                configurePIO(pio, sm, clock,
                             startaddress, base,
                             sidesetbase, sidesetno, sidesetout, setbase, setno, setout,
                             outbase, outno, outout, inbase,
                             jmppin, wraptarget, wrap, sideenable, sidepindir,
                             pushthreshold, pullthreshold, autopush, autopull, inshiftdir, outshiftdir,
                             joinrxfifo, jointxfifo
#ifdef rp2350
                             ,
                             joinrxfifoget, joinrxfifoput
#endif
                );
                return;
        }
        SyntaxError();
        ;
}
void fun_pio(void)
{
        unsigned char *tp;
        tp = checkstring(ep, (unsigned char *)"PINCTRL");
        if (tp)
        {
                int64_t myret = 0;
                getcsargs(&tp, 13);
                if (argc < 3)
                        SyntaxError();
                ;
                myret = (getint(argv[0], 0, 5) << 29); // no of side set pins
                if (argc > 1 && *argv[2])
                        myret |= (getint(argv[2], 0, 5) << 26); // no of set pins
                if (argc > 3 && *argv[4])
                        myret |= (getint(argv[4], 0, 31) << 20); // no of OUT pins
                if (argc > 5 && *argv[6])
                {
                        if (!(mytoupper((char)*argv[6]) == 'G'))
                                SyntaxError();
                        ;
                        argv[6]++;
                        if (!(mytoupper((char)*argv[6]) == 'P'))
                                SyntaxError();
                        ;
                        argv[6]++;
                        myret |= (getint(argv[6], 0, 31) << 15); // IN base
                }
                if (argc > 7 && *argv[8])
                {
                        if (!(mytoupper((char)*argv[8]) == 'G'))
                                SyntaxError();
                        ;
                        argv[8]++;
                        if (!(mytoupper((char)*argv[8]) == 'P'))
                                SyntaxError();
                        ;
                        argv[8]++;
                        myret |= (getint(argv[8], 0, 31) << 10); // SIDE SET base
                }
                if (argc > 9 && *argv[10])
                {
                        if (!(mytoupper((char)*argv[10]) == 'G'))
                                SyntaxError();
                        ;
                        argv[10]++;
                        if (!(mytoupper((char)*argv[10]) == 'P'))
                                SyntaxError();
                        ;
                        argv[10]++;
                        myret |= (getint(argv[10], 0, 31) << 5); // SET base
                }
                if (argc == 13)
                {
                        if (!(mytoupper((char)*argv[12]) == 'G'))
                                SyntaxError();
                        ;
                        argv[12]++;
                        if (!(mytoupper((char)*argv[12]) == 'P'))
                                SyntaxError();
                        ;
                        argv[12]++;
                        myret |= getint(argv[12], 0, 31); // OUT base
                }
                iret = myret;
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)"EXECCTRL");
        if (tp)
        {
                int64_t myret = 0;
                getcsargs(&tp, 9);
                if (!(argc == 5 || argc == 7 || argc == 9))
                        SyntaxError();
                ;
                if (!(mytoupper((char)*argv[0]) == 'G'))
                        SyntaxError();
                ;
                argv[0]++;
                if (!(mytoupper((char)*argv[0]) == 'P'))
                        SyntaxError();
                ;
                argv[0]++;
                myret = (getint(argv[0], 0, 31) << 24); // jmp pin
                myret |= pio_sm_calc_wrap(getint(argv[2], 0, 31), getint(argv[4], 0, 31));
                if (argc >= 7 && *argv[6])
                        myret |= (getint(argv[6], 0, 1) << 29); // SIDE_PINDIR
                if (argc == 9)
                        myret |= (getint(argv[8], 0, 1) << 30); // SIDE_EN
                iret = myret;
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)".WRAP TARGET");
        if (tp)
        {
                iret = p_wrap_target;
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)".WRAP");
        if (tp)
        {
                iret = p_wrap;
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)"SHIFTCTRL");
        if (tp)
        {
#ifdef rp2350
                getcsargs(&tp, 19);
#else
                getcsargs(&tp, 15);
#endif
                if (argc < 1)
                        SyntaxError();
                ;
                int64_t myret = 0;
                myret = (getint(argv[0], 0, 31) << 20);  // push threshold
                myret |= (getint(argv[2], 0, 31) << 25); // pull threshold
                if (argc > 3 && *argv[4])
                        myret |= (getint(argv[4], 0, 1) << 16); // autopush
                if (argc > 5 && *argv[6])
                        myret |= (getint(argv[6], 0, 1) << 17); // autopull
                if (argc > 7 && *argv[8])
                        myret |= (getint(argv[8], 0, 1) << 18); // IN_SHIFTDIR
                if (argc > 9 && *argv[10])
                        myret |= (getint(argv[10], 0, 1) << 19); // OUT_SHIFTDIR
                if (argc > 11 && *argv[12])
                        myret |= (getint(argv[12], 0, 1) << 30); // FJOIN_RX
                if (argc > 13 && *argv[14])
                        myret |= (getint(argv[14], 0, 1) << 31); // FJOIN_TX
#ifdef rp2350
                if (argc > 15 && *argv[16])
                        myret |= (getint(argv[16], 0, 1) << 14); // FJOIN_RX_GET
                if (argc > 17 && *argv[18])
                        myret |= (getint(argv[18], 0, 1) << 15); // FJOIN_RX_PUT
#endif
                iret = myret;
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)"FSTAT");
        if (tp)
        {
                getcsargs(&tp, 1);
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                iret = pio->fstat; // jmp pin
                targ = T_INT;
                return;
        }
#ifdef rp2350
        tp = checkstring(ep, (unsigned char *)"READFIFO");
        if (tp)
        {
                getcsargs(&tp, 5);
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
                int sm = getint(argv[2], 0, 3);
                int fifo = getint(argv[4], 0, 3);
                iret = pio->rxf_putget[sm][fifo]; // jmp pin
                targ = T_INT;
                return;
        }
#endif
        tp = checkstring(ep, (unsigned char *)"FDEBUG");
        if (tp)
        {
                getcsargs(&tp, 1);
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                iret = pio->fdebug; // jmp pin
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)"NEXT LINE");
        if (tp)
        {
                getcsargs(&tp, 1);
                int pior = nextline[3];
                if (argc)
                        pior = getint(argv[0], 0, PIOMAX - 1);
                if (pior == 99)
                        error("No current PIO in use");
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
#endif
                iret = nextline[pior];
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)"FLEVEL");
        if (tp)
        {
                getcsargs(&tp, 5);
                int pior = getint(argv[0], 0, PIOMAX - 1);
                if (PIO0 == false && pior == 0)
                        StandardError(3);
                if (PIO1 == false && pior == 1)
                        StandardError(4);
#ifdef rp2350
                if (PIO2 == false && pior == 2)
                        StandardError(5);
                PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
                PIO pio = (pior == 0 ? pio0 : pio1);
#endif
                if (argc == 1)
                        iret = pio->flevel; // jmp pin
                else
                {
                        if (argc != 5)
                                SyntaxError();
                        ;
                        int sm = getint(argv[2], 0, 3) * 8;
                        if (checkstring(argv[4], (unsigned char *)"TX"))
                                iret = ((pio->flevel) >> sm) & 0xf;
                        else if (checkstring(argv[4], (unsigned char *)"RX"))
                                iret = ((pio->flevel) >> (sm + 4)) & 0xf;
                        else
                                SyntaxError();
                        ;
                }
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)"DMA RX POINTER");
        if (tp)
        {
                iret = dma_hw->ch[dma_rx_chan].write_addr;
                targ = T_INT;
                return;
        }
        tp = checkstring(ep, (unsigned char *)"DMA TX POINTER");
        if (tp)
        {
                iret = dma_hw->ch[dma_tx_chan].read_addr;
                targ = T_INT;
                return;
        }
        SyntaxError();
        ;
}
// mode determines functionality
// bit 0 sets wheter to add a space after the text
// bit 1 sets whether to omit the missing program check
// bit 2 sets whether to add a colon after the text
// bit 3 enables the diagnostic print
void call_pio(char *instruction, uint8_t mode)
{
        if ((instructions == NULL || pioinuse == 99) && !(mode & 2))
                error("Missing Program statement");
        skipspace(cmdline);
        char *buff = GetTempStrMemory();
        sprintf(buff, "ASSEMBLE %d, \"", pioinuse);
        strcat(buff, instruction);
        if (mode & 1)
                strcat(buff, " ");
        strcat(buff, (char *)cmdline);
        char *p = buff;
        while (*p)
        { // strip comments and loose spurrious tokens
                if (*p == GetTokenValue((unsigned char *)"-"))
                        *p = (unsigned char)'-';
                if (*p == GetTokenValue((unsigned char *)"="))
                        *p = (unsigned char)'=';
                if (*p == '\'' || *p == ';')
                {
                        *p = 0;
                        break;
                }
                p++;
        }
        // strip trailing spaces
        p = buff + strlen(buff) - 1;
        while (*p == ' ')
                *p-- = 0;
        if (mode & 4)
                strcat(buff, ":");
        strcat(buff, "\"");
        cmdline = ((unsigned char *)buff);
        if (mode & 8)
        {
                MMPrintString((char *)cmdline);
                PRet();
        }
        cmd_pio();
}
void cmd_program(void)
{
        call_pio(".program", 3);
}
void cmd_wrap(void)
{
        call_pio(".wrap", 0);
}
void cmd_wraptarget(void)
{
        call_pio(".wrap target", 0);
}
void cmd_PIOline(void)
{
        call_pio(".line", 1);
}
void cmd_sideset(void)
{
        call_pio(".side_set", 1);
}
void cmd_endprogram(void)
{
        call_pio(".end program", strlen((char *)cmdline) ? 1 : 0);
}
void cmd_jmp(void)
{
        call_pio("jmp", 1);
}
void cmd_wait(void)
{
        call_pio("wait", 1);
}
void cmd_in(void)
{
        call_pio("in", 1);
}
void cmd_out(void)
{
        call_pio("out", strlen((char *)cmdline) ? 1 : 0);
}
void cmd_push(void)
{
        call_pio("push", strlen((char *)cmdline) ? 1 : 0);
}
void cmd_pull(void)
{
        call_pio("pull", 1);
}
void cmd_mov(void)
{
        call_pio("mov", 1);
}
void cmd_nop(void)
{
        call_pio("nop", strlen((char *)cmdline) ? 1 : 0);
}
void cmd_irqset(void)
{
        call_pio("irq set", 1);
}
void cmd_irqwait(void)
{
        call_pio("irq wait", 1);
}
void cmd_irqclear(void)
{
        call_pio("irq clear", 1);
}
void cmd_irqnowait(void)
{
        call_pio("irq mov", 1);
}
void cmd_irqnext(void)
{
        call_pio("irq next", 1);
}
void cmd_irqprev(void)
{
        call_pio("irq prev", 1);
}
void cmd_irq(void)
{
        call_pio("irq", 1);
}
void cmd_set(void)
{
        call_pio("set", 1);
}
void cmd_label(void)
{
        call_pio("", 4);
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

#ifdef PICOMITEWEB
/* cmd_web (WEB command) + scan_result/scan_* helpers moved to net/WiFi.c */

/* ---- cJSON memory: bump arena over the firmware heap -----------------------------
   cJSON defaults to newlib malloc/free, which here draw from the tiny C-runtime heap
   between __end__ and __HeapLimit (~20 KB on the WEB RP2350 build). A JSON of any real
   size exhausts it, and the pico-sdk __wrap_malloc/__wrap_realloc guard turns an
   over-limit / NULL allocation into panic() -> reboot (the exception trap lands inside
   __wrap_realloc). So cJSON must use the firmware's large MMHeap/PSRAM instead.

   But GetMemory hands out whole 256-byte pages, while cJSON makes one tiny (~40 byte)
   allocation per node plus one per object key / string value - a direct GetMemoryNull
   hook would waste ~85% of every page and do an O(pages) bitmap scan per allocation.
   cJSON parsing only ever grows (the whole tree is released at once via cJSON_Delete),
   so a bump arena fits perfectly: take page-sized blocks from GetMemoryNull, sub-allocate
   cheaply, and release everything in one json_arena_reset(). The free hook is therefore a
   no-op and fun_json calls json_arena_reset() on every exit path. With custom hooks cJSON
   also avoids realloc (it uses allocate+copy+free), so the SDK realloc guard is never hit. */
#define JSON_ARENA_BLOCK 4096
static void *json_arena_head = NULL; // newest block; its first word -> previous block
static unsigned char *json_arena_cur = NULL;
static unsigned char *json_arena_end = NULL;

#define JSON_STACK_LEVEL 128   // the stack a level of nesting may take in cJSON's parser (104 bytes measured, a PC3)
#define JSON_STACK_RESERVE 512 // the parse's own frames below JSON$'s, besides the levels
static void json_arena_reset(void)
{
        void *b = json_arena_head;
        while (b)
        {
                void *prev = *(void **)b; // link stored at the start of each block
                FreeMemory(b);
                b = prev;
        }
        json_arena_head = NULL;
        json_arena_cur = json_arena_end = NULL;
}

/* InitHeap has wiped the heap: the arena's blocks are gone with it, so drop
   the chain rather than let the next json_arena_reset() free pages that now
   belong to something else (see IfTableForget() in Commands.c). */
void JsonArenaForget(void)
{
        json_arena_head = NULL;
        json_arena_cur = json_arena_end = NULL;
}

static void *CJSON_CDECL json_malloc_hook(size_t sz)
{
        size_t n = (sz + 7u) & ~(size_t)7u; // keep every allocation 8-byte aligned
        if (json_arena_cur == NULL || json_arena_cur + n > json_arena_end)
        {
                size_t blk = n + 8; // 8-byte header holds the block link
                if (blk < JSON_ARENA_BLOCK)
                        blk = JSON_ARENA_BLOCK;
                unsigned char *b = (unsigned char *)GetMemoryNull((int)blk);
                if (b == NULL)
                        return NULL;           // cJSON treats NULL as out-of-memory and unwinds
                *(void **)b = json_arena_head; // chain the new block
                json_arena_head = b;
                json_arena_cur = b + 8;
                json_arena_end = b + blk;
        }
        void *p = json_arena_cur;
        json_arena_cur += n;
        return p;
}

static void CJSON_CDECL json_free_hook(void *ptr) { (void)ptr; } // whole arena freed by json_arena_reset()

void fun_json(void)
{
        char *json_string = NULL;
        const cJSON *root = NULL;
        void *ptr1 = NULL;
        char *p;
        sret = GetTempStrMemory();
        int64_t *dest = NULL;
        MMFLOAT tempd;
        int i, j, k;
        char field[64], num[8];
        getcsargs(&ep, 3);
        if (argc != 3)
                StandardError(2);
        char *a = GetTempStrMemory();
        ptr1 = findvar(argv[0], V_FIND | V_EMPTY_OK);
        CHECK_STRUCT_MEMBER_ARRAY(); // Struct member arrays not supported here
        if (VREC(g_VarIndex)->type & T_INT)
        {
                if (!DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), 1)))
                        StandardError(6);
                if (!DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)))
                { // Not an array
                        StandardError(35);
                }
                dest = (long long int *)ptr1;
                // The LongString / WEB-buffer convention stores the byte count in
                // dest[0] and the raw payload (NOT null-terminated) in dest[1..].
                // cJSON_Parse() begins with strlen() on its argument, so it must be
                // given a null-terminated string. Copy exactly dest[0] bytes (clamped
                // to the array's capacity) into temp memory and terminate it. Passing
                // &dest[1] directly lets strlen run off the end of the array: harmless
                // when the following RAM happens to hold a zero, but a hard-fault /
                // reboot once the buffer lives in PSRAM (unmapped region follows).
                int64_t slen = dest[0];
                int64_t cap = (int64_t)(DimUpper(RAW_DIM((*VREC(g_VarIndex)), 0)) - g_OptionBase) * 8; // bytes after dest[0]
                if (slen < 0)
                        slen = 0;
                if (slen > cap)
                        slen = cap;
                json_string = (char *)GetTempMemory(slen + 1);
                memcpy(json_string, (char *)&dest[1], slen);
                json_string[slen] = 0;
        }
        else
                StandardError(35);
        // the item path first: an error here must not find the arena allocated
        p = (char *)getCstring((unsigned char *)argv[2]);
        int len = strlen(p);
        cJSON_Hooks json_hooks = {json_malloc_hook, json_free_hook};
        cJSON_InitHooks(&json_hooks);
        json_arena_reset(); // ensure a clean arena (frees any stragglers from an aborted call)
        { /* the parser recurses once for each level of nesting, about 104 bytes a level (a PC3, threads Stage P5):
             as many levels as the stack has room for above its floor, and no more than cJSON's own limit */
                extern int cJSON_nesting_limit, cJSON_too_deep;
                uint32_t sp;
                READ_STACK_POINTER(sp);
                int room = (int)sp - (int)StackFloor - JSON_STACK_RESERVE;
                cJSON_nesting_limit = room > 0 ? room / JSON_STACK_LEVEL : 0;
                if (cJSON_nesting_limit > CJSON_NESTING_LIMIT)
                        cJSON_nesting_limit = CJSON_NESTING_LIMIT;
                cJSON_too_deep = 0;
        }
        cJSON *parse = cJSON_Parse(json_string);
        if (parse == NULL)
        {
                extern int cJSON_nesting_limit, cJSON_too_deep;
                json_arena_reset(); // a failed parse still allocated partial nodes (free hook is a no-op)
                if (cJSON_too_deep)
                        error("JSON nested more than % deep: no stack for more", cJSON_nesting_limit);
                error("Invalid JSON data");
        }
        root = parse;
        /* Walk the path: keys separated by '.', each followed by any number of
           [index], in any order, so a path may start with an index (a document
           that is an array) or end with one. A key is matched exactly, except
           the last one, which is matched regardless of case, as it always was.
           A key or an index longer than its buffer is an error, not an overrun. */
        i = 0;
        while (i < len && root != NULL)
        {
                if (p[i] == '[')
                {
                        k = 0;
                        i++;
                        while (i < len && p[i] != ']')
                        {
                                if (k >= (int)sizeof(num) - 1)
                                {
                                        json_arena_reset();
                                        error("Invalid JSON path");
                                }
                                num[k++] = p[i++];
                        }
                        if (i >= len || k == 0)
                        {
                                json_arena_reset();
                                error("Invalid JSON path"); // no ] or an empty []
                        }
                        num[k] = 0;
                        i++; // past the ]
                        root = cJSON_GetArrayItem(root, atoi(num));
                }
                else
                {
                        if (p[i] == '.')
                                i++; // the separator before a key
                        j = 0;
                        while (i < len && p[i] != '.' && p[i] != '[')
                        {
                                if (j >= (int)sizeof(field) - 1)
                                {
                                        json_arena_reset();
                                        error("Invalid JSON path");
                                }
                                field[j++] = p[i++];
                        }
                        field[j] = 0;
                        if (j)
                                root = (i >= len) ? cJSON_GetObjectItem(root, field) : cJSON_GetObjectItemCaseSensitive(root, field);
                }
        }

        if (cJSON_IsObject(root))
        {
                json_arena_reset();
                error("Not an item");
                return;
        }
        if (cJSON_IsInvalid(root))
        {
                json_arena_reset();
                error("Not an item");
                return;
        }
        if (cJSON_IsNumber(root))
        {
                tempd = root->valuedouble;

                if ((MMFLOAT)((int64_t)tempd) == tempd)
                        IntToStr(a, (int64_t)tempd, 10);
                else
                        FloatToStr(a, tempd, 0, STR_AUTO_PRECISION, ' '); // set the string value to be saved
                json_arena_reset();
                sret = (unsigned char *)a;
                sret = CtoM(sret);
                targ = T_STR;
                return;
        }
        if (cJSON_IsBool(root))
        {
                int64_t tempint;
                tempint = root->valueint;
                json_arena_reset();
                if (tempint)
                        strcpy((char *)sret, "true");
                else
                        strcpy((char *)sret, "false");
                sret = CtoM(sret);
                targ = T_STR;
                return;
        }
        if (cJSON_IsString(root))
        {
                if (strlen(root->valuestring) > MAXSTRLEN)
                {
                        json_arena_reset();
                        error("String too long");
                }
                strcpy(a, root->valuestring);
                json_arena_reset();
                sret = (unsigned char *)a;
                sret = CtoM(sret);
                targ = T_STR;
                return;
        }
        json_arena_reset();
        targ = T_STR;
        sret = (unsigned char *)a;
}
#endif
