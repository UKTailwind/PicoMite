/***********************************************************************************************************************
PicoMite MMBasic

Serial.c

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
#include "hardware/uart.h"
#include "hardware/irq.h"

// variables for com1
int com1 = 0;		  // true if COM1 is enabled
int com1_buf_size;	  // size of the buffer used to receive chars
int com1_baud = 0;	  // determines the baud rate
char *com1_interrupt; // pointer to the interrupt routine
int com1_ilevel;	  // number nbr of chars in the buffer for an interrupt
int com1_TX_complete = false;
unsigned char *com1Rx_buf;			   // pointer to the buffer for received characters
volatile int com1Rx_head, com1Rx_tail; // head and tail of the ring buffer for com1
unsigned char *com1Tx_buf;			   // pointer to the buffer for transmitted characters
volatile int com1Tx_head, com1Tx_tail; // head and tail of the ring buffer for com1
volatile int com1complete = 1;
uint16_t Rx1Buffer;
char com1_mode;				 // keeps track of the settings for com1
unsigned char com1_bit9 = 0; // used to track the 9th bit
extern uint32_t ticks_per_microsecond;

// variables for com2
int com2 = 0;		  // true if COM2 is enabled
/* Incremented on every COM1/COM2 close, invalidating C-side handles if
   BASIC closes and later reopens a port. */
static uint32_t serial_epoch[2];
int com2_buf_size;	  // size of the buffer used to receive chars
int com2_baud = 0;	  // determines the baud rate
char *com2_interrupt; // pointer to the interrupt routine
int com2_ilevel;	  // number nbr of chars in the buffer for an interrupt
int com2_TX_complete = false;
unsigned char *com2Rx_buf;			   // pointer to the buffer for received characters
volatile int com2Rx_head, com2Rx_tail; // head and tail of the ring buffer for com2 Rx
unsigned char *com2Tx_buf;			   // pointer to the buffer for transmitted characters
volatile int com2Tx_head, com2Tx_tail; // head and tail of the ring buffer for com2 Tx
volatile int com2complete = 1;
char com2_mode;				 // keeps track of the settings for com2
unsigned char com2_bit9 = 0; // used to track the 9th bit

// OPEN "COMn: baud, buf, int, =c": the interrupt is due while a character c is in the receive
// buffer (comN_ichar = c, comN_icount = how many). comN_ichar is -1 for the usual trigger, a
// number of characters (comN_ilevel). The receive paths count c in and SerialGetchar() counts it
// out; a c thrown away when a buffer overflows is counted out too. See SerialIntDue().
static int com1_ichar = -1, com2_ichar = -1;
static volatile int com1_icount, com2_icount;

// GPS NMEA line assembler, shared by the two UART interrupt handlers and the USB CDC
// receive callback. Appends one byte to the current 128-byte double buffer; on a line
// feed, or when the buffer is full, terminates the line, publishes it in gpsready and
// swaps buffers. Returns true when a line was completed. The terminator needs a slot,
// so the cut-off is 127 data bytes, not 128.
static inline __attribute__((always_inline)) bool GPSrxByte(char cc)
{
	*gpsbuf = cc;
	gpsbuf++;
	gpscount++;
	if (cc == 10 || gpscount == 127)
	{
		*gpsbuf = 0;
		gpscount = 0;
		GPSlineUs = time_us_32(); // (when the line was finished: the clock is set from it, core/Clock.c ClockGPS)
		if (gpscurrent)
		{
			gpscurrent = 0;
			gpsbuf = gpsbuf1;
			gpsready = gpsbuf2;
		}
		else
		{
			gpscurrent = 1;
			gpsbuf = gpsbuf2;
			gpsready = gpsbuf1;
		}
		return true;
	}
	return false;
}

#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
// variables for the Bluetooth serial device (COM7, bluetooth/BTSerial.c)
#include "BTSerial.h"
int com7 = 0;						   // true if COM7 is open
int com7_buf_size;					   // size of the buffer used to receive chars
char *com7_interrupt;				   // pointer to the interrupt routine
int com7_ilevel;					   // number of chars in buffer for an interrupt
unsigned char *com7Rx_buf;			   // pointer to the buffer for received characters
volatile int com7Rx_head, com7Rx_tail; // head and tail of the ring buffer for com7
static int com7_ichar = -1;			   // =c trigger character, -1 = none (see com1_ichar)
static int com7_icount;				   // trigger characters in the buffer (main loop only)

// COM7 opened AS GPS: the queued bytes go to the NMEA line assembler only while no finished
// line waits for processgps(). Bluetooth delivers several lines at once, and the assembler
// holds just one, so feeding them all straight in lost lines (and could rewrite the one being
// parsed). processgps() calls this again once it has taken a line.
void SerialBTGpsFeed(void)
{
	if (!com7 || GPSchannel != 7 || com7Rx_buf == NULL)
		return;
	while (gpsready == NULL && com7Rx_head != com7Rx_tail)
	{
		char c = com7Rx_buf[com7Rx_tail];
		com7Rx_tail = (com7Rx_tail + 1) % com7_buf_size;
		if ((unsigned char)c == com7_ichar)
			com7_icount--; // a trigger character read (an =c given with AS GPS)
		GPSrxByte(c);
	}
}

// Bytes from the Bluetooth serial device. Called by BTSerial.c in btstack's context, inside
// the main loop's poll: they go to the receive buffer, and on to the NMEA line assembler
// when COM7 was opened AS GPS. A closed port drops them.
void SerialBTReceive(const uint8_t *data, int len)
{
	if (!com7 || com7Rx_buf == NULL)
		return;
	bool trig = false;
	for (int i = 0; i < len; i++)
	{
		com7Rx_buf[com7Rx_head] = data[i];
		int next = (com7Rx_head + 1) % com7_buf_size;
		if (next == com7Rx_tail)
		{
			if (com7Rx_buf[com7Rx_tail] == com7_ichar)
				com7_icount--; // a trigger character thrown away
			com7Rx_tail = (com7Rx_tail + 1) % com7_buf_size;
		}
		com7Rx_head = next;
		if (data[i] == com7_ichar)
		{
			com7_icount++;
			trig = true;
		}
	}
	if (GPSchannel == 7)
	{
		SerialBTGpsFeed();
		return;
	}
	if (com7_ichar >= 0)
	{ // =c: signal the COM interrupt when the trigger character has arrived
		if (trig)
			IntSignal();
	}
	else if (com7_interrupt != NULL)
	{ // signal the COM interrupt if the buffer is at or above its level
		int n = com7Rx_head - com7Rx_tail;
		if (n < 0)
			n += com7_buf_size;
		if (n >= com7_ilevel)
			IntSignal();
	}
}
#endif

// variables for USB CDC host ports (COM3-COM6)
#ifdef USBKEYBOARD
#include "tusb.h"
#include "Audio.h"
#include "Connect.h"
#include "Remove.h"

int com3 = 0;						   // true if COM3 (CDC idx 0) is enabled
int com3_buf_size;					   // size of the buffer used to receive chars
char *com3_interrupt;				   // pointer to the interrupt routine
int com3_ilevel;					   // number of chars in buffer for an interrupt
unsigned char *com3Rx_buf;			   // pointer to the buffer for received characters
volatile int com3Rx_head, com3Rx_tail; // head and tail of the ring buffer for com3

int com4 = 0;						   // true if COM4 (CDC idx 1) is enabled
int com4_buf_size;					   // size of the buffer used to receive chars
char *com4_interrupt;				   // pointer to the interrupt routine
int com4_ilevel;					   // number of chars in buffer for an interrupt
unsigned char *com4Rx_buf;			   // pointer to the buffer for received characters
volatile int com4Rx_head, com4Rx_tail; // head and tail of the ring buffer for com4

int com5 = 0;						   // true if COM5 (CDC idx 2) is enabled
int com5_buf_size;					   // size of the buffer used to receive chars
char *com5_interrupt;				   // pointer to the interrupt routine
int com5_ilevel;					   // number of chars in buffer for an interrupt
unsigned char *com5Rx_buf;			   // pointer to the buffer for received characters
volatile int com5Rx_head, com5Rx_tail; // head and tail of the ring buffer for com5

int com6 = 0;						   // true if COM6 (CDC idx 3) is enabled
int com6_buf_size;					   // size of the buffer used to receive chars
char *com6_interrupt;				   // pointer to the interrupt routine
int com6_ilevel;					   // number of chars in buffer for an interrupt
unsigned char *com6Rx_buf;			   // pointer to the buffer for received characters
volatile int com6Rx_head, com6Rx_tail; // head and tail of the ring buffer for com6

// Helper arrays indexed by CDC idx (0-3) to access per-port state
// These pointers are set once at startup and provide a uniform way to
// access per-port variables from callbacks without large switch/if chains.
static int *cdc_com_flag[4];		  // -> com3..com6
static int *cdc_buf_size[4];		  // -> com3_buf_size..com6_buf_size
static unsigned char **cdc_rx_buf[4]; // -> com3Rx_buf..com6Rx_buf
static volatile int *cdc_rx_head[4];  // -> com3Rx_head..com6Rx_head
static volatile int *cdc_rx_tail[4];  // -> com3Rx_tail..com6Rx_tail
static char **cdc_interrupt[4];		  // -> com3_interrupt..com6_interrupt
static int *cdc_ilevel[4];			  // -> com3_ilevel..com6_ilevel
static uint32_t cdc_baud[4];		  // stored baud rate per CDC port for SET_LINE_CODING
static int cdc_ichar[4] = {-1, -1, -1, -1}; // =c trigger character per CDC port, -1 = none (see com1_ichar)
static int cdc_icount[4];					 // trigger characters in each buffer (main loop only)

static bool cdc_arrays_inited = false;
static void cdc_init_arrays(void)
{
	if (cdc_arrays_inited)
		return;
	cdc_com_flag[0] = &com3;
	cdc_com_flag[1] = &com4;
	cdc_com_flag[2] = &com5;
	cdc_com_flag[3] = &com6;
	cdc_buf_size[0] = &com3_buf_size;
	cdc_buf_size[1] = &com4_buf_size;
	cdc_buf_size[2] = &com5_buf_size;
	cdc_buf_size[3] = &com6_buf_size;
	cdc_rx_buf[0] = &com3Rx_buf;
	cdc_rx_buf[1] = &com4Rx_buf;
	cdc_rx_buf[2] = &com5Rx_buf;
	cdc_rx_buf[3] = &com6Rx_buf;
	cdc_rx_head[0] = &com3Rx_head;
	cdc_rx_head[1] = &com4Rx_head;
	cdc_rx_head[2] = &com5Rx_head;
	cdc_rx_head[3] = &com6Rx_head;
	cdc_rx_tail[0] = &com3Rx_tail;
	cdc_rx_tail[1] = &com4Rx_tail;
	cdc_rx_tail[2] = &com5Rx_tail;
	cdc_rx_tail[3] = &com6Rx_tail;
	cdc_interrupt[0] = &com3_interrupt;
	cdc_interrupt[1] = &com4_interrupt;
	cdc_interrupt[2] = &com5_interrupt;
	cdc_interrupt[3] = &com6_interrupt;
	cdc_ilevel[0] = &com3_ilevel;
	cdc_ilevel[1] = &com4_ilevel;
	cdc_ilevel[2] = &com5_ilevel;
	cdc_ilevel[3] = &com6_ilevel;
	cdc_arrays_inited = true;
}

// Fixed mapping: COM3 = CDC idx 0 (ch 5), COM4 = idx 1 (ch 6), COM5 = idx 2 (ch 7), COM6 = idx 3 (ch 8)

extern volatile int USBSoundFlag; /* deferred connect/disconnect chime (USBKeyboard.c) */

// TinyUSB CDC host callbacks
void tuh_cdc_mount_cb(uint8_t idx)
{
	if (idx >= 4)
		return;
	cdc_init_arrays();
	USBSoundFlag = 1; /* defer the chime to routinechecks(), off the tuh_task path */
	if (!CurrentLinePtr)
	{
		MMPrintString("USB CDC Device Connected on channel ");
		PInt(idx + 5);
		MMPrintString(" (COM");
		PInt(idx + 3);
		MMPrintString(")\r\n> ");
	}
	// If the port was already open by BASIC, re-assert DTR/RTS and line coding for seamless reconnect
	if (*cdc_com_flag[idx])
	{
		cdc_line_coding_t coding = {cdc_baud[idx], CDC_LINE_CODING_STOP_BITS_1, CDC_LINE_CODING_PARITY_NONE, 8};
		if (!tuh_cdc_set_line_coding(idx, &coding, NULL, 0))
			tuh_cdc_set_baudrate(idx, cdc_baud[idx], NULL, 0); // fallback for FTDI/CP210x
		tuh_cdc_set_control_line_state(idx, CDC_CONTROL_LINE_STATE_DTR | CDC_CONTROL_LINE_STATE_RTS, NULL, 0);
		tuh_cdc_rx_enable(idx, true); // receiving is off at mount (see the OPEN below)
	}
}

void tuh_cdc_umount_cb(uint8_t idx)
{
	if (idx >= 4)
		return;
	// If the port is open by BASIC, keep the state intact so reconnection works
	// transparently. Only print a message. SerialPutchar already guards on tuh_cdc_mounted().
	USBSoundFlag = -1; /* defer the chime */
	if (!CurrentLinePtr)
	{
		MMPrintString("USB CDC Device Disconnected on channel ");
		PInt(idx + 5);
		MMPrintString(" (COM");
		PInt(idx + 3);
		MMPrintString(")\r\n> ");
	}
	// Don't tear down BASIC state here - the port stays "open" so that
	// a reconnect resumes transparently. Cleanup happens in SerialClose.
}

void tuh_cdc_rx_cb(uint8_t idx)
{
	uint8_t buf[64];
	if (idx >= 4)
	{
		while (tuh_cdc_read(idx, buf, sizeof(buf)) > 0)
		{
		}
		return;
	}
	cdc_init_arrays();

	if (GPSchannel == idx + 3 && *cdc_com_flag[idx])
	{
		// This port was opened AS GPS: feed the NMEA line assembler instead of the ring buffer,
		// exactly as the UART interrupt handlers do. Nothing else happens here - parsing and
		// the monitor print run from processgps() in the main loop. No I/O in USB callbacks.
		uint32_t count;
		while ((count = tuh_cdc_read(idx, buf, sizeof(buf))) > 0)
		{
			for (uint32_t i = 0; i < count; i++)
				GPSrxByte(buf[i]);
		}
	}
	else if (*cdc_com_flag[idx] && *cdc_rx_buf[idx] != NULL)
	{
		uint32_t count;
		int bsize = *cdc_buf_size[idx];
		unsigned char *rxbuf = *cdc_rx_buf[idx];
		volatile int *head = cdc_rx_head[idx];
		volatile int *tail = cdc_rx_tail[idx];
		int ichar = cdc_ichar[idx];
		bool got = false, trig = false;
		while ((count = tuh_cdc_read(idx, buf, sizeof(buf))) > 0)
		{
			got = true;
			for (uint32_t i = 0; i < count; i++)
			{
				rxbuf[*head] = buf[i];
				int next = (*head + 1) % bsize;
				if (next == *tail)
				{
					if (rxbuf[*tail] == ichar)
						cdc_icount[idx]--; // a trigger character thrown away
					*tail = (*tail + 1) % bsize;
				}
				*head = next;
				if (buf[i] == ichar)
				{
					cdc_icount[idx]++;
					trig = true;
				}
			}
		}
		if (ichar >= 0)
		{ // =c: signal the COM interrupt when the trigger character has arrived
			if (trig)
				IntSignal();
		}
		else if (got && *cdc_interrupt[idx] != NULL)
		{ // signal the COM interrupt if the buffer is at or above its level
			int n = *head - *tail;
			if (n < 0)
				n += bsize;
			if (n >= *cdc_ilevel[idx])
				IntSignal();
		}
	}
	else
	{
		// Port not open - drain the FIFO anyway to prevent the device from blocking
		while (tuh_cdc_read(idx, buf, sizeof(buf)) > 0)
		{
		}
	}
}

void tuh_cdc_tx_complete_cb(uint8_t idx)
{
	// TX complete - nothing special needed, writes are synchronous from BASIC's perspective
}
#endif // USBKEYBOARD
// uart interrupt handler
void on_uart_irq0()
{
	if (uart_is_readable(uart0))
	{
		char cc = uart_getc(uart0);
		if (!(Option.SerialConsole & 1))
		{
			if (GPSchannel == 1 || PinDef[Option.GPSTX].mode & UART0TX)
			{
				GPSrxByte(cc);
			}
			else
			{
				com1Rx_buf[com1Rx_head] = cc;					 // store the byte in the ring buffer
				com1Rx_head = (com1Rx_head + 1) % com1_buf_size; // advance the head of the queue
				if (com1Rx_head == com1Rx_tail)
				{ // if the buffer has overflowed
					if (com1Rx_buf[com1Rx_tail] == com1_ichar)
						com1_icount--;								 // a trigger character thrown away
					com1Rx_tail = (com1Rx_tail + 1) % com1_buf_size; // throw away the oldest char
				}
				if (com1_ichar >= 0)
				{ // =c: signal the COM1 interrupt when the trigger character arrives
					if ((unsigned char)cc == com1_ichar)
					{
						com1_icount++;
						IntSignal();
					}
				}
				else if (com1_interrupt != NULL)
				{ // signal the COM1 interrupt on the byte that brings the buffer up to its level
					int n = com1Rx_head - com1Rx_tail;
					if (n < 0)
						n += com1_buf_size;
					if (n == com1_ilevel)
						IntSignal();
				}
			}
		}
		else
		{
			ConsoleRxBuf[ConsoleRxBufHead] = cc; // store the byte in the ring buffer
			if (BreakKey && ConsoleRxBuf[ConsoleRxBufHead] == BreakKey)
			{										 // if the user wants to stop the progran
				MMAbort = true;						 // set the flag for the interpreter to see
				ConsoleRxBufHead = ConsoleRxBufTail; // empty the buffer
			}
			else if (PrtScrTake(cc))
				; // OPTION PRINTSCREEN ON: the running program's screenshot (FileIO.c), not a key
			else if (cc == keyselect && KeyInterrupt != NULL)
			{
				Keycomplete = true; // ON KEY k: signal the interrupt, don't buffer the key
				IntSignal();
			}
			else
			{
				ConsoleRxBufHead = (ConsoleRxBufHead + 1) % CONSOLE_RX_BUF_SIZE; // advance the head of the queue
				if (ConsoleRxBufHead == ConsoleRxBufTail)
				{																	 // if the buffer has overflowed
					ConsoleRxBufTail = (ConsoleRxBufTail + 1) % CONSOLE_RX_BUF_SIZE; // throw away the oldest char
				}
				if (OnKeyGOSUB != NULL)
					IntSignal(); // ON KEY: a key is waiting
			}
		}
	}
	if (uart_is_writable(uart0))
	{
		if (!(Option.SerialConsole & 1))
		{
			if (com1Tx_head != com1Tx_tail)
			{
				uart_putc_raw(uart0, com1Tx_buf[com1Tx_tail]);
				com1Tx_tail = (com1Tx_tail + 1) % TX_BUFFER_SIZE; // advance the tail of the queue
			}
			else
			{
				uart_set_irq_enables(uart0, true, false);
				com1_TX_complete = true;
			}
		}
		else
		{
			if (ConsoleTxBufTail != ConsoleTxBufHead)
			{
				uart_putc_raw(uart0, ConsoleTxBuf[ConsoleTxBufTail]);
				ConsoleTxBufTail = (ConsoleTxBufTail + 1) % CONSOLE_TX_BUF_SIZE; // advance the tail of the queue
			}
			else
			{
				uart_set_irq_enables(uart0, true, false);
			}
		}
	}
}
void on_uart_irq1()
{
	if (uart_is_readable(uart1))
	{
		char cc = uart_getc(uart1);
		if (!(Option.SerialConsole & 2))
		{
			if (GPSchannel == 2 || PinDef[Option.GPSTX].mode & UART1TX)
			{
				GPSrxByte(cc);
			}
			else
			{
				com2Rx_buf[com2Rx_head] = cc;					 // store the byte in the ring buffer
				com2Rx_head = (com2Rx_head + 1) % com2_buf_size; // advance the head of the queue
				if (com2Rx_head == com2Rx_tail)
				{ // if the buffer has overflowed
					if (com2Rx_buf[com2Rx_tail] == com2_ichar)
						com2_icount--;								 // a trigger character thrown away
					com2Rx_tail = (com2Rx_tail + 1) % com2_buf_size; // throw away the oldest char
				}
				if (com2_ichar >= 0)
				{ // =c: signal the COM2 interrupt when the trigger character arrives
					if ((unsigned char)cc == com2_ichar)
					{
						com2_icount++;
						IntSignal();
					}
				}
				else if (com2_interrupt != NULL)
				{ // signal the COM2 interrupt on the byte that brings the buffer up to its level
					int n = com2Rx_head - com2Rx_tail;
					if (n < 0)
						n += com2_buf_size;
					if (n == com2_ilevel)
						IntSignal();
				}
			}
		}
		else
		{
			ConsoleRxBuf[ConsoleRxBufHead] = cc; // store the byte in the ring buffer
			if (BreakKey && ConsoleRxBuf[ConsoleRxBufHead] == BreakKey)
			{										 // if the user wants to stop the progran
				MMAbort = true;						 // set the flag for the interpreter to see
				ConsoleRxBufHead = ConsoleRxBufTail; // empty the buffer
			}
			else if (PrtScrTake(cc))
				; // OPTION PRINTSCREEN ON: the running program's screenshot (FileIO.c), not a key
			else if (cc == keyselect && KeyInterrupt != NULL)
			{
				Keycomplete = true; // ON KEY k: signal the interrupt, don't buffer the key
				IntSignal();
			}
			else
			{
				ConsoleRxBufHead = (ConsoleRxBufHead + 1) % CONSOLE_RX_BUF_SIZE; // advance the head of the queue
				if (ConsoleRxBufHead == ConsoleRxBufTail)
				{																	 // if the buffer has overflowed
					ConsoleRxBufTail = (ConsoleRxBufTail + 1) % CONSOLE_RX_BUF_SIZE; // throw away the oldest char
				}
				if (OnKeyGOSUB != NULL)
					IntSignal(); // ON KEY: a key is waiting
			}
		}
	}
	if (uart_is_writable(uart1))
	{
		if (!(Option.SerialConsole & 2))
		{
			if (com2Tx_head != com2Tx_tail)
			{
				uart_putc_raw(uart1, com2Tx_buf[com2Tx_tail]);
				com2Tx_tail = (com2Tx_tail + 1) % TX_BUFFER_SIZE; // advance the tail of the queue
			}
			else
			{
				uart_set_irq_enables(uart1, true, false);
				com2_TX_complete = true;
			}
		}
		else
		{
			if (ConsoleTxBufTail != ConsoleTxBufHead)
			{
				uart_putc_raw(uart1, ConsoleTxBuf[ConsoleTxBufTail]);
				ConsoleTxBufTail = (ConsoleTxBufTail + 1) % CONSOLE_TX_BUF_SIZE; // advance the tail of the queue
			}
			else
			{
				uart_set_irq_enables(uart1, true, false);
			}
		}
	}
}

/***************************************************************************************************
Initialise the serial function including the timer and interrupts.
****************************************************************************************************/

#define UART_ID (uart ? uart1 : uart0)
void invert_serial(int uart)
{
	int txpin, rxpin;
	if (uart == 0)
	{
		txpin = PinDef[UART0TXpin].GPno;
		rxpin = PinDef[UART0RXpin].GPno;
	}
	else
	{
		txpin = PinDef[UART1TXpin].GPno;
		rxpin = PinDef[UART1RXpin].GPno;
	}
	gpio_set_outover(txpin, GPIO_OVERRIDE_INVERT);
	gpio_set_inover(rxpin, GPIO_OVERRIDE_INVERT);
}
void MIPS16 setupuart(int uart, int s2, int parity, int b7, int baud, int inv)
{
	if (inv) // before uart_init, so the enabled UART never drives a non-inverted idle level onto TX
		invert_serial(uart);
	uart_init(UART_ID, baud);
	uart_set_hw_flow(UART_ID, false, false);
	uart_set_format(UART_ID, b7, s2, parity);
	uart_set_fifo_enabled(UART_ID, false);
	int UART_IRQ = (UART_ID == uart0 ? UART0_IRQ : UART1_IRQ);
	if (uart)
	{
		irq_set_exclusive_handler(UART_IRQ, on_uart_irq1);
		irq_set_enabled(UART_IRQ, true);
	}
	else
	{
		irq_set_exclusive_handler(UART_IRQ, on_uart_irq0);
		irq_set_enabled(UART_IRQ, true);
	}
	uart_set_irq_enables(UART_ID, true, false);
	uart_set_irq_enables(UART_ID, true, false);
}
#ifdef USBKEYBOARD
// Undo a half-opened COM3-COM6 and report the request the USB device did not accept
static void cdc_open_failed(int comnbr, const char *what)
{
	int cdc_idx = comnbr - 3;
	tuh_cdc_rx_enable(cdc_idx, false); // the port is not opened: no IN transfer left armed
	*cdc_com_flag[cdc_idx] = false;
	*cdc_interrupt[cdc_idx] = NULL;
	if (*cdc_rx_buf[cdc_idx] != NULL)
	{
		FreeMemory(*cdc_rx_buf[cdc_idx]);
		*cdc_rx_buf[cdc_idx] = NULL;
	}
	char errmsg[64];
	sprintf(errmsg, "COM%d: USB device did not accept %s", comnbr, what);
	error(errmsg);
}
#endif // USBKEYBOARD
/***************************************************************************************************
Initialise the serial function including the timer and interrupts.
****************************************************************************************************/
typedef struct {
	int baud, rx_size, bits, parity, stop_bits, invert;
} serial_direct_config;

/* The native C entry bypasses getargs(); both paths use the same UART
   setup, pin reservations, ring buffers and teardown below. */
static void MIPS16 serial_open_impl(unsigned char *spec, const serial_direct_config *direct)
{
	int baud, i, s2, parity, b7, bufsize, inv = 0, ilevel = 1;
	int ichar = -1; // the interrupt's trigger: -1 = ilevel characters, else the character with this value (=n)
	char *interrupt;

	if (direct)
	{
		if (spec[3] != '1' && spec[3] != '2')
			error("Invalid COM port");
		if (direct->baud < Option.CPU_Speed * 1000 / 16 / 65535 || direct->baud > 921600)
			error("Invalid baud rate");
		if (direct->rx_size < 2 || direct->rx_size > 65536 ||
		    (direct->bits != 7 && direct->bits != 8) ||
		    (direct->stop_bits != 1 && direct->stop_bits != 2) ||
		    (direct->parity < UART_PARITY_NONE || direct->parity > UART_PARITY_ODD) ||
		    (direct->invert != 0 && direct->invert != 1))
			error("Invalid COM specification");
		baud = direct->baud;
		bufsize = direct->rx_size;
		b7 = direct->bits;
		parity = direct->parity;
		s2 = direct->stop_bits;
		inv = direct->invert;
		interrupt = NULL;
	}
	else
	{
	getargs(&spec, 21, (unsigned char *)":,"); // BASIC COM specification
	if (argc != 2 && (argc & 0x01) == 0)
		error("COM specification");

	b7 = 8;
	parity = UART_PARITY_NONE;
	s2 = 1;
	for (i = 0; i < 5; i++)
	{
		if (str_equal(argv[argc - 1], (unsigned char *)"EVEN"))
		{
			if (parity)
				SyntaxError();
			else
			{
				parity = UART_PARITY_EVEN;
				argc -= 2;
			} // set even parity
		}
		if (str_equal(argv[argc - 1], (unsigned char *)"ODD"))
		{
			if (parity)
				SyntaxError();
			else
			{
				parity = UART_PARITY_ODD;
				argc -= 2;
			} // set even parity
		}
		if (str_equal(argv[argc - 1], (unsigned char *)"INV"))
		{
			inv = 1;
			argc -= 2;
		}; // invert the serial port
		if (str_equal(argv[argc - 1], (unsigned char *)"DE"))
			error("DE not Supported"); // get the two stop bit option
		if (str_equal(argv[argc - 1], (unsigned char *)"OC"))
			error("OC not Supported"); // get the two stop bit option
		if (str_equal(argv[argc - 1], (unsigned char *)"9BIT"))
			error("9BIT not Supported"); // get the two stop bit option
		if (str_equal(argv[argc - 1], (unsigned char *)"S2"))
		{
			s2 = 2;
			argc -= 2;
		} // get the two stop bit option
		if (str_equal(argv[argc - 1], (unsigned char *)"7BIT"))
		{
			b7 = 7;
			argc -= 2;
		} // set the 7 bit byte option
	}
	if (argc < 1 || argc > 9)
		error("COM specification");

	if (argc >= 3 && *argv[2])
	{
		baud = getint(argv[2], Option.CPU_Speed * 1000 / 16 / 65535, 921600); // get the baud rate as a number
	}
	else
		baud = COM_DEFAULT_BAUD_RATE;

	if (argc >= 5 && *argv[4])
		bufsize = getinteger(argv[4]); // get the buffer size as a number
	else
		bufsize = COM_DEFAULT_BUF_SIZE;

	if (argc >= 7)
	{
		IntSignal(); // the receive paths signal when the buffer reaches the level
		argv[6] = (unsigned char *)strupr((char *)argv[6]);
		interrupt = (char *)GetIntAddress(argv[6]); // get the interrupt location
	}
	else
		interrupt = NULL;

	if (argc == 9)
	{
		if (*argv[8] == '=')
			ichar = getint(argv[8] + 1, 1, 255); // =n: interrupt when the character with ASCII value n arrives
		else
		{
			ilevel = getinteger(argv[8]); // get the buffer level for interrupt as a number
			if (ilevel < 1 || ilevel > bufsize)
				error("COM specification");
		}
	}
	else
		ilevel = 1;

	/*	if(argc >= 11) {
			IntSignal();
			argv[6]=strupr(argv[10]);
			TXinterrupt = GetIntAddress(argv[10]);							// get the interrupt location
		} else
			TXinterrupt = NULL;
	*/
	}

	if (spec[3] == '1')
	{
		///////////////////////////////// this is COM1 ////////////////////////////////////

		if (com1)
			StandardError(31);
		if (UART0TXpin == 99 || UART0RXpin == 99)
			error("Pins not set for COM1");

		com1_buf_size = bufsize; // extracted from the comspec above
		com1_interrupt = interrupt;
		com1_ilevel = ilevel;
		com1_ichar = ichar;

		// setup for receive
		com1Rx_buf = GetMemory(com1_buf_size); // setup the buffer
		com1Rx_head = com1Rx_tail = 0;
		com1_icount = 0;
		ExtCfg(UART0RXpin, EXT_COM_RESERVED, 0); // reserve the pin for com use

		// setup for transmit
		com1Tx_buf = GetMemory(TX_BUFFER_SIZE); // setup the buffer
		com1Tx_head = com1Tx_tail = 0;
		ExtCfg(UART0TXpin, EXT_COM_RESERVED, 0);

		setupuart(0, s2, parity, b7, baud, inv);
		com1_baud = baud; // remember so the baud can be re-applied if CPU speed changes
		com1 = true;
		uSec(1000);
		com1Rx_head = com1Rx_tail = 0;
		com1_icount = 0;
		com1Tx_head = com1Tx_tail = 0;
	}
	else if (spec[3] == '2')
	{
		///////////////////////////////// this is COM2 ////////////////////////////////////

		if (com2)
			StandardError(31);
		if (UART1TXpin == 99 || UART1RXpin == 99)
			error("Pins not set for COM2");

		com2_buf_size = bufsize; // extracted from the comspec above
		com2_interrupt = interrupt;
		com2_ilevel = ilevel;
		com2_ichar = ichar;
		//		com2_TX_interrupt = TXinterrupt;
		//		com2_TX_complete = false;

		// setup for receive
		com2Rx_buf = GetMemory(com2_buf_size); // setup the buffer
		com2Rx_head = com2Rx_tail = 0;
		com2_icount = 0;
		ExtCfg(UART1RXpin, EXT_COM_RESERVED, 0); // reserve the pin for com use

		// setup for transmit
		com2Tx_buf = GetMemory(TX_BUFFER_SIZE); // setup the buffer
		com2Tx_head = com2Tx_tail = 0;
		ExtCfg(UART1TXpin, EXT_COM_RESERVED, 0); // reserve the pin for com use
		setupuart(1, s2, parity, b7, baud, inv);
		com2_baud = baud; // remember so the baud can be re-applied if CPU speed changes
		com2 = true;
		uSec(1000);
		com2Rx_head = com2Rx_tail = 0;
		com2_icount = 0;
		com2Tx_head = com2Tx_tail = 0;
	}
#ifdef USBKEYBOARD
	else if (spec[3] >= '3' && spec[3] <= '6')
	{
		///////////////////////////////// this is COM3-COM6 (USB CDC host) ////////////////////////////////////
		int comnbr = spec[3] - '0'; // 3, 4, 5 or 6
		int cdc_idx = comnbr - 3;	// 0, 1, 2 or 3

		cdc_init_arrays();

		if (*cdc_com_flag[cdc_idx])
			StandardError(31);

		if (!tuh_cdc_mounted(cdc_idx))
		{
			char errmsg[48];
			sprintf(errmsg, "No USB CDC device on channel %d for COM%d", cdc_idx + 5, comnbr);
			error(errmsg);
		}

		*cdc_buf_size[cdc_idx] = bufsize;
		*cdc_interrupt[cdc_idx] = interrupt;
		*cdc_ilevel[cdc_idx] = ilevel;
		cdc_ichar[cdc_idx] = ichar;

		// setup for receive
		*cdc_rx_buf[cdc_idx] = GetMemory(bufsize);
		*cdc_rx_head[cdc_idx] = 0;
		*cdc_rx_tail[cdc_idx] = 0;
		cdc_icount[cdc_idx] = 0;

		*cdc_com_flag[cdc_idx] = true;

		// Receive only while the port is open: cdc_host no longer keeps an IN transfer pending on every adapter,
		// so one that is not open takes no turns on the pipe the RP2 host shares between bulk and control transfers.
		// Turned on first: what the device held while the port was closed (a CH340 keeps 64 bytes) comes in during
		// the requests below and is thrown away at the end, so the port starts empty, as COM1 and COM2 do.
		tuh_cdc_rx_enable(cdc_idx, true);

		// Both requests below block, and res gets the outcome of each one actually sent. One never
		// sent (an ACM device that declares no line-state support) leaves res at XFER_RESULT_INVALID
		// and is not an error. One the device failed or never answered is: without DTR a PicoMite at
		// the other end ignores what it is sent and sends nothing back. A stalled DTR/RTS is the device
		// saying it has no such request (the Microbridge stalls every one), so the port opens without
		// them (issue #151); a stalled baud rate is still an error.
		xfer_result_t res = XFER_RESULT_INVALID;

		// Send SET_LINE_CODING with the requested baud rate (essential for USB-UART bridges like CH340)
		cdc_baud[cdc_idx] = baud;
		cdc_line_coding_t coding = {baud, CDC_LINE_CODING_STOP_BITS_1, CDC_LINE_CODING_PARITY_NONE, 8};
		if (!tuh_cdc_set_line_coding(cdc_idx, &coding, NULL, (uintptr_t)&res) && res == XFER_RESULT_INVALID)
			tuh_cdc_set_baudrate(cdc_idx, baud, NULL, (uintptr_t)&res); // fallback for FTDI/CP210x
		if (res != XFER_RESULT_INVALID && res != XFER_RESULT_SUCCESS)
			cdc_open_failed(comnbr, "the baud rate");

		// Assert DTR (and RTS) to signal the device we are ready
		res = XFER_RESULT_INVALID;
		tuh_cdc_set_control_line_state(cdc_idx, CDC_CONTROL_LINE_STATE_DTR | CDC_CONTROL_LINE_STATE_RTS, NULL, (uintptr_t)&res);
		if (res != XFER_RESULT_INVALID && res != XFER_RESULT_SUCCESS && res != XFER_RESULT_STALLED)
			cdc_open_failed(comnbr, "DTR/RTS");

		// The device can hand over what it held in more than one transfer: keep USB running 5 ms (five frames) for
		// the rest of it (on the Colour Maximite 2, 1 open in 40 still got old bytes without this; none in 120 with
		// it), then throw it all away (issue #118).
		for (uint32_t t0 = time_us_32(); time_us_32() - t0 < 5000;)
			tuh_task();
		tuh_cdc_read_clear(cdc_idx);
		*cdc_rx_head[cdc_idx] = *cdc_rx_tail[cdc_idx] = 0;
		cdc_icount[cdc_idx] = 0;
	}
#endif // USBKEYBOARD
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
	else if (spec[3] == '7')
	{
		///////////////////////////////// this is COM7 (Bluetooth serial device) ////////////////////////////////////
		// The baud rate is accepted and ignored: RFCOMM has none. A remembered device that is not
		// connected is reconnected while the port is open (BTSerial.c).
		if (com7)
			StandardError(31);
		if (!bt_serial_known())
			error("No Bluetooth serial device for COM7 - use BLUETOOTH CONNECT");
		com7_buf_size = bufsize;
		com7_interrupt = interrupt;
		com7_ilevel = ilevel;
		com7_ichar = ichar;
		com7Rx_buf = GetMemory(bufsize);
		com7Rx_head = com7Rx_tail = 0;
		com7_icount = 0;
		com7 = true;
		bt_serial_port_opened();
	}
#endif
}

void MIPS16 SerialOpen(unsigned char *spec)
{
	serial_open_impl(spec, NULL);
}

void SerialOpenTyped(int port, int baud, int rx_size, int bits, int parity, int stop_bits, int invert)
{
	unsigned char name[] = "COM1:";
	serial_direct_config direct = {baud, rx_size, bits, parity, stop_bits, invert};
	if (port < 1 || port > 2)
		error("Invalid COM port");
	name[3] = '0' + port;
	serial_open_impl(name, &direct);
}

unsigned SerialPortEpoch(int port)
{
	return port == 1 || port == 2 ? serial_epoch[port - 1] : 0;
}

int SerialPortIsOpen(int port)
{
	return port == 1 ? com1 : port == 2 ? com2 : 0;
}

/* Both the software queue and the UART shift register must be empty. */
int SerialTxIdle(int port)
{
	if (!SerialPortIsOpen(port) || SerialTxStatus(port))
		return 0;
	return (uart_get_hw(port == 1 ? uart0 : uart1)->fr & UART_UARTFR_BUSY_BITS) == 0;
}

/***************************************************************************************************
Close a serial port.
****************************************************************************************************/
void MIPS16 SerialClose(int comnbr)
{

	if (comnbr == 1 && com1)
	{
		serial_epoch[0]++;
		uart_deinit(uart0);
		com1 = false;
		com1_interrupt = NULL;
		if (UART0RXpin != 99)
			ExtCfg(UART0RXpin, EXT_NOT_CONFIG, 0);
		if (UART0TXpin != 99)
			ExtCfg(UART0TXpin, EXT_NOT_CONFIG, 0);
		if (com1Rx_buf != NULL)
		{
			FreeMemory(com1Rx_buf);
			com1Rx_buf = NULL;
		}
		if (com1Tx_buf != NULL)
		{
			FreeMemory(com1Tx_buf);
			com1Tx_buf = NULL;
		}
	}

	else if (comnbr == 2 && com2)
	{
		serial_epoch[1]++;
		uart_deinit(uart1);
		com2 = false;
		com2_interrupt = NULL;
		if (UART1RXpin != 99)
			ExtCfg(UART1RXpin, EXT_NOT_CONFIG, 0);
		if (UART1TXpin != 99)
			ExtCfg(UART1TXpin, EXT_NOT_CONFIG, 0);
		if (com2Rx_buf != NULL)
		{
			FreeMemory(com2Rx_buf);
			com2Rx_buf = NULL;
		}
		if (com2Tx_buf != NULL)
		{
			FreeMemory(com2Tx_buf);
			com2Tx_buf = NULL;
		}
	}
#ifdef USBKEYBOARD
	else if (comnbr >= 3 && comnbr <= 6)
	{
		int cdc_idx = comnbr - 3;
		cdc_init_arrays();
		if (*cdc_com_flag[cdc_idx])
		{
			if (tuh_cdc_mounted(cdc_idx))
			{
				tuh_cdc_set_control_line_state(cdc_idx, 0, NULL, 0);
				tuh_cdc_rx_enable(cdc_idx, false); // no IN transfer pending while the port is closed
			}
			*cdc_com_flag[cdc_idx] = false;
			*cdc_interrupt[cdc_idx] = NULL;
			if (*cdc_rx_buf[cdc_idx] != NULL)
			{
				FreeMemory(*cdc_rx_buf[cdc_idx]);
				*cdc_rx_buf[cdc_idx] = NULL;
			}
		}
	}
#endif // USBKEYBOARD
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
	else if (comnbr == 7 && com7)
	{
		bt_serial_port_closed(); // a link that is up stays up
		com7 = false;
		com7_interrupt = NULL;
		if (com7Rx_buf != NULL)
		{
			FreeMemory(com7Rx_buf);
			com7Rx_buf = NULL;
		}
	}
#endif
}

/***************************************************************************************************
Add a character to the serial output buffer.
****************************************************************************************************/
unsigned char SerialPutchar(int comnbr, unsigned char c)
{
	if (comnbr == 1)
	{
		while (com1Tx_tail == ((com1Tx_head + 1) % TX_BUFFER_SIZE)) // wait if the buffer is full
			if (MMAbort)
			{								   // allow the user to abort a hung serial port
				com1Tx_tail = com1Tx_head = 0; // clear the buffer
				CheckAbort();				   // and abort: do_end closes up, as for any Ctrl-C
			}
		com1Tx_buf[com1Tx_head] = c;					  // add the char
		com1Tx_head = (com1Tx_head + 1) % TX_BUFFER_SIZE; // advance the head of the queue
		uart_set_irq_enables(uart0, true, true);		  // start the transmitter for every byte, once it is queued (#150:
		irq_set_pending(UART0_IRQ);						  // see SerialConsolePutC); busy, the interrupt does nothing
	}
	else if (comnbr == 2)
	{
		while (com2Tx_tail == ((com2Tx_head + 1) % TX_BUFFER_SIZE)) // wait if the buffer is full
			if (MMAbort)
			{								   // allow the user to abort a hung serial port
				com2Tx_tail = com2Tx_head = 0; // clear the buffer
				CheckAbort();				   // and abort: do_end closes up, as for any Ctrl-C
			}
		com2Tx_buf[com2Tx_head] = c;					  // add the char
		com2Tx_head = (com2Tx_head + 1) % TX_BUFFER_SIZE; // advance the head of the queue
		uart_set_irq_enables(uart1, true, true);		  // start the transmitter for every byte, once it is queued (#150:
		irq_set_pending(UART1_IRQ);						  // see SerialConsolePutC); busy, the interrupt does nothing
	}
#ifdef USBKEYBOARD
	else if (comnbr >= 3 && comnbr <= 6)
	{
		int idx = comnbr - 3;
		if (tuh_cdc_mounted(idx))
		{
			// Write the byte directly via TinyUSB CDC host; wait if write buffer is full
			while (tuh_cdc_write_available(idx) == 0)
			{
				tuh_task(); // keep the USB stack running while we wait
				if (MMAbort)
					CheckAbort(); // do_end closes up, as for any Ctrl-C
			}
			tuh_cdc_write(idx, &c, 1);
			tuh_cdc_write_flush(idx);
		}
	}
#endif // USBKEYBOARD
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
	else if (comnbr == 7)
	{
		// Buffered in BTSerial.c and sent when btstack can; wait if the buffer is full
		while (!bt_serial_putc(c))
		{
			ProcessBT(); // keep Bluetooth running while we wait
			if (MMAbort)
				CheckAbort(); // do_end closes up, as for any Ctrl-C
		}
	}
#endif
	return c;
}

/***************************************************************************************************
Get the status the serial receive buffer.
Returns the number of characters waiting in the buffer
****************************************************************************************************/
int SerialRxStatus(int comnbr)
{
	int i = 0;
	if (comnbr == 1)
	{
		uart_set_irq_enables(uart0, false, true);
		i = com1Rx_head - com1Rx_tail;
		uart_set_irq_enables(uart0, true, true);
		if (i < 0)
			i += com1_buf_size;
	}
	else if (comnbr == 2)
	{
		uart_set_irq_enables(uart1, false, true);
		i = com2Rx_head - com2Rx_tail;
		uart_set_irq_enables(uart1, true, true);
		if (i < 0)
			i += com2_buf_size;
	}
#ifdef USBKEYBOARD
	else if (comnbr >= 3 && comnbr <= 6)
	{
		int idx = comnbr - 3;
		cdc_init_arrays();
		i = *cdc_rx_head[idx] - *cdc_rx_tail[idx];
		if (i < 0)
			i += *cdc_buf_size[idx];
	}
#endif // USBKEYBOARD
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
	else if (comnbr == 7 && com7)
	{
		i = com7Rx_head - com7Rx_tail;
		if (i < 0)
			i += com7_buf_size;
	}
#endif
	return i;
}

/***************************************************************************************************
Get the status the serial transmit buffer.
Returns the number of characters waiting in the buffer
****************************************************************************************************/
int SerialTxStatus(int comnbr)
{
	int i = 0;
	// COM1/COM2: the buffer, plus a byte the UART is still sending. With its FIFO off the UART holds one byte
	// waiting and one going out, and BUSY stays set until the last stop bit has left the pin. Counted, CLOSE and
	// FLUSH wait for it, as on the Micromite: uart_deinit() resets the UART at once and cut off the last character.
	if (comnbr == 1)
	{
		i = com1Tx_head - com1Tx_tail;
		if (i < 0)
			i += TX_BUFFER_SIZE;
		if (i == 0 && com1 && (uart_get_hw(uart0)->fr & UART_UARTFR_BUSY_BITS))
			i++;
	}
	else if (comnbr == 2)
	{
		i = com2Tx_head - com2Tx_tail;
		if (i < 0)
			i += TX_BUFFER_SIZE;
		if (i == 0 && com2 && (uart_get_hw(uart1)->fr & UART_UARTFR_BUSY_BITS))
			i++;
	}
#ifdef USBKEYBOARD
	else if (comnbr >= 3 && comnbr <= 6)
	{
		// What TinyUSB's CDC host still holds to send (SerialPutchar() queues there). CLOSE and FLUSH wait for this
		// to reach 0: keep USB sending meanwhile. The packet already handed to the bulk OUT has left the FIFO and
		// is not counted (issue #119).
		int idx = comnbr - 3;
		if (tuh_cdc_mounted(idx))
		{
			tuh_task();
			i = CFG_TUH_CDC_TX_BUFSIZE - (int)tuh_cdc_write_available(idx);
		}
	}
#endif // USBKEYBOARD
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
	else if (comnbr == 7)
	{
		ProcessBT(); // CLOSE waits for this to reach 0: keep Bluetooth sending meanwhile
		i = bt_serial_tx_pending();
	}
#endif
	return i;
}

// The size of a COM port's transmit buffer, for LOF(): TinyUSB's CDC FIFO on COM3-COM6, TX_BUFFER_SIZE on the others
int SerialTxBufferSize(int comnbr)
{
#ifdef USBKEYBOARD
	if (comnbr >= 3 && comnbr <= 6)
		return CFG_TUH_CDC_TX_BUFSIZE;
#endif
	return TX_BUFFER_SIZE;
}

/***************************************************************************************************
Get a character from the serial receive buffer.
Note that this is returned as an integer and -1 means that there are no characters available
****************************************************************************************************/
int SerialGetchar(int comnbr)
{
	int c;
	c = -1; // -1 is no data
	if (comnbr == 1)
	{
		uart_set_irq_enables(uart0, false, true);
		if (com1Rx_head != com1Rx_tail)
		{													 // if the queue has something in it
			c = com1Rx_buf[com1Rx_tail];					 // get the char
			com1Rx_tail = (com1Rx_tail + 1) % com1_buf_size; // and remove from the buffer
			if (c == com1_ichar)
				com1_icount--; // a trigger character read
		}
		uart_set_irq_enables(uart0, true, true);
	}
	else if (comnbr == 2)
	{

		uart_set_irq_enables(uart1, false, true);
		if (com2Rx_head != com2Rx_tail)
		{													 // if the queue has something in it
			c = com2Rx_buf[com2Rx_tail];					 // get the char
			com2Rx_tail = (com2Rx_tail + 1) % com2_buf_size; // and remove from the buffer
			if (c == com2_ichar)
				com2_icount--; // a trigger character read
		}
		uart_set_irq_enables(uart1, true, true);
	}
#ifdef USBKEYBOARD
	else if (comnbr >= 3 && comnbr <= 6)
	{
		int idx = comnbr - 3;
		cdc_init_arrays();
		if (*cdc_rx_head[idx] != *cdc_rx_tail[idx])
		{
			c = (*cdc_rx_buf[idx])[*cdc_rx_tail[idx]];
			*cdc_rx_tail[idx] = (*cdc_rx_tail[idx] + 1) % *cdc_buf_size[idx];
			if (c == cdc_ichar[idx])
				cdc_icount[idx]--; // a trigger character read
		}
	}
#endif // USBKEYBOARD
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
	else if (comnbr == 7 && com7)
	{
		if (com7Rx_head != com7Rx_tail)
		{
			c = com7Rx_buf[com7Rx_tail];
			com7Rx_tail = (com7Rx_tail + 1) % com7_buf_size;
			if (c == com7_ichar)
				com7_icount--; // a trigger character read
		}
	}
#endif
	return c;
}

/***************************************************************************************************
Is the COM interrupt of an open port with an interrupt routine due? check_interrupt() asks after each
signal, and again after IRETURN, so it runs again for whatever the routine left unread:
  OPEN "COMn: baud, buf, int, =c"   while a character c is in the receive buffer
  otherwise                         while the buffer holds at least the trigger level of characters
****************************************************************************************************/
int SerialIntDue(int comnbr)
{
	switch (comnbr)
	{
	case 1:
		if (com1_ichar >= 0)
			return com1_icount > 0;
		return SerialRxStatus(1) >= com1_ilevel;
	case 2:
		if (com2_ichar >= 0)
			return com2_icount > 0;
		return SerialRxStatus(2) >= com2_ilevel;
#ifdef USBKEYBOARD
	case 3:
	case 4:
	case 5:
	case 6:
		cdc_init_arrays();
		if (cdc_ichar[comnbr - 3] >= 0)
			return cdc_icount[comnbr - 3] > 0;
		return SerialRxStatus(comnbr) >= *cdc_ilevel[comnbr - 3];
#endif
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
	case 7:
		if (com7_ichar >= 0)
			return com7_icount > 0;
		return SerialRxStatus(7) >= com7_ilevel;
#endif
	}
	return 0;
}
