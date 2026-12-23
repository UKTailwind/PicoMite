/***********************************************************************************************************************
PicoMite MMBasic

I2C.c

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
 * @file I2C.c
 * @author Geoff Graham, Peter Mather, Ernst Bokkelkamp
 * @brief Source for I2C MMBasic commands
 */
/**
 * @cond
 * The following section will be excluded from the documentation.
 */

#include "MMBasic_Includes.h"

#include "Hardware_Includes.h"

#include "hardware/i2c.h"

#include "hardware/irq.h"

#include "hardware/sync.h"

#define PinRead(a) gpio_get(PinDef[a].GPno)
extern void DrawBufferMEM(int x1, int y1, int x2, int y2, unsigned char *p);
extern void ReadBufferMEM(int x1, int y1, int x2, int y2, unsigned char *buff);
// Declare functions
void i2cEnable(unsigned char *p);
void i2cDisable(unsigned char *p);
void i2cSend(unsigned char *p);
void i2cSendSlave(unsigned char *p, int channel);
void i2cReceive(unsigned char *p);
void i2c_disable(void);
void i2c_enable(int bps);
int i2c_masterCommand(int timer, unsigned char *buff, int update_global);
void i2cCheck(unsigned char *p);
void i2c2Enable(unsigned char *p);
void i2c2Disable(unsigned char *p);
void i2c2Send(unsigned char *p);
void i2c2Receive(unsigned char *p);
void i2c2_disable(void);
void i2c2_enable(int bps);
int i2c2_masterCommand(int timer, unsigned char *buff, int update_global);
void i2c2Check(unsigned char *p);
static MMFLOAT *I2C_Rcvbuf_Float;          // pointer to the master receive buffer for a MMFLOAT
static long long int *I2C_Rcvbuf_Int;      // pointer to the master receive buffer for an integer
static char *I2C_Rcvbuf_String;            // pointer to the master receive buffer for a string
static unsigned int I2C_Addr;              // I2C device address
static volatile unsigned int I2C_Sendlen;  // length of the master send buffer
static volatile unsigned int I2C_Rcvlen;   // length of the master receive buffer
static unsigned char I2C_Send_Buffer[256]; // I2C send buffer
bool I2C_enabled = false;                  // I2C enable marker
/* A BASIC CLOSE invalidates handles previously returned to native C. */
static unsigned i2c_native_epoch[2];
unsigned int I2C_Timeout;                  // master timeout value
volatile unsigned int I2C_Status = 0;      // status flags
int mmI2Cvalue;
// value of MM.I2C
static MMFLOAT *I2C2_Rcvbuf_Float;         // pointer to the master receive buffer for a MMFLOAT
static long long int *I2C2_Rcvbuf_Int;     // pointer to the master receive buffer for an integer
static char *I2C2_Rcvbuf_String;           // pointer to the master receive buffer for a string
static unsigned int I2C2_Addr;             // I2C device address
static volatile unsigned int I2C2_Sendlen; // length of the master send buffer
static volatile unsigned int I2C2_Rcvlen;  // length of the master receive buffer
// static unsigned char I2C_Send_Buffer[256];                                   // I2C send buffer
bool I2C2_enabled = false;             // I2C enable marker
unsigned int I2C2_Timeout;             // master timeout value
volatile unsigned int I2C2_Status = 0; // status flags
// static char I2C_Rcv_Buffer[256];                                // I2C receive buffer
static unsigned int I2C_Slave_Addr; // slave address
char *I2C_Slave_Send_IntLine;       // pointer to the slave send interrupt line number
char *I2C_Slave_Receive_IntLine;    // pointer to the slave receive interrupt line number
// static char I2C2_Rcv_Buffer[256];                                // I2C receive buffer
char *I2C2_Slave_Send_IntLine;       // pointer to the slave send interrupt line number
char *I2C2_Slave_Receive_IntLine;    // pointer to the slave receive interrupt line number
static unsigned int I2C2_Slave_Addr; // slave address
bool noRTC = false, noI2C = false;
bool RTCtimeNotSet = false; // the last RTC read found a time the RTC has lost (not taken): see RtcGetTime
extern void SaveToBuffer(void);
extern void CompareToBuffer(void);
extern void DrawPixelMEM(int x1, int y1, int c);
extern void DrawRectangleMEM(int x1, int y1, int x2, int y2, int c);
extern void DrawBitmapMEM(int x1, int y1, int width, int height, int scale, int fc, int bc, unsigned char *bitmap);
void i2cSlave(unsigned char *p);
void i2c2Slave(unsigned char *p);
void i2cReceiveSlave(unsigned char *p, int channel);
int CameraSlice = -1;
int CameraChannel = -1;
extern void PWMoff(int slice);
const unsigned char nuninit[2] = {
    0xF0,
    0x55};
const unsigned char nuninit2[2] = {
    0xFB,
    0x0};
const unsigned char readcontroller[1] = {
    0};
const unsigned char nunid[1] = {
    0xFC};
const unsigned char nuncalib[1] = {
    0x20};
volatile uint8_t classic1 = false, nunchuck1 = false;
uint8_t nunbuff[10];
uint32_t swap32(uint32_t in)
{
  in = __builtin_bswap32(in);
  return in;
}
volatile struct s_nunstruct nunstruct[6];
char *nunInterruptc[6] = {
    NULL};
bool nunfoundc[6] = {
    false};
unsigned char classicread = 0, nunchuckread = 0;
/*******************************************************************************************
                I2C related commands in MMBasic
                              ===============================
These are the functions responsible for executing the I2C related commands in MMBasic
They are supported by utility functions that are grouped at the end of this file

********************************************************************************************/
int I2C_Send_Command(char command, int update_global)
{
  int i2cret;
  int status = 0;
  int i2caddr = SSD1306_I2C_Addr;
  I2C_Send_Buffer[0] = 0;
  I2C_Send_Buffer[1] = command;
  I2C_Sendlen = 2;
  I2C_Timeout = 1000;
  if (I2C1locked)
    i2cret = i2c_write_timeout_us(i2c1, (uint8_t)i2caddr, (uint8_t *)I2C_Send_Buffer, I2C_Sendlen, false, I2C_Timeout * 1000);
  else
    i2cret = i2c_write_timeout_us(i2c0, (uint8_t)i2caddr, (uint8_t *)I2C_Send_Buffer, I2C_Sendlen, false, I2C_Timeout * 1000);
  if (i2cret == PICO_ERROR_GENERIC)
    status = 1;
  if (i2cret == PICO_ERROR_TIMEOUT)
    status = 2;
  if (update_global)
    mmI2Cvalue = status;
  return status;
}
int I2C_Send_Data(unsigned char *data, int n, int update_global)
{
  int i2cret;
  int status = 0;
  int i, i2caddr = SSD1306_I2C_Addr;
  I2C_Sendlen = n + 1;
  I2C_Send_Buffer[0] = 0x40;
  I2C_Timeout = 1000;
  for (i = 1; i <= n; i++)
  {
    I2C_Send_Buffer[i] = data[i - 1];
  }
  if (I2C1locked)
    i2cret = i2c_write_timeout_us(i2c1, (uint8_t)i2caddr, (uint8_t *)I2C_Send_Buffer, I2C_Sendlen, false, I2C_Timeout * 1000);
  else
    i2cret = i2c_write_timeout_us(i2c0, (uint8_t)i2caddr, (uint8_t *)I2C_Send_Buffer, I2C_Sendlen, false, I2C_Timeout * 1000);
  if (i2cret == PICO_ERROR_GENERIC)
    status = 1;
  if (i2cret == PICO_ERROR_TIMEOUT)
    status = 2;
  if (update_global)
    mmI2Cvalue = status;
  return status;
}
#ifndef PICOMITEVGA
void ConfigDisplayI2C(unsigned char *p)
{
  unsigned char DISPLAY_TYPE = 0;
  getcsargs(&p, 5);
  if (!(argc == 3 || argc == 5))
    StandardError(2);
  if (checkstring(argv[0], (unsigned char *)"SSD1306I2C"))
  {
    DISPLAY_TYPE = SSD1306I2C;
  }
  else if (checkstring(argv[0], (unsigned char *)"SSD1306I2C32"))
  {
    DISPLAY_TYPE = SSD1306I2C32;
  }
  else
    error("Invalid display type");

  if (checkstring(argv[2], (unsigned char *)"L") || checkstring(argv[2], (unsigned char *)"LANDSCAPE"))
    Option.DISPLAY_ORIENTATION = LANDSCAPE;
  else if (checkstring(argv[2], (unsigned char *)"P") || checkstring(argv[2], (unsigned char *)"PORTRAIT"))
    Option.DISPLAY_ORIENTATION = PORTRAIT;
  else if (checkstring(argv[2], (unsigned char *)"RL") || checkstring(argv[2], (unsigned char *)"RLANDSCAPE"))
    Option.DISPLAY_ORIENTATION = RLANDSCAPE;
  else if (checkstring(argv[2], (unsigned char *)"RP") || checkstring(argv[2], (unsigned char *)"RPORTRAIT"))
    Option.DISPLAY_ORIENTATION = RPORTRAIT;
  else
    error("Orientation");
  Option.I2Coffset = 0;
  if (argc == 5)
    Option.I2Coffset = getint(argv[4], 0, 10);
  if (!(I2C0locked || I2C1locked))
    StandardError(44);
  Option.Refresh = 1;
  Option.DISPLAY_TYPE = DISPLAY_TYPE;
}

void InitDisplayI2C(int InitOnly)
{
  if (Option.DISPLAY_TYPE == 0 || Option.DISPLAY_TYPE > I2C_PANEL)
    return;
  //	I2Con();
  //	i2c_enable(display_details[Option.DISPLAY_TYPE].speed);
  DrawRectangle = DrawRectangleMEM;
  DrawBitmap = DrawBitmapMEM;
  DrawBuffer = DrawBufferMEM;
  ReadBuffer = ReadBufferMEM;
  DrawPixel = DrawPixelMEM;
  DrawBLITBuffer = DrawBufferMEM;
  ReadBLITBuffer = ReadBufferMEM;
  DisplayHRes = display_details[Option.DISPLAY_TYPE].horizontal;
  DisplayVRes = display_details[Option.DISPLAY_TYPE].vertical;
  I2C_Send_Command(0xAE, 1); // DISPLAYOFF

  I2C_Send_Command(0xD5, 1); // DISPLAYCLOCKDIV
  I2C_Send_Command(0xF0, 1); // the suggested ratio &H80

  I2C_Send_Command(0xA8, 1); // MULTIPLEX
  if (Option.DISPLAY_TYPE == SSD1306I2C)
    I2C_Send_Command(0x3F, 1);
  else if (Option.DISPLAY_TYPE == SSD1306I2C32)
    I2C_Send_Command(0x1F, 1);

  I2C_Send_Command(0xD3, 1); // DISPLAYOFFSET
  I2C_Send_Command(0x0, 1);  // no offset

  I2C_Send_Command(0x40, 1); // STARTLINE

  I2C_Send_Command(0x8D, 1); // CHARGEPUMP
  I2C_Send_Command(0x14, 1);

  I2C_Send_Command(0x20, 1); // MEMORYMODE
  I2C_Send_Command(0x00, 1); //&H0 act like ks0108

  I2C_Send_Command(0xA1, 1); // SEGREMAP OR 1
  I2C_Send_Command(0xC8, 1); // COMSCANDEC

  I2C_Send_Command(0xDA, 1); // COMPINS
  if (Option.DISPLAY_TYPE == SSD1306I2C)
    I2C_Send_Command(0x12, 1);
  else if (Option.DISPLAY_TYPE == SSD1306I2C32)
    I2C_Send_Command(0x02, 1);

  I2C_Send_Command(0x81, 1); // SETCONTRAST
  I2C_Send_Command(0xCF, 1);

  I2C_Send_Command(0xd9, 1); // SETPRECHARGE
  I2C_Send_Command(0x22, 1);

  I2C_Send_Command(0xDB, 1); // VCOMDETECT
  I2C_Send_Command(0x20, 1);

  I2C_Send_Command(0xA4, 1); // DISPLAYALLON_RESUME
  I2C_Send_Command(0xA6, 1); // NORMALDISPLAY
  I2C_Send_Command(0xAF, 1); // DISPLAYON
  if (Option.DISPLAY_ORIENTATION & 1)
  {
    VRes = DisplayVRes;
    HRes = DisplayHRes;
  }
  else
  {
    VRes = DisplayHRes;
    HRes = DisplayVRes;
  }
  if (!InitOnly)
  {
    ResetDisplay();
    ClearScreen(0);
    Display_Refresh();
  }
}
#endif
/*  @endcond */

void cmd_i2c(void)
{
  unsigned char *p; //, *pp;
  if (I2C0SDApin == 99 || I2C0SCLpin == 99)
    error("Pin not set for I2C");

  if ((p = checkstring(cmdline, (unsigned char *)"OPEN")) != NULL)
    i2cEnable(p);
  else if ((p = checkstring(cmdline, (unsigned char *)"CLOSE")) != NULL)
    i2cDisable(p);
  else if ((p = checkstring(cmdline, (unsigned char *)"WRITE")) != NULL)
  {
    if (I2C0SDApin == Option.SYSTEM_I2C_SDA)
      I2C_Timeout = 1000;
    i2cSend(p);
    if (I2C0SDApin == Option.SYSTEM_I2C_SDA)
      I2C_Timeout = SystemI2CTimeout;
  }
  else if ((p = checkstring(cmdline, (unsigned char *)"READ")) != NULL)
  {
    if (I2C0SDApin == Option.SYSTEM_I2C_SDA)
      I2C_Timeout = 1000;
    i2cReceive(p);
    if (I2C0SDApin == Option.SYSTEM_I2C_SDA)
      I2C_Timeout = SystemI2CTimeout;
  }
  else if ((p = checkstring(cmdline, (unsigned char *)"CHECK")) != NULL)
    i2cCheck(p);
  else if ((p = checkstring(cmdline, (unsigned char *)"SLAVE OPEN")) != NULL)
    i2cSlave(p);
  else if ((p = checkstring(cmdline, (unsigned char *)"SLAVE READ")) != NULL)
    i2cReceiveSlave(p, 0);
  else if ((p = checkstring(cmdline, (unsigned char *)"SLAVE WRITE")) != NULL)
    i2cSendSlave(p, 0);
  else if ((p = checkstring(cmdline, (unsigned char *)"SLAVE CLOSE")) != NULL)
    i2cDisable(p);
  else
    StandardError(36);
}
void cmd_i2c2(void)
{
  unsigned char *p; //, *pp;
  if (I2C1SDApin == 99 || I2C1SCLpin == 99)
    error("Pin not set for I2C2");

  if ((p = checkstring(cmdline, (unsigned char *)"OPEN")) != NULL)
    i2c2Enable(p);
  else if ((p = checkstring(cmdline, (unsigned char *)"CLOSE")) != NULL)
    i2c2Disable(p);
  else if ((p = checkstring(cmdline, (unsigned char *)"WRITE")) != NULL)
  {
    if (I2C1SDApin == Option.SYSTEM_I2C_SDA)
      I2C2_Timeout = 1000;
    i2c2Send(p);
    if (I2C1SDApin == Option.SYSTEM_I2C_SDA)
      I2C2_Timeout = SystemI2CTimeout;
  }
  else if ((p = checkstring(cmdline, (unsigned char *)"READ")) != NULL)
  {
    if (I2C1SDApin == Option.SYSTEM_I2C_SDA)
      I2C2_Timeout = 1000;
    i2c2Receive(p);
    if (I2C1SDApin == Option.SYSTEM_I2C_SDA)
      I2C2_Timeout = SystemI2CTimeout;
  }
  else if ((p = checkstring(cmdline, (unsigned char *)"CHECK")) != NULL)
    i2c2Check(p);
  else if ((p = checkstring(cmdline, (unsigned char *)"SLAVE OPEN")) != NULL)
    i2c2Slave(p);
  else if ((p = checkstring(cmdline, (unsigned char *)"SLAVE READ")) != NULL)
    i2cReceiveSlave(p, 1);
  else if ((p = checkstring(cmdline, (unsigned char *)"SLAVE WRITE")) != NULL)
    i2cSendSlave(p, 1);
  else if ((p = checkstring(cmdline, (unsigned char *)"SLAVE CLOSE")) != NULL)
    i2c2Disable(p);
  else
    StandardError(36);
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

void __not_in_flash_func(i2c0_irq_handler)(void)
{
  // Get interrupt status
  uint32_t status = i2c0->hw->intr_stat;
  // is a write request? Or a read request ? event
  if (status & I2C_IC_INTR_STAT_R_RX_FULL_BITS)
  {
    i2c0->hw->intr_mask = I2C_IC_INTR_MASK_M_RD_REQ_BITS;
    I2C_Status |= I2C_Status_Slave_Receive_Rdy;
    IntSignal();
  }
  else if (status & I2C_IC_INTR_STAT_R_RD_REQ_BITS)
  {
    i2c0->hw->clr_rd_req;
    I2C_Status |= I2C_Status_Slave_Send_Rdy;
    IntSignal();
  }
}
void __not_in_flash_func(i2c1_irq_handler)(void)
{
  // Get interrupt status
  uint32_t status = i2c1->hw->intr_stat;
  // is a write request? Or a read request ? event
  if (status & I2C_IC_INTR_STAT_R_RX_FULL_BITS)
  {
    i2c1->hw->intr_mask = I2C_IC_INTR_MASK_M_RD_REQ_BITS;
    I2C2_Status |= I2C_Status_Slave_Receive_Rdy;
    IntSignal();
  }
  else if (status & I2C_IC_INTR_STAT_R_RD_REQ_BITS)
  {
    i2c1->hw->clr_rd_req;
    I2C2_Status |= I2C_Status_Slave_Send_Rdy;
    IntSignal();
  }
}
void i2cSlave(unsigned char *p)
{
  int addr;
  getcsargs(&p, 5);
  if (argc != 5)
    StandardError(2);
  if (I2C_Status & I2C_Status_Slave)
    error("Slave already open");
  addr = getinteger(argv[0]);
  ExtCfg(I2C0SDApin, EXT_COM_RESERVED, 0);
  ExtCfg(I2C0SCLpin, EXT_COM_RESERVED, 0);
  gpio_pull_up(PinDef[I2C0SDApin].GPno);
  gpio_pull_up(PinDef[I2C0SCLpin].GPno);
  i2c_init(i2c0, 400000);
  I2C_Slave_Addr = addr;
  I2C_Slave_Send_IntLine = (char *)GetIntAddress(argv[2]);    // get the interrupt routine's location
  I2C_Slave_Receive_IntLine = (char *)GetIntAddress(argv[4]); // get the interrupt routine's location
  IntSignal();
  i2c_set_slave_mode(i2c0, true, I2C_Slave_Addr);
  // Enable the I2C interrupts we want to process
  i2c0->hw->intr_mask = I2C_IC_INTR_STAT_R_RX_FULL_BITS | I2C_IC_INTR_MASK_M_RD_REQ_BITS;

  // Set up the interrupt handler to service I2C interrupts
  irq_set_exclusive_handler(I2C0_IRQ, i2c0_irq_handler);
  irq_set_enabled(I2C0_IRQ, true);
  I2C_Status = I2C_Status_Slave;
}
void i2c2Slave(unsigned char *p)
{
  int addr;
  getcsargs(&p, 5);
  if (argc != 5)
    StandardError(2);
  if (I2C2_Status & I2C_Status_Slave)
    error("Slave already open");
  addr = getinteger(argv[0]);
  ExtCfg(I2C1SDApin, EXT_COM_RESERVED, 0);
  ExtCfg(I2C1SCLpin, EXT_COM_RESERVED, 0);
  gpio_pull_up(PinDef[I2C1SDApin].GPno);
  gpio_pull_up(PinDef[I2C1SCLpin].GPno);
  i2c_init(i2c1, 400000);
  I2C2_Slave_Addr = addr;
  I2C2_Slave_Send_IntLine = (char *)GetIntAddress(argv[2]);    // get the interrupt routine's location
  I2C2_Slave_Receive_IntLine = (char *)GetIntAddress(argv[4]); // get the interrupt routine's location
  IntSignal();
  i2c_set_slave_mode(i2c1, true, I2C2_Slave_Addr);
  // Enable the I2C interrupts we want to process
  i2c1->hw->intr_mask = I2C_IC_INTR_STAT_R_RX_FULL_BITS | I2C_IC_INTR_MASK_M_RD_REQ_BITS;

  // Set up the interrupt handler to service I2C interrupts
  irq_set_exclusive_handler(I2C1_IRQ, i2c1_irq_handler);
  irq_set_enabled(I2C1_IRQ, true);
  I2C2_Status = I2C_Status_Slave;
}
int DoRtcI2C(int addr, unsigned char *buff)
{
  int status;
  if (I2C0locked)
  {
    I2C_Addr = addr;                        // address of the device
    status = i2c_masterCommand(1, buff, 0); // Background operation - don't update mmI2Cvalue
  }
  else
  {
    I2C2_Addr = addr;                        // address of the device
    status = i2c2_masterCommand(1, buff, 0); // Background operation - don't update mmI2Cvalue
  }
  return !status;
}

/**
 * @brief Attempt to recover a stuck I2C bus
 *
 * This function attempts to recover an I2C bus that is stuck due to a slave
 * holding SDA or SCL low (e.g., after a timeout during clock stretching).
 *
 * Recovery procedure:
 * 1. Disable I2C peripheral
 * 2. Configure SCL as GPIO output, SDA as GPIO input
 * 3. Clock out up to 9 SCL pulses until SDA goes high
 * 4. Generate a STOP condition manually
 * 5. Re-initialize I2C peripheral
 *
 * @param i2c_num 0 for I2C0, 1 for I2C1
 * @param baudrate Baudrate to restore (100000, 400000, or 1000000)
 * @return 1 if recovery successful (SDA released), 0 if bus still stuck
 */
int i2c_bus_recovery(int i2c_num, int baudrate)
{
  uint8_t sda_pin, scl_pin;
  uint8_t sda_gpio, scl_gpio;
  i2c_inst_t *i2c;

  // Get the correct pins and I2C instance
  if (i2c_num == 0)
  {
    sda_pin = I2C0SDApin;
    scl_pin = I2C0SCLpin;
    i2c = i2c0;
  }
  else
  {
    sda_pin = I2C1SDApin;
    scl_pin = I2C1SCLpin;
    i2c = i2c1;
  }

  // Get actual GPIO numbers
  sda_gpio = PinDef[sda_pin].GPno;
  scl_gpio = PinDef[scl_pin].GPno;

  // Step 1: Disable I2C peripheral
  i2c->hw->enable = 0;

  // Step 2: Configure pins as GPIO
  gpio_init(scl_gpio);
  gpio_init(sda_gpio);

  // SCL as output (high), SDA as input with pull-up
  gpio_set_dir(scl_gpio, GPIO_OUT);
  gpio_put(scl_gpio, 1);

  gpio_set_dir(sda_gpio, GPIO_IN);
  gpio_pull_up(sda_gpio);

  // Brief delay to let pull-up take effect
  uSec(10);

  // Check if SCL is being held low (clock stretching)
  // If so, we can't do much - the slave is in control
  if (!gpio_get(scl_gpio))
  {
    // SCL is stuck low - can't recover via clocking
    // Just restore I2C and report failure
    gpio_set_function(sda_gpio, GPIO_FUNC_I2C);
    gpio_set_function(scl_gpio, GPIO_FUNC_I2C);
    gpio_pull_up(sda_gpio);
    gpio_pull_up(scl_gpio);
    i2c_init(i2c, baudrate);
    return 0;
  }

  // Step 3: Clock out up to 9 SCL pulses until SDA goes high
  // A stuck slave is mid-byte; clocking SCL lets it finish
  int recovered = 0;
  for (int i = 0; i < 9; i++)
  {
    if (gpio_get(sda_gpio))
    {
      // SDA is high - slave has released the bus
      recovered = 1;
      break;
    }
    // Clock pulse: high -> low -> high
    gpio_put(scl_gpio, 0);
    uSec(5); // Half period at ~100KHz
    gpio_put(scl_gpio, 1);
    uSec(5);
  }

  // Step 4: Generate STOP condition (SDA low->high while SCL high)
  // First ensure SCL is high
  gpio_put(scl_gpio, 1);
  uSec(5);

  // Configure SDA as output
  gpio_set_dir(sda_gpio, GPIO_OUT);

  // SDA low
  gpio_put(sda_gpio, 0);
  uSec(5);

  // SCL high (already high, but ensure it)
  gpio_put(scl_gpio, 1);
  uSec(5);

  // SDA high while SCL high = STOP condition
  gpio_put(sda_gpio, 1);
  uSec(5);

  // Step 5: Re-initialize I2C peripheral
  gpio_set_function(sda_gpio, GPIO_FUNC_I2C);
  gpio_set_function(scl_gpio, GPIO_FUNC_I2C);
  gpio_pull_up(sda_gpio);
  gpio_pull_up(scl_gpio);
  i2c_init(i2c, baudrate);

  return recovered;
}

#ifndef USBKEYBOARD
void CheckI2CKeyboard(int noerror, int read)
{
  uint16_t buff;
  //	int readover=0;
  static int ctrlheld = 0;

  //	while(readover==0){
  if (I2C0locked)
  {
    if (read == 0)
    {
      I2C_Sendlen = 1; // send one byte
      I2C_Rcvlen = 0;
      I2C_Status = 0;
      I2C_Send_Buffer[0] = 9; // the first register to read
      if (!(DoRtcI2C(0x1F, NULL)))
        goto i2c_error_exit;
    }
    else
    {
      I2C_Rcvbuf_String = (char *)&buff; // we want a string of bytes
      I2C_Rcvbuf_Float = NULL;
      I2C_Rcvbuf_Int = NULL;
      I2C_Rcvlen = 2; // get 7 bytes
      I2C_Sendlen = 0;
      if (!DoRtcI2C(0x1F, (unsigned char *)&buff))
        goto i2c_error_exit;
    }
  }
  else
  {
    I2C2_Sendlen = 1; // send one byte
    I2C2_Rcvlen = 0;
    I2C2_Status = 0;
    I2C_Send_Buffer[0] = 9; // the first register to read
    if (!(DoRtcI2C(0x1F, NULL)))
      goto i2c_error_exit;
    I2C2_Rcvbuf_String = (char *)&buff; // we want a string of bytes
    I2C2_Rcvbuf_Float = NULL;
    I2C2_Rcvbuf_Int = NULL;
    I2C2_Rcvlen = 2; // get 7 bytes
    I2C2_Sendlen = 0;
    if (!DoRtcI2C(0x1F, (unsigned char *)&buff))
      goto i2c_error_exit;
  }
  uSec(1000);
  if (buff)
  {
    if (buff == 0x1203)
      ctrlheld = 0;
    else if (buff == 0x1202)
    {
      ctrlheld = 1;
    }
    else if ((buff & 0xff) == 1)
    {
      int c = buff >> 8;
      if (c == 6)
        c = ESC;
      if (c == 0x11)
        c = F1;
      if (c == 5)
        c = F2;
      if (c == 0x7)
        c = F4;
      if (c >= 'a' && c <= 'z' && ctrlheld)
        c = c - 'a' + 1;
      else if (c == '\\' && ctrlheld)
        c = CTRLKEY('\\'); // Ctrl-\: Print Screen's other key, which every keyboard must be able to type
      if (c == BreakKey)
      {                                      // if the user wants to stop the progran
        MMAbort = true;                      // set the flag for the interpreter to see
        ConsoleRxBufHead = ConsoleRxBufTail; // empty the buffer
        // break;
      }
      else if (PrtScrTake(c))
        ; // OPTION PRINTSCREEN ON: the running program's screenshot (FileIO.c), not a key
      else
      {
        ConsoleRxBuf[ConsoleRxBufHead] = c; // store the byte in the ring buffer
        if (ConsoleRxBuf[ConsoleRxBufHead] == keyselect && KeyInterrupt != NULL)
        {
          Keycomplete = true;
          IntSignal();
        }
        else
        {
          ConsoleRxBufHead = (ConsoleRxBufHead + 1) % CONSOLE_RX_BUF_SIZE; // advance the head of the queue
          if (ConsoleRxBufHead == ConsoleRxBufTail)
          {                                                                  // if the buffer has overflowed
            ConsoleRxBufTail = (ConsoleRxBufTail + 1) % CONSOLE_RX_BUF_SIZE; // throw away the oldest char
          }
          if (OnKeyGOSUB != NULL)
            IntSignal(); // ON KEY: a key is waiting
        }
      }
    }
    //		} else readover=1;
  }
  return;
i2c_error_exit:
  if (noerror)
  {
    noI2C = 1;
    return;
  }
  if (CurrentLinePtr)
    error("I2C Keyboard not responding");
  if (Option.KeyboardConfig == CONFIG_I2C)
  {
    MMPrintString("I2C Keyboard not responding");
    MMPrintString("\r\n");
  }
}
#endif

// ============== RTC Type Abstraction ==============
typedef enum
{
  RTC_NONE = 0,
  RTC_DS1307,  // Also DS3231, address 0x68
  RTC_PCF8563, // Address 0x51
  RTC_RV3028   // Address 0x52
} RtcType;

typedef struct
{
  RtcType type;
  uint8_t address;
  uint8_t reg_start;   // First register to read for time
  uint8_t reg_seconds; // Offset within read buffer for seconds
  uint8_t reg_minutes;
  uint8_t reg_hours;
  uint8_t reg_day;
  uint8_t reg_month;
  uint8_t reg_year;
  uint8_t read_count; // Number of bytes to read
} RtcConfig;

static const RtcConfig rtc_configs[] = {
    // DS1307/DS3231: Start at reg 0, read 7 bytes
    // Layout: [0]=sec, [1]=min, [2]=hr, [3]=dow, [4]=day, [5]=mon, [6]=yr
    {RTC_DS1307, 0x68, 0, 0, 1, 2, 4, 5, 6, 7},

    // PCF8563: Start at reg 2, read 7 bytes
    // Layout: [0]=sec, [1]=min, [2]=hr, [3]=day, [4]=dow, [5]=mon, [6]=yr
    {RTC_PCF8563, 0x51, 2, 0, 1, 2, 3, 5, 6, 7},

    // RV3028: Start at reg 0, read 7 bytes
    // Layout: [0]=sec, [1]=min, [2]=hr, [3]=dow, [4]=day, [5]=mon, [6]=yr
    {RTC_RV3028, 0x52, 0, 0, 1, 2, 4, 5, 6, 7},
};

static RtcType detected_rtc = RTC_NONE;
static const RtcConfig *active_rtc = NULL;

// Helper to convert BCD to decimal
static inline int BcdToDec(uint8_t bcd)
{
  return ((bcd >> 4) * 10) + (bcd & 0x0F);
}

// Helper to convert decimal to BCD
static inline uint8_t DecToBcd(int dec)
{
  return (uint8_t)(((dec / 10) << 4) | (dec % 10));
}

// Probe for an RTC at the given address
static int RtcProbe(uint8_t address)
{
  if (I2C0locked)
  {
    I2C_Sendlen = 1;
    I2C_Rcvlen = 0;
    I2C_Status = 0;
    I2C_Send_Buffer[0] = 0;
  }
  else
  {
    I2C2_Sendlen = 1;
    I2C2_Rcvlen = 0;
    I2C2_Status = 0;
    I2C_Send_Buffer[0] = 0;
  }
  return DoRtcI2C(address, NULL);
}

// Detect which RTC is connected
static int RtcDetect(void)
{
  for (int i = 0; i < (int)(sizeof(rtc_configs) / sizeof(rtc_configs[0])); i++)
  {
    if (RtcProbe(rtc_configs[i].address))
    {
      detected_rtc = rtc_configs[i].type;
      active_rtc = &rtc_configs[i];
      return 1;
    }
  }
  detected_rtc = RTC_NONE;
  active_rtc = NULL;
  return 0;
}

// Read time registers from active RTC into buffer
static int RtcReadTime(char *buff)
{
  if (!active_rtc)
    return 0;

  // Set register pointer
  if (I2C0locked)
  {
    I2C_Sendlen = 1;
    I2C_Rcvlen = 0;
    I2C_Status = 0;
    I2C_Send_Buffer[0] = active_rtc->reg_start;
  }
  else
  {
    I2C2_Sendlen = 1;
    I2C2_Rcvlen = 0;
    I2C2_Status = 0;
    I2C_Send_Buffer[0] = active_rtc->reg_start;
  }
  if (!DoRtcI2C(active_rtc->address, NULL))
    return 0;

  // Read time registers
  if (I2C0locked)
  {
    I2C_Rcvbuf_String = buff;
    I2C_Rcvbuf_Float = NULL;
    I2C_Rcvbuf_Int = NULL;
    I2C_Rcvlen = active_rtc->read_count;
    I2C_Sendlen = 0;
  }
  else
  {
    I2C2_Rcvbuf_String = buff;
    I2C2_Rcvbuf_Float = NULL;
    I2C2_Rcvbuf_Int = NULL;
    I2C2_Rcvlen = active_rtc->read_count;
    I2C2_Sendlen = 0;
  }
  return DoRtcI2C(active_rtc->address, (unsigned char *)buff);
}

// Decode time from raw buffer using active RTC config
static void RtcDecodeTime(char *buff, int *year, int *month, int *day,
                          int *hour, int *minute, int *second)
{
  const RtcConfig *cfg = active_rtc;
  *second = BcdToDec(buff[cfg->reg_seconds] & 0x7F);
  *minute = BcdToDec(buff[cfg->reg_minutes] & 0x7F);
  *hour = BcdToDec(buff[cfg->reg_hours] & 0x3F);
  *day = BcdToDec(buff[cfg->reg_day] & 0x3F);
  *month = BcdToDec(buff[cfg->reg_month] & 0x1F);
  *year = BcdToDec(buff[cfg->reg_year]) + 2000;
}

// Write time to active RTC
static int RtcWriteTime(int year, int month, int day, int hour, int minute, int second)
{
  if (!active_rtc)
    return 0;

  uint8_t yr = DecToBcd(year % 100);
  uint8_t mo = DecToBcd(month);
  uint8_t dy = DecToBcd(day);
  uint8_t hr = DecToBcd(hour);
  uint8_t mi = DecToBcd(minute);
  uint8_t se = DecToBcd(second);

  if (active_rtc->type == RTC_DS1307)
  {
    // DS1307/DS3231: write 8 bytes starting at reg 0
    I2C_Send_Buffer[0] = 0;  // Register pointer
    I2C_Send_Buffer[1] = se; // Seconds
    I2C_Send_Buffer[2] = mi; // Minutes
    I2C_Send_Buffer[3] = hr; // Hours
    I2C_Send_Buffer[4] = 1;  // Day of week (dummy)
    I2C_Send_Buffer[5] = dy; // Day
    I2C_Send_Buffer[6] = mo; // Month
    I2C_Send_Buffer[7] = yr; // Year
    if (I2C0locked)
    {
      I2C_Sendlen = 8;
      I2C_Rcvlen = 0;
      I2C_Status = 0;
    }
    else
    {
      I2C2_Sendlen = 8;
      I2C2_Rcvlen = 0;
      I2C2_Status = 0;
    }
  }
  else if (active_rtc->type == RTC_PCF8563)
  {
    // PCF8563: write 9 bytes starting at reg 0
    I2C_Send_Buffer[0] = 0;  // Register pointer
    I2C_Send_Buffer[1] = 0;  // Control 1
    I2C_Send_Buffer[2] = 0;  // Control 2
    I2C_Send_Buffer[3] = se; // Seconds
    I2C_Send_Buffer[4] = mi; // Minutes
    I2C_Send_Buffer[5] = hr; // Hours
    I2C_Send_Buffer[6] = dy; // Day
    I2C_Send_Buffer[7] = 1;  // Weekday (dummy)
    I2C_Send_Buffer[8] = mo; // Month
    I2C_Send_Buffer[9] = yr; // Year
    if (I2C0locked)
    {
      I2C_Sendlen = 10;
      I2C_Rcvlen = 0;
      I2C_Status = 0;
    }
    else
    {
      I2C2_Sendlen = 10;
      I2C2_Rcvlen = 0;
      I2C2_Status = 0;
    }
  }
  else if (active_rtc->type == RTC_RV3028)
  {
    // RV3028: write 8 bytes starting at reg 0
    I2C_Send_Buffer[0] = 0;  // Register pointer
    I2C_Send_Buffer[1] = se; // Seconds
    I2C_Send_Buffer[2] = mi; // Minutes
    I2C_Send_Buffer[3] = hr; // Hours
    I2C_Send_Buffer[4] = 1;  // Weekday (dummy)
    I2C_Send_Buffer[5] = dy; // Day
    I2C_Send_Buffer[6] = mo; // Month
    I2C_Send_Buffer[7] = yr; // Year
    if (I2C0locked)
    {
      I2C_Sendlen = 8;
      I2C_Rcvlen = 0;
      I2C_Status = 0;
    }
    else
    {
      I2C2_Sendlen = 8;
      I2C2_Rcvlen = 0;
      I2C2_Status = 0;
    }
  }

  return DoRtcI2C(active_rtc->address, NULL);
}

// Read a single register from active RTC
static int RtcReadRegister(uint8_t reg, uint8_t *value)
{
  if (!active_rtc)
    return 0;

  if (I2C0locked)
  {
    I2C_Sendlen = 1;
    I2C_Rcvlen = 0;
    I2C_Status = 0;
    I2C_Send_Buffer[0] = reg;
  }
  else
  {
    I2C2_Sendlen = 1;
    I2C2_Rcvlen = 0;
    I2C2_Status = 0;
    I2C_Send_Buffer[0] = reg;
  }
  if (!DoRtcI2C(active_rtc->address, NULL))
    return 0;

  char buff[1];
  if (I2C0locked)
  {
    I2C_Rcvbuf_String = buff;
    I2C_Rcvbuf_Float = NULL;
    I2C_Rcvbuf_Int = NULL;
    I2C_Rcvlen = 1;
    I2C_Sendlen = 0;
  }
  else
  {
    I2C2_Rcvbuf_String = buff;
    I2C2_Rcvbuf_Float = NULL;
    I2C2_Rcvbuf_Int = NULL;
    I2C2_Rcvlen = 1;
    I2C2_Sendlen = 0;
  }
  if (!DoRtcI2C(active_rtc->address, (unsigned char *)buff))
    return 0;
  *value = buff[0];
  return 1;
}

// Write a single register to active RTC
static int RtcWriteRegister(uint8_t reg, uint8_t value)
{
  if (!active_rtc)
    return 0;

  I2C_Send_Buffer[0] = reg;
  I2C_Send_Buffer[1] = value;
  if (I2C0locked)
  {
    I2C_Sendlen = 2;
    I2C_Rcvlen = 0;
    I2C_Status = 0;
  }
  else
  {
    I2C2_Sendlen = 2;
    I2C2_Rcvlen = 0;
    I2C2_Status = 0;
  }

  return DoRtcI2C(active_rtc->address, NULL);
}

// ============== End RTC Abstraction ==============

void RtcGetTime(int noerror)
{
  char buff[16]; // the time registers (7 bytes); routinechecks calls this daily at the prompt, where temporary memory is not freed
  clocktimer = (1000 * 60 * 60); // a read that fails is retried in an hour
  RTCtimeNotSet = false;

  // Detect which RTC is connected
  if (!RtcDetect())
  {
    goto error_exit;
  }

  // Read time registers
  if (!RtcReadTime(buff))
  {
    goto error_exit;
  }

  // Decode time using active RTC configuration
  int year, month, day, hour, minute, second;
  RtcDecodeTime(buff, &year, &month, &day, &hour, &minute, &second);

  /* A time the RTC has lost is not taken (#164).  An RTC whose backup battery has failed starts again from its
     reset values (01-01-00 on a DS3231 or DS1307) and, taken as it was, set the clock to 2000 at boot and put it
     over a good time from DATE$/TIME$ or WEB NTP at the daily read.  Lost: a year before 2018, or bit 7 of the
     seconds register set (DS1307 CH, the oscillator halted; PCF8563 VL, the clock's integrity lost; always 0 on a
     DS3231 or RV-3028), which RTC SETTIME clears.  The Pico's clock is kept and the read tried again in an hour.
     Nothing is said here: the background read must not stop a running program, and the boot read is before the
     console is ready.  RTC GETTIME, RTC SETTIME, OPTION RTC AUTO ENABLE and the boot message look at the flag. */
  if ((buff[active_rtc->reg_seconds] & 0x80) || year < 2018)
  {
    RTCtimeNotSet = true;
    return;
  }

  // (the chip's time is local time until the chip is kept in UTC, the plan's step 5: core/Zone.c)
  ClockSetLocal(get_epoch(year, month, day, hour, minute, second), true); // milliseconds start at 0
  clocktimer = RTC_REREAD_MS; // the Pico's clock keeps good time: read the RTC again in a day
  return;

error_exit:
  if (noerror)
  {
    noRTC = 1;
    return;
  }
  if (CurrentLinePtr)
    StandardError(30);
  if (Option.RTC)
  {
    MMPrintString("RTC not responding");
    MMPrintString("\r\n");
  }
}
// universal function to send/receive data to/from the RTC
// addr is the I2C address WITHOUT the read/write bit
char CvtToBCD(unsigned char *p, int min, int max)
{
  long long int t;
  t = getint(p, min, max) % 100;
  return ((t / 10) << 4) | (t % 10);
}

char CvtCharsToBCD(unsigned char *p, int min, int max)
{
  int t;
  t = (p[0] - '0') * 10 + (p[1] - '0');
  //    dp("|%c|  |%c|  %d   %d   %d", p[0], p[1], t, min, max);
  if (!isdigit(p[0]) || !isdigit(p[1]) || t < min || t > max)
    error("Date/time format");
  return ((t / 10) << 4) | (t % 10);
}

/*  @endcond */
void MIPS16 cmd_rtc(void)
{
  unsigned char *p;
  void *ptr = NULL;

  if (!(I2C0locked || I2C1locked))
    StandardError(44);

  if (checkstring(cmdline, (unsigned char *)"GETTIME"))
  {
    int repeat = 5;
    noRTC = 0;
    while (1)
    {
      while (!(classicread == 0 && nunchuckread == 0))
      {
        routinechecks();
      }
      RtcGetTime(1);
      if (noRTC == 0)
        break;
      repeat--;
      if (!repeat)
        break;
    }
    if (noRTC)
    {
      if (CurrentLinePtr)
        StandardError(30);
      if (Option.RTC)
      {
        MMPrintString("RTC not responding");
        MMPrintString("\r\n");
      }
    }
    else if (RTCtimeNotSet)
      error("RTC time not set");
    return;
  }

  if ((p = checkstring(cmdline, (unsigned char *)"SETTIME")) != NULL)
  {
    int Fulldate = 0;
    int year, month, day, hour, minute, second;

    getcsargs(&p, 11);

    // Parse the time arguments (same for both I2C buses)
    if (argc == 1)
    {
      // single argument - assume the data is in DATETIME2 format: DD/MM/YY HH:MM:SS or DD/MM/YYYY HH:MM:SS
      p = getCstring(argv[0]);
      if (!(p[2] == '/' || p[2] == '-') || !(p[11] == ':' || p[13] == ':'))
        error("Date/time format");
      if (p[13] == ':')
        Fulldate = 2;

      // Parse date part
      day = (p[0] - '0') * 10 + (p[1] - '0');
      month = (p[3] - '0') * 10 + (p[4] - '0');
      year = (p[6 + Fulldate] - '0') * 10 + (p[7 + Fulldate] - '0');

      // Parse time part
      hour = (p[9 + Fulldate] - '0') * 10 + (p[10 + Fulldate] - '0');
      minute = (p[12 + Fulldate] - '0') * 10 + (p[13 + Fulldate] - '0');
      if (p[14 + Fulldate] == ':')
        second = (p[15 + Fulldate] - '0') * 10 + (p[16 + Fulldate] - '0');
      else
        second = 0;
    }
    else
    {
      // multiple arguments - data should be in the original yy, mm, dd, etc format
      if (argc != 11)
        StandardError(2);
      year = getint(argv[0], 0, 2099) % 100;
      month = getint(argv[2], 1, 12);
      day = getint(argv[4], 1, 31);
      hour = getint(argv[6], 0, 23);
      minute = getint(argv[8], 0, 59);
      second = getint(argv[10], 0, 59);
    }

    // Detect RTC and write time
    if (!RtcDetect())
      StandardError(30);

    if (!RtcWriteTime(year, month, day, hour, minute, second))
      StandardError(30);

    RtcGetTime(0);
    if (RTCtimeNotSet) // a year before 2018 was written
      error("RTC time not set");
    return;
  }

  if ((p = checkstring(cmdline, (unsigned char *)"GETREG")) != NULL)
  {
    getcsargs(&p, 3);
    if (argc != 3)
      StandardError(2);

    ptr = findvar(argv[2], V_FIND);
    if (VREC(g_VarIndex)->type & T_CONST)
      StandardError(22);
    if (VREC(g_VarIndex)->type & T_STR)
      StandardError(6);

    // Detect RTC
    if (!RtcDetect())
      StandardError(30);

    // Read register
    uint8_t reg = getint(argv[0], 0, 255);
    uint8_t value = 0;
    if (!RtcReadRegister(reg, &value))
      StandardError(30);

    if (VREC(g_VarIndex)->type & T_NBR)
      *(MMFLOAT *)ptr = value;
    else
      *(long long int *)ptr = value;
    return;
  }

  if ((p = checkstring(cmdline, (unsigned char *)"SETREG")) != NULL)
  {
    getcsargs(&p, 3);
    if (argc != 3)
      StandardError(2);

    // Detect RTC
    if (!RtcDetect())
      StandardError(30);

    // Write register
    uint8_t reg = getint(argv[0], 0, 255);
    uint8_t value = getint(argv[2], 0, 255);
    if (!RtcWriteRegister(reg, value))
      StandardError(30);
    return;
  }

  StandardError(36);
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

// enable the I2C1 module - master mode
void i2cEnable(unsigned char *p)
{
  int speed, timeout;
  getcsargs(&p, 3);
  if (argc != 3)
    SyntaxError();
  speed = getinteger(argv[0]);
  if (!(speed == 100 || speed == 400 || speed == 1000))
    error("Valid speeds 100, 400, 1000");
  timeout = getinteger(argv[2]);
  if (timeout < 0 || (timeout > 0 && timeout < 100))
    StandardError(21);
  if (I2C_enabled || I2C_Status & I2C_Status_Slave)
    error("I2C already OPEN");
  I2C_Timeout = timeout;
  i2c_enable(speed);
}
// enable the I2C1 module - master mode
void i2c2Enable(unsigned char *p)
{
  int speed, timeout;
  getcsargs(&p, 3);
  if (argc != 3)
    SyntaxError();
  speed = getinteger(argv[0]);
  if (!(speed == 100 || speed == 400 || speed == 1000))
    error("Valid speeds 100, 400, 1000");
  timeout = getinteger(argv[2]);
  if (timeout < 0 || (timeout > 0 && timeout < 100))
    StandardError(21);
  if (I2C2_enabled || I2C2_Status & I2C_Status_Slave)
    error("I2C already OPEN");
  I2C2_Timeout = timeout;
  i2c2_enable(speed);
}

// disable the I2C1 module - master mode
void i2cDisable(unsigned char *p)
{
  if (!I2C0locked)
    i2c_disable();
  else
    error("Allocated to System I2C");
}

// disable the I2C1 module - master mode
void i2c2Disable(unsigned char *p)
{
  if (!I2C1locked)
    i2c2_disable();
  else
    error("Allocated to System I2C");
}

// send data to an I2C slave - master mode
void i2cSend(unsigned char *p)
{
  int addr, i2c_options, sendlen, i;
  unsigned int buf[256];

  getcsargs(&p, MAX_ARG_COUNT);
  if (!(argc & 0x01) || (argc < 7))
    SyntaxError();
  if (!I2C_enabled)
    error("I2C not open");
  addr = getinteger(argv[0]);
  i2c_options = getinteger(argv[2]);
  if (i2c_options < 0 || i2c_options > 3)
    StandardError(21);
  I2C_Status = 0;
  if (i2c_options & 0x01)
    I2C_Status = I2C_Status_BusHold;
  I2C_Addr = addr;
  sendlen = getint(argv[4], 1, 256);

  GetCommsTxData(argv, argc, 6, sendlen, buf);
  for (i = 0; i < sendlen; i++)
    I2C_Send_Buffer[i] = (unsigned char)buf[i];

  I2C_Sendlen = sendlen;
  I2C_Rcvlen = 0;

  i2c_masterCommand(1, NULL, 1); // Foreground - update mmI2Cvalue
}
// send data to an I2C slave - master mode
void i2cSendSlave(unsigned char *p, int channel)
{
  int sendlen, i;
  unsigned int buf[256];
  getcsargs(&p, MAX_ARG_COUNT);
  if (!(argc & 0x01) || (argc < 3))
    SyntaxError();
  if (!((I2C_Status & I2C_Status_Slave && channel == 0) || (I2C2_Status & I2C_Status_Slave && channel == 1)))
    error("I2C slave not open");
  unsigned char *bbuff = I2C_Send_Buffer;
  sendlen = getinteger(argv[0]);
  if (sendlen < 1 || sendlen > 255)
    StandardError(21);

  GetCommsTxData(argv, argc, 2, sendlen, buf);
  for (i = 0; i < sendlen; i++)
    bbuff[i] = (unsigned char)buf[i];

  i2c_inst_t *i2c = (channel == 0) ? i2c0 : i2c1;
  // Clear any stale STOP / TX_ABRT from a previous transaction so we don't bail out immediately.
  (void)i2c->hw->clr_stop_det;
  (void)i2c->hw->clr_tx_abrt;
  I2CTimer = 0;
  int sent = 0;
  while (sent < sendlen && I2CTimer < 100)
  {
    // Master has ended the read (STOP) or NACKed (TX_ABRT) -> stop feeding the FIFO.
    if (i2c->hw->raw_intr_stat & (I2C_IC_RAW_INTR_STAT_STOP_DET_BITS | I2C_IC_RAW_INTR_STAT_TX_ABRT_BITS))
      break;
    if (i2c->hw->status & I2C_IC_STATUS_TFNF_BITS)
      i2c->hw->data_cmd = bbuff[sent++];
  }
  (void)i2c->hw->clr_stop_det;
  (void)i2c->hw->clr_tx_abrt;
}
// send data to an I2C slave - master mode
void i2c2Send(unsigned char *p)
{
  int addr, i2c2_options, sendlen, i;
  unsigned int buf[256];

  getcsargs(&p, MAX_ARG_COUNT);
  if (!(argc & 0x01) || (argc < 7))
    SyntaxError();
  if (!I2C2_enabled)
    error("I2C not open");
  addr = getinteger(argv[0]);
  i2c2_options = getinteger(argv[2]);
  if (i2c2_options < 0 || i2c2_options > 3)
    StandardError(21);
  I2C2_Status = 0;
  if (i2c2_options & 0x01)
    I2C2_Status = I2C_Status_BusHold;
  I2C2_Addr = addr;
  sendlen = getint(argv[4], 1, 256);

  GetCommsTxData(argv, argc, 6, sendlen, buf);
  for (i = 0; i < sendlen; i++)
    I2C_Send_Buffer[i] = (unsigned char)buf[i];

  I2C2_Sendlen = sendlen;
  I2C2_Rcvlen = 0;

  i2c2_masterCommand(1, NULL, 1); // Foreground - update mmI2Cvalue
}

void i2cCheck(unsigned char *p)
{
  int addr;
  uint8_t rxdata;
  getcsargs(&p, 1);
  if (!I2C_enabled)
    error("I2C not open");
  addr = getinteger(argv[0]);
  if (addr < 0 || addr > 0x7F)
    error("Invalid I2C address");
  //	int ret=i2c_read_blocking(i2c0, addr, &rxdata, 1, false);
  int i2cret = i2c_read_timeout_us(i2c0, addr, &rxdata, 1, false, 1000);
  mmI2Cvalue = 0;
  if (i2cret == PICO_ERROR_GENERIC)
    mmI2Cvalue = 1;
  if (i2cret == PICO_ERROR_TIMEOUT)
    mmI2Cvalue = 2;
}
void i2c2Check(unsigned char *p)
{
#if PICOCALC
  PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first)
#endif
  int addr;
  uint8_t rxdata;
  getcsargs(&p, 1);
  if (!I2C2_enabled)
    error("I2C not open");
  addr = getinteger(argv[0]);
  if (addr < 0 || addr > 0x7F)
    error("Invalid I2C address");
  //	int ret=i2c_read_blocking(i2c1, addr, &rxdata, 1, false);
  int i2cret = i2c_read_timeout_us(i2c1, addr, &rxdata, 1, false, 1000);
  mmI2Cvalue = 0;
  if (i2cret == PICO_ERROR_GENERIC)
    mmI2Cvalue = 1;
  if (i2cret == PICO_ERROR_TIMEOUT)
    mmI2Cvalue = 2;
}

/* LIST SYSTEM I2C: the devices on OPTION SYSTEM I2C's bus, as a table of the addresses 1 to 7F. Each is probed with a
   one-byte read, as I2C CHECK probes one, and shown if it answers; address 0, the general call, is not probed. This was a
   tokenised BASIC program, whose function tokens were fixed bytes: they went wrong whenever the function table moved
   (V8.00.00b7, Jan's report: MM.INFO( had become Touch(), and its variables were left behind by the error. */
void ListSystemI2C(void)
{
  i2c_inst_t *bus = NULL;
  char s[8];
  if (I2C0locked && I2C_enabled)
    bus = i2c0;
  else if (I2C1locked && I2C2_enabled)
    bus = i2c1;
  else
    error("System I2c not defined");
  MMPrintString(" HEX  0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F\r\n");
  for (int addr = 0; addr < 0x80; addr++)
  {
    uint8_t rxdata;
    int found = 0;
    if ((addr & 15) == 0)
    {
      sprintf(s, " %X0: ", addr >> 4);
      MMPrintString(s);
    }
    if (addr)
    {
#if PICOCALC
      if (bus == i2c1)
        PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first, as I2C2 CHECK does)
#endif
      found = i2c_read_timeout_us(bus, addr, &rxdata, 1, false, 1000) >= 0;
    }
    if (found)
    {
      sprintf(s, "%02X ", addr);
      MMPrintString(s);
    }
    else
      MMPrintString("-- ");
    if ((addr & 15) == 15)
      MMPrintString("\r\n");
  }
}
// receive data from an I2C slave - master mode
void i2cReceive(unsigned char *p)
{
  int addr, i2c_options, rcvlen, i;
  CommsRxDest dest;
  getcsargs(&p, MAX_ARG_COUNT);
  if (!(argc & 0x01) || (argc < 7))
    SyntaxError();
  if (!I2C_enabled)
    error("I2C not open");
  addr = getinteger(argv[0]);
  i2c_options = getint(argv[2], 0, 1);
  I2C_Status = 0;
  I2C_Rcvbuf_Float = NULL;
  I2C_Rcvbuf_Int = NULL;
  I2C_Rcvbuf_String = NULL;
  if (i2c_options & 0x01)
    I2C_Status = I2C_Status_BusHold;
  I2C_Addr = addr;
  rcvlen = getinteger(argv[4]);
  if (rcvlen < 1)
    StandardError(21);
  GetCommsRxDest(argv, argc, 6, rcvlen, &dest);
  I2C_Rcvlen = rcvlen;
  I2C_Sendlen = 0;
  // Receive the raw bytes into a temp buffer (the static I2C_Rcvbuf_* pointers are left NULL so
  // i2c_masterCommand fills only the supplied buffer), then distribute via PutCommsRxData.
  unsigned char *raw = GetTempMainMemory(rcvlen);
  unsigned int *buf = GetTempMainMemory(rcvlen * sizeof(unsigned int));
  i2c_masterCommand(1, raw, 1); // Foreground - update mmI2Cvalue
  for (i = 0; i < rcvlen; i++)
    buf[i] = raw[i];
  PutCommsRxData(&dest, buf);
}
void i2cReceiveSlave(unsigned char *p, int channel)
{
  int rcvlen, count = 0, i;
  void *ptr = NULL;
  MMFLOAT *rcvdlenFloat = NULL;
  long long int *rcvdlenInt = NULL;
  CommsRxDest dest;
  getcsargs(&p, 5);
  if (argc != 5)
    SyntaxError();
  if (!((I2C_Status & I2C_Status_Slave && channel == 0) || (I2C2_Status & I2C_Status_Slave && channel == 1)))
    error("I2C slave not open");
  rcvlen = getinteger(argv[0]);
  if (rcvlen < 1 || rcvlen > 255)
    StandardError(21);
  // Validate the single receive buffer at argv[2]. Pass argc==3 so the buffer is treated as a
  // single destination (the trailing rcvdlen output at argv[4] is resolved separately below).
  GetCommsRxDest(argv, 3, 2, rcvlen, &dest);
  ptr = findvar(argv[4], V_FIND);
  if (VREC(g_VarIndex)->type & T_CONST)
    StandardError(22);
  if (VREC(g_VarIndex)->type & T_NBR)
    rcvdlenFloat = (MMFLOAT *)ptr;
  else if (VREC(g_VarIndex)->type & T_INT)
    rcvdlenInt = (long long int *)ptr;
  else
    StandardError(6);

  unsigned char *bbuff = I2C_Send_Buffer;
  i2c_inst_t *i2c = (channel == 0) ? i2c0 : i2c1;
  // Clear any stale STOP from a previous transaction so the early-exit doesn't trigger immediately.
  (void)i2c->hw->clr_stop_det;
  I2CTimer = 0;
  while (count < rcvlen && I2CTimer < 100)
  {
    if (i2c->hw->status & I2C_IC_STATUS_RFNE_BITS)
    {
      bbuff[count++] = (uint8_t)i2c->hw->data_cmd;
    }
    else if (i2c->hw->raw_intr_stat & I2C_IC_RAW_INTR_STAT_STOP_DET_BITS)
    {
      // Master ended the transfer; drain any bytes that landed in the FIFO before the STOP, then exit.
      while (count < rcvlen && (i2c->hw->status & I2C_IC_STATUS_RFNE_BITS))
        bbuff[count++] = (uint8_t)i2c->hw->data_cmd;
      break;
    }
  }
  (void)i2c->hw->clr_stop_det;

  // Store only the bytes actually received (count, which may be fewer than rcvlen).
  unsigned int tmp[256];
  for (i = 0; i < count; i++)
    tmp[i] = bbuff[i];
  dest.len = count;
  if (dest.kind == COMMS_RXD_STRING)
    ((char *)dest.ptr)[-1] = (char)count; // shorten the string to the number of bytes received
  PutCommsRxData(&dest, tmp);

  if (!(rcvdlenFloat == NULL))
    *rcvdlenFloat = (MMFLOAT)count;
  else
    *rcvdlenInt = (long long int)count;

  if (channel == 0)
    i2c0->hw->intr_mask = I2C_IC_INTR_STAT_R_RX_FULL_BITS | I2C_IC_INTR_MASK_M_RD_REQ_BITS;
  else
    i2c1->hw->intr_mask = I2C_IC_INTR_STAT_R_RX_FULL_BITS | I2C_IC_INTR_MASK_M_RD_REQ_BITS;
}
// receive data from an I2C slave - master mode
void i2c2Receive(unsigned char *p)
{
  int addr, i2c2_options, rcvlen, i;
  CommsRxDest dest;
  getcsargs(&p, MAX_ARG_COUNT);
  if (!(argc & 0x01) || (argc < 7))
    SyntaxError();
  if (!I2C2_enabled)
    error("I2C not open");
  addr = getinteger(argv[0]);
  i2c2_options = getint(argv[2], 0, 1);
  I2C2_Status = 0;
  if (i2c2_options & 0x01)
    I2C2_Status = I2C_Status_BusHold;
  I2C2_Addr = addr;
  I2C2_Rcvbuf_Float = NULL;
  I2C2_Rcvbuf_Int = NULL;
  I2C2_Rcvbuf_String = NULL;
  rcvlen = getinteger(argv[4]);
  if (rcvlen < 1)
    StandardError(21);
  GetCommsRxDest(argv, argc, 6, rcvlen, &dest);
  I2C2_Rcvlen = rcvlen;
  I2C2_Sendlen = 0;
  // Receive the raw bytes into a temp buffer (the static I2C2_Rcvbuf_* pointers are left NULL so
  // i2c2_masterCommand fills only the supplied buffer), then distribute via PutCommsRxData.
  unsigned char *raw = GetTempMainMemory(rcvlen);
  unsigned int *buf = GetTempMainMemory(rcvlen * sizeof(unsigned int));
  i2c2_masterCommand(1, raw, 1); // Foreground - update mmI2Cvalue
  for (i = 0; i < rcvlen; i++)
    buf[i] = raw[i];
  PutCommsRxData(&dest, buf);
}

/**************************************************************************************************
Enable the I2C1 module - master mode
***************************************************************************************************/
void i2c_enable(int bps)
{
  ExtCfg(I2C0SDApin, EXT_COM_RESERVED, 0);
  ExtCfg(I2C0SCLpin, EXT_COM_RESERVED, 0);
  i2c_init(i2c0, bps * 1000);
  gpio_pull_up(PinDef[I2C0SDApin].GPno);
  gpio_pull_up(PinDef[I2C0SCLpin].GPno);
  I2C_enabled = 1;
}
void i2c2_enable(int bps)
{
  ExtCfg(I2C1SDApin, EXT_COM_RESERVED, 0);
  ExtCfg(I2C1SCLpin, EXT_COM_RESERVED, 0);
  i2c_init(i2c1, bps * 1000);
  gpio_pull_up(PinDef[I2C1SDApin].GPno);
  gpio_pull_up(PinDef[I2C1SCLpin].GPno);
  I2C2_enabled = 1;
}

/**************************************************************************************************
Disable the I2C1 module - master mode
***************************************************************************************************/
void i2c_disable()
{
  if (I2C_enabled)
    ++i2c_native_epoch[0];
  if (I2C_Status & I2C_Status_Slave)
  {
    irq_set_enabled(I2C0_IRQ, false);
    irq_remove_handler(I2C0_IRQ, i2c0_irq_handler);
    i2c_set_slave_mode(i2c0, false, I2C_Slave_Addr);
    i2c0->hw->intr_mask = 0;
  }
  I2C_Status = I2C_Status_Disable;
  I2C_Rcvbuf_String = NULL; // pointer to the master receive buffer
  I2C_Rcvbuf_Float = NULL;
  I2C_Rcvbuf_Int = NULL;
  I2C_Sendlen = 0; // length of the master send buffer
  I2C_Rcvlen = 0;  // length of the master receive buffer
  I2C_Addr = 0;    // I2C device address
  I2C_Timeout = 0; // master timeout value
  i2c_deinit(i2c0);
  I2C_enabled = 0;
  if (I2C0SDApin != 99)
    ExtCfg(I2C0SDApin, EXT_NOT_CONFIG, 0);
  if (I2C0SCLpin != 99)
    ExtCfg(I2C0SCLpin, EXT_NOT_CONFIG, 0);
}
void i2c2_disable()
{
  if (I2C2_enabled)
    ++i2c_native_epoch[1];
  if (I2C2_Status & I2C_Status_Slave)
  {
    irq_set_enabled(I2C1_IRQ, false);
    irq_remove_handler(I2C1_IRQ, i2c1_irq_handler);
    i2c_set_slave_mode(i2c1, false, I2C2_Slave_Addr);
    i2c1->hw->intr_mask = 0;
  }
  I2C2_Status = I2C_Status_Disable;
  I2C2_Rcvbuf_String = NULL; // pointer to the master receive buffer
  I2C2_Rcvbuf_Float = NULL;
  I2C2_Rcvbuf_Int = NULL;
  I2C2_Sendlen = 0; // length of the master send buffer
  I2C2_Rcvlen = 0;  // length of the master receive buffer
  I2C2_Addr = 0;    // I2C device address
  I2C2_Timeout = 0; // master timeout value
  i2c_deinit(i2c1);
  I2C2_enabled = 0;
  if (I2C1SDApin != 99)
    ExtCfg(I2C1SDApin, EXT_NOT_CONFIG, 0);
  if (I2C1SCLpin != 99)
    ExtCfg(I2C1SCLpin, EXT_NOT_CONFIG, 0);
}
/**************************************************************************************************
Send and/or Receive data - master mode
***************************************************************************************************/
/* Native and BASIC master operations share this transport. A write followed
   by a read uses a repeated START; hold_after is for BASIC's bus-hold mode. */
int I2C_MasterTransfer(int bus, unsigned address, const unsigned char *tx, unsigned txlen,
                       unsigned char *rx, unsigned rxlen, int hold_after, unsigned timeout_ms)
{
  i2c_inst_t *inst = bus == 0 ? i2c0 : i2c1;
  uint32_t timeout_us = timeout_ms * 1000u;
  int n;
  if (txlen)
  {
    n = i2c_write_timeout_us(inst, (uint8_t)address, tx, txlen,
                             rxlen != 0 || hold_after != 0, timeout_us);
    if (n == PICO_ERROR_TIMEOUT)
      return 2;
    if (n < 0 || (unsigned)n != txlen)
      return 1;
  }
  if (rxlen)
  {
    n = i2c_read_timeout_us(inst, (uint8_t)address, rx, rxlen,
                            hold_after != 0, timeout_us);
    if (n == PICO_ERROR_TIMEOUT)
      return 2;
    if (n < 0 || (unsigned)n != rxlen)
      return 1;
  }
  return 0;
}

/* Only non-system, configured master buses may be acquired by a C run. */
void I2C_MasterOpen(int bus, int khz, unsigned timeout_ms)
{
  int sda, scl;
  if (bus != 0 && bus != 1)
    error("Invalid I2C bus");
  if (khz != 100 && khz != 400 && khz != 1000)
    error("Valid speeds 100, 400, 1000");
  if (timeout_ms < 100 || timeout_ms > 10000)
    error("Invalid I2C timeout");
  if (bus == 0 ? I2C0locked : I2C1locked)
    error("Allocated to System I2C");
  sda = bus == 0 ? I2C0SDApin : I2C1SDApin;
  scl = bus == 0 ? I2C0SCLpin : I2C1SCLpin;
  if (sda == 99 || scl == 99)
    error("Pins not set for I2C");
  if (bus == 0 ? (I2C_enabled || (I2C_Status & I2C_Status_Slave)) :
                 (I2C2_enabled || (I2C2_Status & I2C_Status_Slave)))
    error("I2C already OPEN");
  if (ExtCurrentConfig[sda] >= EXT_COM_RESERVED ||
      ExtCurrentConfig[scl] >= EXT_COM_RESERVED)
    error("I2C pins in use");
  if (bus == 0)
  {
    I2C_Timeout = timeout_ms;
    i2c_enable(khz);
  }
  else
  {
    I2C2_Timeout = timeout_ms;
    i2c2_enable(khz);
  }
}

unsigned I2C_MasterEpoch(int bus)
{
  return bus == 0 || bus == 1 ? i2c_native_epoch[bus] : 0;
}

int I2C_MasterIsOpen(int bus)
{
  if (bus == 0)
    return I2C_enabled && !I2C0locked && !(I2C_Status & I2C_Status_Slave);
  if (bus == 1)
    return I2C2_enabled && !I2C1locked && !(I2C2_Status & I2C_Status_Slave);
  return 0;
}

void I2C_MasterClose(int bus)
{
  if (!I2C_MasterIsOpen(bus))
    return;
  if (bus == 0)
    i2c_disable();
  else
    i2c2_disable();
}

int i2c_masterCommand(int timer, unsigned char *I2C_Rcv_Buffer, int update_global)
{
  (void)timer;
  int status = I2C_MasterTransfer(0, I2C_Addr, I2C_Send_Buffer, I2C_Sendlen,
                                  I2C_Rcv_Buffer, I2C_Rcvlen,
                                  I2C_Status == I2C_Status_BusHold, I2C_Timeout);
  if (!status && I2C_Rcvlen)
    for (int i = 0; i < I2C_Rcvlen; i++)
    {
      if (I2C_Rcvbuf_String != NULL) *I2C_Rcvbuf_String++ = I2C_Rcv_Buffer[i];
      if (I2C_Rcvbuf_Float != NULL) *I2C_Rcvbuf_Float++ = I2C_Rcv_Buffer[i];
      if (I2C_Rcvbuf_Int != NULL) *I2C_Rcvbuf_Int++ = I2C_Rcv_Buffer[i];
    }
  if (status)
    I2C_Status = 0;
  if (update_global)
    mmI2Cvalue = status;
  return status;
}

int i2c2_masterCommand(int timer, unsigned char *I2C2_Rcv_Buffer, int update_global)
{
#if PICOCALC
  PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first)
#endif
  (void)timer;
  int status = I2C_MasterTransfer(1, I2C2_Addr, I2C_Send_Buffer, I2C2_Sendlen,
                                  I2C2_Rcv_Buffer, I2C2_Rcvlen,
                                  I2C2_Status == I2C_Status_BusHold, I2C2_Timeout);
  if (!status && I2C2_Rcvlen)
    for (int i = 0; i < I2C2_Rcvlen; i++)
    {
      if (I2C2_Rcvbuf_String != NULL) *I2C2_Rcvbuf_String++ = I2C2_Rcv_Buffer[i];
      if (I2C2_Rcvbuf_Float != NULL) *I2C2_Rcvbuf_Float++ = I2C2_Rcv_Buffer[i];
      if (I2C2_Rcvbuf_Int != NULL) *I2C2_Rcvbuf_Int++ = I2C2_Rcv_Buffer[i];
    }
  if (status)
    I2C2_Status = 0;
  if (update_global)
    mmI2Cvalue = status;
  return status;
}
/*  @endcond */

void fun_mmi2c(void)
{
  iret = mmI2Cvalue;
  targ = T_INT;
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */
int GeneralSend(unsigned int addr, int nbr, char *p, int update_global)
{
  int status;

  if (I2C0locked)
  {
    I2C_Sendlen = nbr; // send one byte
    I2C_Rcvlen = 0;
    I2C_Status = 0;
    memcpy(I2C_Send_Buffer, p, nbr);
    I2C_Addr = addr; // address of the device
    status = i2c_masterCommand(1, NULL, update_global);
  }
  else
  {
    I2C2_Sendlen = nbr; // send one byte
    I2C2_Rcvlen = 0;
    I2C2_Status = 0;
    memcpy(I2C_Send_Buffer, p, nbr);
    I2C2_Addr = addr; // address of the device
    status = i2c2_masterCommand(1, NULL, update_global);
  }
  return status;
}

int GeneralReceive(unsigned int addr, int nbr, char *p, int update_global)
{
  int status;

  if (I2C0locked)
  {
    I2C_Rcvbuf_Float = NULL;
    I2C_Rcvbuf_Int = NULL;
    I2C_Rcvbuf_String = NULL;
    I2C_Sendlen = 0; // send one byte
    I2C_Rcvlen = nbr;
    I2C_Status = 0;
    I2C_Addr = addr; // address of the device
    status = i2c_masterCommand(1, (unsigned char *)p, update_global);
  }
  else
  {
    I2C2_Rcvbuf_Float = NULL;
    I2C2_Rcvbuf_Int = NULL;
    I2C2_Rcvbuf_String = NULL;
    I2C2_Sendlen = 0; // send one byte
    I2C2_Rcvlen = nbr;
    I2C2_Status = 0;
    I2C2_Addr = addr; // address of the device
    status = i2c2_masterCommand(1, (unsigned char *)p, update_global);
  }
  return status;
}
int WiiSend(int nbr, char *p)
{
  unsigned int addr = nunaddr;
  return GeneralSend(addr, nbr, p, 0); // Background operation - don't update mmI2Cvalue
}

int WiiReceive(int nbr, char *p)
{
  unsigned int addr = nunaddr;
  return GeneralReceive(addr, nbr, p, 0); // Background operation - don't update mmI2Cvalue
}

uint8_t readRegister8(unsigned int addr, uint8_t reg)
{
  uint8_t buff;
  GeneralSend(addr, 1, (char *)&reg, 1);
  GeneralReceive(addr, 1, (char *)&buff, 1);
  return buff;
}
uint32_t readRegister32(unsigned int addr, uint8_t reg)
{
  uint32_t buff;
  GeneralSend(addr, 1, (char *)&reg, 1);
  GeneralReceive(addr, 4, (char *)&buff, 1);
  return buff;
}
void WriteRegister8(unsigned int addr, uint8_t reg, uint8_t data)
{
  uint8_t buff[2];
  buff[0] = reg;
  buff[1] = data;
  GeneralSend(addr, 2, (char *)buff, 1);
}
void Write8Register16(unsigned int addr, uint16_t reg, uint8_t data)
{
  uint8_t buff[3];
  buff[0] = reg >> 8;
  buff[1] = reg & 0xFF;
  buff[2] = data;
  GeneralSend(addr, 3, (char *)buff, 1);
}
uint8_t read8Register16(unsigned int addr, uint16_t reg)
{
  uint8_t buff;
  uint8_t rbuff[2];
  rbuff[0] = reg >> 8;
  rbuff[1] = reg & 0xFF;
  if (I2C0locked)
    I2C_Status = I2C_Status_BusHold;
  else
    I2C2_Status = I2C_Status_BusHold;
  GeneralSend(addr, 2, (char *)rbuff, 1);
  if (I2C0locked)
    I2C_Status = 0;
  else
    I2C2_Status = 0;
  GeneralReceive(addr, 1, (char *)&buff, 1);
  return buff;
}
void readNRegister16(unsigned int addr, uint16_t reg, uint8_t *buff, int nbr)
{
  uint8_t rbuff[2];
  rbuff[0] = reg >> 8;
  rbuff[1] = reg & 0xFF;
  if (I2C0locked)
    I2C_Status = I2C_Status_BusHold;
  else
    I2C2_Status = I2C_Status_BusHold;
  GeneralSend(addr, 2, (char *)rbuff, 1);
  if (I2C0locked)
    I2C_Status = 0;
  else
    I2C2_Status = 0;
  GeneralReceive(addr, nbr, (char *)buff, 1);
}

void nunproc(void)
{
  static int lastc = 0, lastz = 0;
  nunstruct[5].x = nunbuff[0];
  nunstruct[5].y = nunbuff[1];
  nunstruct[5].ax = nunbuff[2] << 2;
  nunstruct[5].ay = nunbuff[3] << 2;
  nunstruct[5].az = nunbuff[4] << 2;
  nunstruct[5].Z = (~(nunbuff[5] & 1)) & 1;
  nunstruct[5].C = (~((nunbuff[5] & 2) >> 1)) & 1;
  nunstruct[5].ax += ((nunbuff[5] >> 2) & 3);
  nunstruct[5].ay += ((nunbuff[5] >> 4) & 3);
  nunstruct[5].az += ((nunbuff[5] >> 6) & 3);
  if (lastc == 0 && nunstruct[5].C)
  {
    lastc = 1;
    nunfoundc[5] = 1;
    if (nunInterruptc[5] != NULL) IntSignal();
  }
  if (lastz == 0 && nunstruct[5].Z)
  {
    lastz = 1;
    nunfoundc[5] = 1;
    if (nunInterruptc[5] != NULL) IntSignal();
  }
  if (nunstruct[5].C == 0)
    lastc = 0;
  if (nunstruct[5].Z == 0)
    lastz = 0;
}

/*  @endcond */
void MIPS16 cmd_Nunchuck(void)
{
  unsigned char *tp = NULL;
  uint32_t id = 0;
  if ((tp = checkstring(cmdline, (unsigned char *)"OPEN")))
  {
    getcsargs(&tp, 1);
    if (!(I2C0locked || I2C1locked))
      StandardError(44);
    if (classic1 || nunchuck1)
      StandardError(31);
    memset((void *)&nunstruct[5].x, 0, sizeof(nunstruct[5]));
    int retry = 5;
    int status;
    do
    {
      status = WiiSend(sizeof(nuninit), (char *)nuninit);
      uSec(5000);
    } while (status && retry--);
    if (status)
      error("Nunchuck not connected");
    status = WiiSend(sizeof(nuninit2), (char *)nuninit2);
    if (status)
      error("Nunchuck not connected");
    uSec(5000);
    retry = 5;
    do
    {
      status = WiiSend(sizeof(nunid), (char *)nunid);
      uSec(5000);
      status = WiiReceive(4, (char *)&id);
      uSec(5000);
    } while (status && retry--);
    if (status)
      error("Device ID not returned");
    nunstruct[5].type = swap32(id);
    if (nunstruct[5].type != 0xA4200000)
      error("Device connected is not a Nunchuck");
    uSec(5000);
    retry = 5;
    nunbuff[5] = 0;
    if (argc == 1)
    {
      if (nunInterruptc[5] == NULL)
        nunfoundc[5] = 0; // a press only counts while armed: not one from before or an earlier run
      nunInterruptc[5] = (char *)GetIntAddress(argv[0]); // get the interrupt location
      IntSignal();
    }
    nunchuck1 = 1;
    while (nunchuck1 == 1)
      routinechecks();
    if (nunbuff[5] == 0 || nunbuff[5] == 255)
    {
      nunchuck1 = 0;
      error("Nunchuck not responding");
    }
    nunproc();
    return;
  }
  else if ((tp = checkstring(cmdline, (unsigned char *)"CLOSE")))
  {
    if (!nunchuck1)
      error("Not open");
    nunchuck1 = 0;
    nunchuckread = false;
    WiiReceive(6, (char *)nunbuff);
    nunInterruptc[5] = NULL;
  }
  else
    SyntaxError();
  ;
}

void MIPS16 cmd_Classic(void)
{
  unsigned char *tp = NULL;
  uint32_t id = 0;
  if ((tp = checkstring(cmdline, (unsigned char *)"OPEN")))
  {
    getcsargs(&tp, 3);
    if (!(I2C0locked || I2C1locked))
      StandardError(44);
    if (classic1 || nunchuck1)
      StandardError(31);
    memset((void *)&nunstruct[0].x, 0, sizeof(nunstruct[0]));
    int retry = 5;
    int status;
    do
    {
      status = WiiSend(sizeof(nuninit), (char *)nuninit);
      uSec(5000);
    } while (status && retry--);
    if (status)
      error("Classic not connected");
    status = WiiSend(sizeof(nuninit2), (char *)nuninit2);
    if (status)
      error("Classic not connected");
    uSec(5000);
    retry = 5;
    do
    {
      status = WiiSend(sizeof(nunid), (char *)nunid);
      uSec(5000);
      status = WiiReceive(4, (char *)&id);
      uSec(5000);
    } while (status && retry--);
    if (status)
      error("Device ID not returned");
    nunstruct[0].type = swap32(id);
    if (nunstruct[0].type == 0xA4200000)
      error("Device connected is a Nunchuck");
    uSec(5000);
    if (argc >= 1)
    {
      if (nunInterruptc[0] == NULL)
        nunfoundc[0] = 0; // a press only counts while armed: not one from before or an earlier run
      nunInterruptc[0] = (char *)GetIntAddress(argv[0]); // get the interrupt location
      IntSignal();
      nunstruct[0].x1 = 0b111111111111111;
      if (argc == 3)
        nunstruct[0].x1 = getint(argv[2], 0, 0b111111111111111);
    }
    classic1 = 1;
    while (classic1 == 1)
      routinechecks();
    if (nunbuff[0] == 0 || nunbuff[0] == 255)
    {
      classic1 = 0;
      error("Classic not responding");
    }
    classicproc();
    return;
  }
  else if ((tp = checkstring(cmdline, (unsigned char *)"CLOSE")))
  {
    if (!classic1)
      error("Not open");
    classic1 = 0;
    classicread = false;
    WiiReceive(6, (char *)nunbuff);
    nunInterruptc[0] = NULL;
  }
  else
    SyntaxError();
  ;
}

/*
 * @cond
 * The following section will be excluded from the documentation.
 */

void classicproc(void)
{
  //	int ax; //classic left x
  //	int ay; //classic left y
  //	int az; //classic centre
  //	int Z;  //classic right x
  //	int C;  //classic right y
  //	int L;  //classic left analog
  //	int R;  //classic right analog
  //	unsigned short x0; //classic buttons
  static unsigned short buttonlast = 0;
  unsigned short inttest = (((nunbuff[4] >> 1) | (nunbuff[5] << 7)) ^ 0b111111111111111) & nunstruct[0].x1;
  nunstruct[0].classic[0] = nunbuff[0];
  nunstruct[0].classic[1] = nunbuff[1];
  nunstruct[0].classic[2] = nunbuff[2];
  nunstruct[0].classic[3] = nunbuff[3];
  nunstruct[0].classic[4] = nunbuff[4];
  nunstruct[0].classic[5] = nunbuff[5];
  if (inttest != buttonlast)
  {
    nunfoundc[0] = 1;
    if (nunInterruptc[0] != NULL) IntSignal();
  }
  buttonlast = inttest;
  nunstruct[0].ax = (nunbuff[0] & 0b111111) << 2;
  nunstruct[0].ay = (nunbuff[1] & 0b111111) << 2;
  nunstruct[0].Z = (((nunbuff[2] & 0b10000000) >> 7) |
                    ((nunbuff[1] & 0b11000000) >> 5) |
                    ((nunbuff[0] & 0b11000000) >> 3))
                   << 3;
  nunstruct[0].C = (nunbuff[2] & 0b11111) << 3;
  nunstruct[0].R = ((nunbuff[3] & 0b00011111)) << 3;
  nunstruct[0].L = (((nunbuff[3] & 0b11100000) >> 5) |
                    ((nunbuff[2] & 0b01100000) >> 2))
                   << 3;
  nunstruct[0].x0 = ((nunbuff[4] >> 1) | (nunbuff[5] << 7)) ^ 0b111111111111111;
}

// Camera is available on the SPI-panel builds as before, and additionally on the
// full-fat HDMI builds (plain HDMI + HDMIUSB) which have a mode-4 320x240 RGB555
// framebuffer to render into. HDMICUTDOWN (HDMIWEB/HDMIBTH) is excluded - those
// variants have no spare command/function token slots.
#if !defined(PICOMITEVGA) || (defined(HDMI) && !defined(HDMICUTDOWN))
#if defined(rp2350) || defined(PICOMITEWEB) || defined(PICOMITE)
#define ov7670_address 0x21
#define ov2640_address 0x30
// OV2640 DVP pixel-clock divider (R_DVP_SP, DSP reg 0xD3). Higher = slower PCLK. Set so
// the bit-banged capture keeps up at the lower RP2350 CPU speeds (e.g. PicoMiteRP2350);
// used for BOTH the RGB565 preview and the JPEG capture so they always match.
#define OV2640_DVP_CLK 0x10
// OV5640 SCCB (I2C) address. The OV5640 uses 16-bit register addresses (unlike the 8-bit
// OV7670/OV2640) - see sccb_write16/readregister16. The canonical ArduCAM tables are run
// UNMODIFIED (the RP2350 bit-bang keeps up with the normal QVGA pixel rate, like the
// OV2640). Hard-won clocking notes, do not repeat: lowering the PLL multiplier 0x3036
// destabilises the chip and corrupts the SCCB interface (chip-id reads garbage, writes
// dropped); DVP divider 0x3824 >= 0x10 stalls the whole DVP timing generator (VSYNC dead).
#define ov5640_address 0x3C
#define CAM_OV7670 0
#define CAM_OV2640 1
#define CAM_OV5640 2
int CameraType = CAM_OV7670;             // selected by the CAMERA OPEN keyword (default OV7670)
uint8_t camera_address = ov7670_address; // SCCB/I2C address for ov7670_set/readregister
#define top 120
#define left 160
uint8_t PCLK = 0;
uint8_t XCLK = 0;
uint8_t HREF = 0;
uint8_t VSYNC = 0;
uint8_t RESET = 0;
uint8_t D0 = 0;
uint8_t XCLKGP = 0;
uint8_t PCLKGP = 0;
uint8_t VSYNCGP = 0;
uint8_t HREFGP = 0;
// Active capture geometry. Default 160x120 (QQVGA); QVGA (320x240) is RP2350-only.
int CameraWidth = 160;
int CameraHeight = 120;
// extern volatile int ExtCurrentConfig[];
void cameraclose(void)
{
  if (PCLK)
    ExtCfg(PCLK, EXT_NOT_CONFIG, 0);
  if (HREF)
    ExtCfg(HREF, EXT_NOT_CONFIG, 0);
  if (VSYNC)
    ExtCfg(VSYNC, EXT_NOT_CONFIG, 0);
  if (RESET)
    ExtCfg(RESET, EXT_NOT_CONFIG, 0);
  if (D0)
  {
    int startdata = PinDef[D0].GPno;
    for (int i = startdata; i < startdata + 8; i++)
    {
      ExtCfg(PINMAP[i], EXT_NOT_CONFIG, 0);
    }
  }
  if (XCLK)
  {
    if (CameraSlice != -1) // OV7670 drives XCLK via PWM; a self-clocked OV2640 uses pin1 as PWDN (no PWM)
      PWMoff(CameraSlice);
    ExtCfg(XCLK, EXT_NOT_CONFIG, 0);
  }
  CameraSlice = -1;
  CameraChannel = -1;
  PCLK = HREF = VSYNC = D0 = XCLK = 0;
}
int readregister(int reg)
{
  unsigned char buff[2];
  if (I2C0locked)
  {
    I2C_Sendlen = 1; // send one byte
    I2C_Rcvlen = 0;
    *I2C_Send_Buffer = reg;        // the first register to read
    I2C_Addr = camera_address;     // address of the device
    i2c_masterCommand(1, NULL, 1); // Foreground - update mmI2Cvalue
  }
  else
  {
    I2C2_Sendlen = 1; // send one byte
    I2C2_Rcvlen = 0;
    *I2C_Send_Buffer = reg;         // the first register to read
    I2C2_Addr = camera_address;     // address of the device
    i2c2_masterCommand(1, NULL, 1); // Foreground - update mmI2Cvalue
  }
  if (mmI2Cvalue)
  {
    cameraclose();
    error("I2C failure");
  }
  uSec(1000);
  if (I2C0locked)
  {
    I2C_Rcvbuf_Float = NULL;
    I2C_Rcvbuf_Int = NULL;
    I2C_Rcvlen = 1; // get 7 bytes
    I2C_Sendlen = 0;
    I2C_Addr = camera_address;     // address of the device
    i2c_masterCommand(1, buff, 1); // Foreground - update mmI2Cvalue
  }
  else
  {
    I2C2_Rcvbuf_Float = NULL;
    I2C2_Rcvbuf_Int = NULL;
    I2C2_Rcvlen = 1; // get 7 bytes
    I2C2_Sendlen = 0;
    I2C2_Addr = camera_address;     // address of the device
    i2c2_masterCommand(1, buff, 1); // Foreground - update mmI2Cvalue
  }
  uSec(1000);
  return buff[0];
}

void ov7670_set(char a, char b)
{
  // send the command
  if (I2C0locked)
  {
    I2C_Sendlen = 2; // send one byte
    I2C_Rcvlen = 0;
    I2C_Send_Buffer[0] = a;        // the first register to read
    I2C_Send_Buffer[1] = b;        // the first register to read
    I2C_Addr = camera_address;     // address of the device
    i2c_masterCommand(1, NULL, 1); // Foreground - update mmI2Cvalue
  }
  else
  {
    I2C2_Sendlen = 2; // send one byte
    I2C2_Rcvlen = 0;
    I2C_Send_Buffer[0] = a;         // the first register to read
    I2C_Send_Buffer[1] = b;         // the first register to read
    I2C2_Addr = camera_address;     // address of the device
    i2c2_masterCommand(1, NULL, 1); // Foreground - update mmI2Cvalue
  }
  if (mmI2Cvalue)
  {
    cameraclose();
    error("I2C failure");
  }
  if (a == REG_COM7 && b == COM7_RESET)
  {
    uSec(500000);
    return;
  }
  uSec(1000);
  if (readregister(a) != b)
    error("Camera Config Failure");
  uSec(1000);
  return;
}

#ifdef rp2350 // SCCB no-verify write - only the OV2640 (RP2350) needs it
// SCCB write with no read-back verify. Used for the OV2640 init: many of its
// DSP / bank-select (0xFF) / write-pointer registers do not read back the value
// written, so ov7670_set's verify would false-fail.
void sccb_write(unsigned char a, unsigned char b)
{
  if (I2C0locked)
  {
    I2C_Sendlen = 2;
    I2C_Rcvlen = 0;
    I2C_Send_Buffer[0] = a;
    I2C_Send_Buffer[1] = b;
    I2C_Addr = camera_address;
    i2c_masterCommand(1, NULL, 1);
  }
  else
  {
    I2C2_Sendlen = 2;
    I2C2_Rcvlen = 0;
    I2C_Send_Buffer[0] = a;
    I2C_Send_Buffer[1] = b;
    I2C2_Addr = camera_address;
    i2c2_masterCommand(1, NULL, 1);
  }
  if (mmI2Cvalue)
  {
    cameraclose();
    error("I2C failure");
  }
  uSec(1000);
}

// SCCB write with a 16-bit register address (OV5640): send reg-hi, reg-lo, value.
void sccb_write16(uint16_t reg, uint8_t val)
{
  if (I2C0locked)
  {
    I2C_Sendlen = 3;
    I2C_Rcvlen = 0;
    I2C_Send_Buffer[0] = reg >> 8;
    I2C_Send_Buffer[1] = reg & 0xff;
    I2C_Send_Buffer[2] = val;
    I2C_Addr = camera_address;
    i2c_masterCommand(1, NULL, 1);
  }
  else
  {
    I2C2_Sendlen = 3;
    I2C2_Rcvlen = 0;
    I2C_Send_Buffer[0] = reg >> 8;
    I2C_Send_Buffer[1] = reg & 0xff;
    I2C_Send_Buffer[2] = val;
    I2C2_Addr = camera_address;
    i2c2_masterCommand(1, NULL, 1);
  }
  if (mmI2Cvalue)
  {
    cameraclose();
    error("I2C failure");
  }
  uSec(1000);
}

// Read one byte from a 16-bit register address (OV5640): write reg-hi/reg-lo, then read.
int readregister16(uint16_t reg)
{
  unsigned char buff[2];
  if (I2C0locked)
  {
    I2C_Sendlen = 2;
    I2C_Rcvlen = 0;
    I2C_Send_Buffer[0] = reg >> 8;
    I2C_Send_Buffer[1] = reg & 0xff;
    I2C_Addr = camera_address;
    i2c_masterCommand(1, NULL, 1);
  }
  else
  {
    I2C2_Sendlen = 2;
    I2C2_Rcvlen = 0;
    I2C_Send_Buffer[0] = reg >> 8;
    I2C_Send_Buffer[1] = reg & 0xff;
    I2C2_Addr = camera_address;
    i2c2_masterCommand(1, NULL, 1);
  }
  if (mmI2Cvalue)
  {
    cameraclose();
    error("I2C failure");
  }
  uSec(1000);
  if (I2C0locked)
  {
    I2C_Rcvbuf_Float = NULL;
    I2C_Rcvbuf_Int = NULL;
    I2C_Rcvlen = 1;
    I2C_Sendlen = 0;
    I2C_Addr = camera_address;
    i2c_masterCommand(1, buff, 1);
  }
  else
  {
    I2C2_Rcvbuf_Float = NULL;
    I2C2_Rcvbuf_Int = NULL;
    I2C2_Rcvlen = 1;
    I2C2_Sendlen = 0;
    I2C2_Addr = camera_address;
    i2c2_masterCommand(1, buff, 1);
  }
  uSec(1000);
  return buff[0];
}
#endif // rp2350 (sccb_write)

// Drive a camera register table: {reg,value} pairs ending with {0xFF,0xFF}.
// verify=1 -> ov7670_set (read-back checked, OV7670). verify=0 -> sccb_write
// (no read-back; required for the OV2640 whose DSP/bank/pointer regs don't read back).
void load_camera_regs(const OV7670_command *t, int verify)
{
  for (int i = 0; !(t[i].reg == 0xFF && t[i].value == 0xFF); i++)
  {
    if (verify)
      ov7670_set(t[i].reg, t[i].value);
#ifdef rp2350
    else
      sccb_write(t[i].reg, t[i].value); // OV2640 tables (no read-back)
#endif
  }
}

#ifdef rp2350
// Drive an OV5640 (16-bit register address) table, terminated with {0xFFFF, 0xFF}.
void load_camera_regs16(const OV5640_command *t)
{
  for (int i = 0; !(t[i].reg == 0xFFFF && t[i].value == 0xFF); i++)
    sccb_write16(t[i].reg, t[i].value);
}
#endif

void OV7670_test_pattern(OV7670_pattern pattern)
{
  // Read current SCALING_XSC and SCALING_YSC register settings,
  // so image scaling settings aren't corrupted.
  uint8_t xsc = readregister(OV7670_REG_SCALING_XSC);
  uint8_t ysc = readregister(OV7670_REG_SCALING_YSC);
  if (pattern & 1)
  {
    xsc |= 0x80;
  }
  else
  {
    xsc &= ~0x80;
  }
  if (pattern & 2)
  {
    ysc |= 0x80;
  }
  else
  {
    ysc &= ~0x80;
  }
  // Write modified results back to SCALING_XSC and SCALING_YSC registers
  ov7670_set(OV7670_REG_SCALING_XSC, xsc);
  ov7670_set(OV7670_REG_SCALING_YSC, ysc);
}

static const OV7670_command
    OV7670_yuv[] = {
        // Manual output format, YUV, use full output range
        {
            OV7670_REG_COM7,
            OV7670_COM7_YUV},
        {OV7670_REG_COM15,
         OV7670_COM15_R00FF},
        {0xFF,
         0xFF}},
    OV7670_rgb[] = {
        // Manual output format, RGB, use RGB565 and full 0-255 output range
        {OV7670_REG_COM7, OV7670_COM7_RGB},
        {OV7670_REG_RGB444, 0},
        {OV7670_REG_COM15, OV7670_COM15_RGB565 | OV7670_COM15_R00FF},
        {0xFF, 0xFF}};

// OV7670 RGB565 register init - table driven (was ~200 inline ov7670_set calls).
// Driven with verify=1; {REG_COM7,COM7_RESET} entries get the 500ms reset delay
// inside ov7670_set. Saturation and frame size are applied separately afterwards.
static const OV7670_command OV7670_init[] = {
    {REG_COM7, COM7_RESET}, {REG_COM7, COM7_RESET}, {REG_RGB444, 0}, {REG_COM10, 0x02}, {REG_MVFP, 0x37}, {REG_COM11, 0x0A}, {REG_COM7, COM7_RGB}, {REG_COM1, 0}, {REG_COM15, COM15_RGB565}, {REG_COM9, 0x2A}, {REG_TSLB, 0x04}, {REG_COM13, 0xc8}, {REG_HSTART, 0x13}, {REG_HSTOP, 0x01}, {REG_HREF, 0xb6}, {REG_VSTART, 0x02}, {REG_VSTOP, 0x7a}, {REG_VREF, 0x0a}, {REG_COM5, 0x61}, {REG_COM6, 0x4b}, {0x16, 0x02}, {0x21, 0x02}, {0x22, 0x91}, {0x29, 0x07}, {0x33, 0x0b}, {0x35, 0x0b}, {0x37, 0x1d}, {0x38, 0x71}, {0x39, 0x2a}, {REG_COM12, 0x78}, {0x4d, 0x40}, {0x4e, 0x20}, {REG_GFIX, 0}, {0x74, 0x10}, {0x8d, 0x4f}, {0x8e, 0}, {0x8f, 0}, {0x90, 0}, {0x91, 0}, {0x96, 0}, {0x9a, 0}, {0xb0, 0x84}, {0xb1, 0x0c}, {0xb2, 0x0e}, {0xb3, 0x82}, {0xb8, 0x0a}, {0x7a, 0x20}, {0x7b, 0x10}, {0x7c, 0x1e}, {0x7d, 0x35}, {0x7e, 0x5a}, {0x7f, 0x69}, {0x80, 0x76}, {0x81, 0x80}, {0x82, 0x88}, {0x83, 0x8f}, {0x84, 0x96}, {0x85, 0xa3}, {0x86, 0xaf}, {0x87, 0xc4}, {0x88, 0xd7}, {0x89, 0xe8}, {0x13, COM8_FASTAEC | COM8_AECSTEP | COM8_BFILT}, {0x00, 0}, {0x10, 0}, {0x0d, 0x40}, {0x14, 0x18}, {0xa5, 0x05}, {0xab, 0x07}, {0x24, 0x95}, {0x25, 0x33}, {0x26, 0xe3}, {0x9f, 0x78}, {0xa0, 0x68}, {0xa1, 0x03}, {0xa6, 0xd8}, {0xa7, 0xd8}, {0xa8, 0xf0}, {0xa9, 0x90}, {0xaa, 0x94}, {0x13, COM8_FASTAEC | COM8_AECSTEP | COM8_BFILT | COM8_AGC | COM8_AEC}, {0x0e, 0x61}, {0x0f, 0x4b}, {0x16, 0x02}, {0x21, 0x02}, {0x22, 0x91}, {0x29, 0x07}, {0x33, 0x0b}, {0x35, 0x0b}, {0x37, 0x1d}, {0x38, 0x71}, {0x39, 0x2a}, {0x4d, 0x40}, {0x4e, 0x20}, {0x69, 0}, {0x74, 0x10}, {0x8d, 0x4f}, {0x8e, 0}, {0x8f, 0}, {0x90, 0}, {0x91, 0}, {0x96, 0}, {0x9a, 0}, {0xb0, 0x84}, {0xb1, 0x0c}, {0xb2, 0x0e}, {0xb3, 0x82}, {0xb8, 0x0a}, {0x43, 0x0a}, {0x44, 0xf0}, {0x45, 0x34}, {0x46, 0x58}, {0x47, 0x28}, {0x48, 0x3a}, {0x59, 0x88}, {0x5a, 0x88}, {0x5b, 0x44}, {0x5c, 0x67}, {0x5d, 0x49}, {0x5e, 0x0e}, {0x6c, 0x0a}, {0x6d, 0x55}, {0x6e, 0x11}, {0x6f, 0x9f}, {0x6a, 0x40}, {0x01, 0x40}, {0x02, 0x60}, {0x4f, 0x80}, {0x50, 0x80}, {0x51, 0x00}, {0x52, 0x22}, {0x53, 0x5e}, {0x54, 0x80}, {0x56, 0x40}, {0x58, 0x9e}, {0x59, 0x88}, {0x5a, 0x88}, {0x5b, 0x44}, {0x5c, 0x67}, {0x5d, 0x49}, {0x5e, 0x0e}, {0x69, 0x00}, {0x6a, 0x40}, {0x6b, 0x0a}, {0x6c, 0x0a}, {0x6d, 0x55}, {0x6e, 0x11}, {0x6f, 0x9f}, {0xb0, 0x84}, {0x13, COM8_FASTAEC | COM8_AECSTEP | COM8_BFILT | COM8_AGC | COM8_AEC | COM8_AWB}, {0x4f, 0x80}, {0x50, 0x80}, {0x51, 0}, {0x52, 0x22}, {0x53, 0x5e}, {0x54, 0x80}, {0x58, 0x9e}, {0x41, 0x08}, {0x3f, 0}, {0x75, 0x05}, {0x76, 0xe1}, {0x4c, 0}, {0x77, 0x01}, {0x3d, 0xc3}, {0x4b, 0x09}, {0x41, 0x38}, {0x56, 0x40}, {0x34, 0x11}, {0x3b, COM11_EXP | COM11_HZAUTO}, {0xa4, 0x88}, {0x96, 0}, {0x97, 0x30}, {0x98, 0x20}, {0x99, 0x30}, {0x9a, 0x84}, {0x9b, 0x29}, {0x9c, 0x03}, {0x9d, 0x4c}, {0x9e, 0x3f}, {0x78, 0x04}, {0x79, 0x01}, {0xc8, 0xf0}, {0x79, 0x0f}, {0xc8, 0x00}, {0x79, 0x10}, {0xc8, 0x7e}, {0x79, 0x0a}, {0xc8, 0x80}, {0x79, 0x0b}, {0xc8, 0x01}, {0x79, 0x0c}, {0xc8, 0x0f}, {0x79, 0x0d}, {0xc8, 0x20}, {0x79, 0x09}, {0xc8, 0x80}, {0x79, 0x02}, {0xc8, 0xc0}, {0x79, 0x03}, {0xc8, 0x40}, {0x79, 0x05}, {0xc8, 0x30}, {0x79, 0x26}, {0xFF, 0xFF}};

#ifdef rp2350 // OV2640 register tables - RP2350 only (the OV2640 is not supported on the RP2040)
// OV2640 RGB565 QVGA (320x240) init - canonical ArduCAM OV2640_QVGA table.
// Bank-switched: reg 0xFF selects sensor(1)/DSP(0) bank. Output format RGB565
// (DSP IMAGE_MODE 0xDA=0x08). Driven with verify=0 (sccb_write) - OV2640 DSP/
// pointer regs don't read back. {0xFF,0xFF} terminator (0xFF=bank reg, never 0xFF value).
static const OV7670_command OV2640_QVGA[] = {
    {0xff, 0x00}, {0x2c, 0xff}, {0x2e, 0xdf}, {0xff, 0x01}, {0x3c, 0x32}, {0x11, 0x00}, {0x09, 0x02}, {0x04, 0x28}, {0x13, 0xe5}, {0x14, 0x48}, {0x2c, 0x0c}, {0x33, 0x78}, {0x3a, 0x33}, {0x3b, 0xfb}, {0x3e, 0x00}, {0x43, 0x11}, {0x16, 0x10}, {0x39, 0x02}, {0x35, 0x88}, {0x22, 0x0a}, {0x37, 0x40}, {0x23, 0x00}, {0x34, 0xa0}, {0x06, 0x02}, {0x06, 0x88}, {0x07, 0xc0}, {0x0d, 0xb7}, {0x0e, 0x01}, {0x4c, 0x00}, {0x4a, 0x81}, {0x21, 0x99}, {0x24, 0x28}, {0x25, 0x20}, {0x26, 0x82}, {0x5c, 0x00}, {0x63, 0x00}, {0x46, 0x22}, {0x0c, 0x3a}, {0x5d, 0x55}, {0x5e, 0x7d}, {0x5f, 0x7d}, {0x60, 0x55}, {0x61, 0x70}, {0x62, 0x80}, {0x7c, 0x05}, {0x20, 0x80}, {0x28, 0x30}, {0x6c, 0x00}, {0x6d, 0x80}, {0x6e, 0x00}, {0x70, 0x02}, {0x71, 0x94}, {0x73, 0xc1}, {0x3d, 0x34}, {0x12, 0x04}, {0x5a, 0x57}, {0x4f, 0xbb}, {0x50, 0x9c}, {0xff, 0x00}, {0xe5, 0x7f}, {0xf9, 0xc0}, {0x41, 0x24}, {0xe0, 0x14}, {0x76, 0xff}, {0x33, 0xa0}, {0x42, 0x20}, {0x43, 0x18}, {0x4c, 0x00}, {0x87, 0xd0}, {0x88, 0x3f}, {0xd7, 0x03}, {0xd9, 0x10}, {0xd3, 0x82}, {0xc8, 0x08}, {0xc9, 0x80}, {0x7c, 0x00}, {0x7d, 0x02}, {0x7c, 0x03}, {0x7d, 0x68}, {0x7d, 0x68}, // SDE: enable saturation (0x02) + boost U/V (0x68)
    {0x7c, 0x08},
    {0x7d, 0x20},
    {0x7d, 0x10},
    {0x7d, 0x0e},
    {0x90, 0x00},
    {0x91, 0x0e},
    {0x91, 0x1a},
    {0x91, 0x31},
    {0x91, 0x5a},
    {0x91, 0x69},
    {0x91, 0x75},
    {0x91, 0x7e},
    {0x91, 0x88},
    {0x91, 0x8f},
    {0x91, 0x96},
    {0x91, 0xa3},
    {0x91, 0xaf},
    {0x91, 0xc4},
    {0x91, 0xd7},
    {0x91, 0xe8},
    {0x91, 0x20},
    {0x92, 0x00},
    {0x93, 0x06},
    {0x93, 0xe3},
    {0x93, 0x03},
    {0x93, 0x03},
    {0x93, 0x00},
    {0x93, 0x02},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x96, 0x00},
    {0x97, 0x08},
    {0x97, 0x19},
    {0x97, 0x02},
    {0x97, 0x0c},
    {0x97, 0x24},
    {0x97, 0x30},
    {0x97, 0x28},
    {0x97, 0x26},
    {0x97, 0x02},
    {0x97, 0x98},
    {0x97, 0x80},
    {0x97, 0x00},
    {0x97, 0x00},
    {0xa4, 0x00},
    {0xa8, 0x00},
    {0xc5, 0x11},
    {0xc6, 0x51},
    {0xbf, 0x80},
    {0xc7, 0x10},
    {0xb6, 0x66},
    {0xb8, 0xa5},
    {0xb7, 0x64},
    {0xb9, 0x7c},
    {0xb3, 0xaf},
    {0xb4, 0x97},
    {0xb5, 0xff},
    {0xb0, 0xc5},
    {0xb1, 0x94},
    {0xb2, 0x0f},
    {0xc4, 0x5c},
    {0xa6, 0x00},
    {0xa7, 0x20},
    {0xa7, 0xd8},
    {0xa7, 0x1b},
    {0xa7, 0x31},
    {0xa7, 0x00},
    {0xa7, 0x18},
    {0xa7, 0x20},
    {0xa7, 0xd8},
    {0xa7, 0x19},
    {0xa7, 0x31},
    {0xa7, 0x00},
    {0xa7, 0x18},
    {0xa7, 0x20},
    {0xa7, 0xd8},
    {0xa7, 0x19},
    {0xa7, 0x31},
    {0xa7, 0x00},
    {0xa7, 0x18},
    {0x7f, 0x00},
    {0xe5, 0x1f},
    {0xe1, 0x77},
    {0xdd, 0x7f},
    {0xc2, 0x0e},
    {0xff, 0x00},
    {0xe0, 0x04},
    {0xc0, 0xc8},
    {0xc1, 0x96},
    {0x86, 0x3d},
    {0x51, 0x90},
    {0x52, 0x2c},
    {0x53, 0x00},
    {0x54, 0x00},
    {0x55, 0x88},
    {0x57, 0x00},
    {0x50, 0x92},
    {0x5a, 0x50},
    {0x5b, 0x3c},
    {0x5c, 0x00},
    {0xd3, OV2640_DVP_CLK},
    {0xe0, 0x00},
    {0xff, 0x00}, // 0xD3 (R_DVP_SP) slows DVP PCLK for the bit-banged capture
    {0x05, 0x00},
    {0xda, 0x08},
    {0xd7, 0x03},
    {0xe0, 0x00},
    {0x05, 0x00},
    {0xFF, 0xFF}};

// OV2640 JPEG base init (ArduCAM)
static const OV7670_command OV2640_JPEG_INIT[] = {
    {0xff, 0x00}, {0x2c, 0xff}, {0x2e, 0xdf}, {0xff, 0x01}, {0x3c, 0x32}, {0x11, 0x00}, {0x09, 0x02}, {0x04, 0x28}, {0x13, 0xe5}, {0x14, 0x48}, {0x2c, 0x0c}, {0x33, 0x78}, {0x3a, 0x33}, {0x3b, 0xfb}, {0x3e, 0x00}, {0x43, 0x11}, {0x16, 0x10}, {0x39, 0x92}, {0x35, 0xda}, {0x22, 0x1a}, {0x37, 0xc3}, {0x23, 0x00}, {0x34, 0xc0}, {0x36, 0x1a}, {0x06, 0x88}, {0x07, 0xc0}, {0x0d, 0x87}, {0x0e, 0x41}, {0x4c, 0x00}, {0x48, 0x00}, {0x5b, 0x00}, {0x42, 0x03}, {0x4a, 0x81}, {0x21, 0x99}, {0x24, 0x28}, {0x25, 0x20}, {0x26, 0x82}, {0x5c, 0x00}, {0x63, 0x00}, {0x61, 0x70}, {0x62, 0x80}, {0x7c, 0x05}, {0x20, 0x80}, {0x28, 0x30}, {0x6c, 0x00}, {0x6d, 0x80}, {0x6e, 0x00}, {0x70, 0x02}, {0x71, 0x94}, {0x73, 0xc1}, {0x12, 0x40}, {0x17, 0x11}, {0x18, 0x43}, {0x19, 0x00}, {0x1a, 0x4b}, {0x32, 0x09}, {0x37, 0xc0}, {0x4f, 0x60}, {0x50, 0xa8}, {0x6d, 0x00}, {0x3d, 0x38}, {0x46, 0x3f}, {0x4f, 0x60}, {0x0c, 0x3c}, {0xff, 0x00}, {0xe5, 0x7f}, {0xf9, 0xc0}, {0x41, 0x24}, {0xe0, 0x14}, {0x76, 0xff}, {0x33, 0xa0}, {0x42, 0x20}, {0x43, 0x18}, {0x4c, 0x00}, {0x87, 0xd5}, {0x88, 0x3f}, {0xd7, 0x03}, {0xd9, 0x10}, {0xd3, 0x82}, {0xc8, 0x08}, {0xc9, 0x80}, {0x7c, 0x00}, {0x7d, 0x02}, {0x7c, 0x03}, // SDE: enable saturation
    {0x7d, 0x68},
    {0x7d, 0x68},
    {0x7c, 0x08},
    {0x7d, 0x20},
    {0x7d, 0x10},
    {0x7d, 0x0e}, // boosted U/V (0x68)
    {0x90, 0x00},
    {0x91, 0x0e},
    {0x91, 0x1a},
    {0x91, 0x31},
    {0x91, 0x5a},
    {0x91, 0x69},
    {0x91, 0x75},
    {0x91, 0x7e},
    {0x91, 0x88},
    {0x91, 0x8f},
    {0x91, 0x96},
    {0x91, 0xa3},
    {0x91, 0xaf},
    {0x91, 0xc4},
    {0x91, 0xd7},
    {0x91, 0xe8},
    {0x91, 0x20},
    {0x92, 0x00},
    {0x93, 0x06},
    {0x93, 0xe3},
    {0x93, 0x05},
    {0x93, 0x05},
    {0x93, 0x00},
    {0x93, 0x04},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x93, 0x00},
    {0x96, 0x00},
    {0x97, 0x08},
    {0x97, 0x19},
    {0x97, 0x02},
    {0x97, 0x0c},
    {0x97, 0x24},
    {0x97, 0x30},
    {0x97, 0x28},
    {0x97, 0x26},
    {0x97, 0x02},
    {0x97, 0x98},
    {0x97, 0x80},
    {0x97, 0x00},
    {0x97, 0x00},
    {0xc3, 0xed},
    {0xa4, 0x00},
    {0xa8, 0x00},
    {0xc5, 0x11},
    {0xc6, 0x51},
    {0xbf, 0x80},
    {0xc7, 0x10},
    {0xb6, 0x66},
    {0xb8, 0xa5},
    {0xb7, 0x64},
    {0xb9, 0x7c},
    {0xb3, 0xaf},
    {0xb4, 0x97},
    {0xb5, 0xff},
    {0xb0, 0xc5},
    {0xb1, 0x94},
    {0xb2, 0x0f},
    {0xc4, 0x5c},
    {0xc0, 0x64},
    {0xc1, 0x4b},
    {0x8c, 0x00},
    {0x86, 0x3d},
    {0x50, 0x00},
    {0x51, 0xc8},
    {0x52, 0x96},
    {0x53, 0x00},
    {0x54, 0x00},
    {0x55, 0x00},
    {0x5a, 0xc8},
    {0x5b, 0x96},
    {0x5c, 0x00},
    {0xd3, 0x00},
    {0xc3, 0xed},
    {0x7f, 0x00},
    {0xda, 0x00},
    {0xe5, 0x1f},
    {0xe1, 0x67},
    {0xe0, 0x00},
    {0xdd, 0x7f},
    {0x05, 0x00},
    {0x12, 0x40},
    {0xd3, 0x04},
    {0xc0, 0x16},
    {0xc1, 0x12},
    {0x8c, 0x00},
    {0x86, 0x3d},
    {0x50, 0x00},
    {0x51, 0x2c},
    {0x52, 0x24},
    {0x53, 0x00},
    {0x54, 0x00},
    {0x55, 0x00},
    {0x5a, 0x2c},
    {0x5b, 0x24},
    {0x5c, 0x00},
    {0xFF, 0xFF}};

// OV2640 YUV422 colour space (JPEG is encoded from YUV)
static const OV7670_command OV2640_YUV422[] = {
    {0xff, 0x00}, {0x05, 0x00}, {0xda, 0x10}, {0xd7, 0x03}, {0xdf, 0x00}, {0x33, 0x80}, {0x3c, 0x40}, {0xe1, 0x77}, {0x00, 0x00}, {0xFF, 0xFF}};

// OV2640 enable JPEG output
static const OV7670_command OV2640_JPEG[] = {
    {0xe0, 0x14}, {0xe1, 0x77}, {0xe5, 0x1f}, {0xd7, 0x03}, {0xda, 0x10}, {0xe0, 0x00}, {0xff, 0x01}, {0x04, 0x08}, {0xFF, 0xFF}};

// OV2640 VGA 640x480 JPEG framesize
static const OV7670_command OV2640_640x480_JPEG[] = {
    {0xff, 0x01}, {0x11, 0x01}, {0x12, 0x00}, {0x17, 0x11}, {0x18, 0x75}, {0x32, 0x36}, {0x19, 0x01}, {0x1a, 0x97}, {0x03, 0x0f}, {0x37, 0x40}, {0x4f, 0xbb}, {0x50, 0x9c}, {0x5a, 0x57}, {0x6d, 0x80}, {0x3d, 0x34}, {0x39, 0x02}, {0x35, 0x88}, {0x22, 0x0a}, {0x37, 0x40}, {0x34, 0xa0}, {0x06, 0x02}, {0x0d, 0xb7}, {0x0e, 0x01}, {0xff, 0x00}, {0xe0, 0x04}, {0xc0, 0xc8}, {0xc1, 0x96}, {0x86, 0x3d}, {0x50, 0x89}, {0x51, 0x90}, {0x52, 0x2c}, {0x53, 0x00}, {0x54, 0x00}, {0x55, 0x88}, {0x57, 0x00}, {0x5a, 0xa0}, {0x5b, 0x78}, {0x5c, 0x00}, {0xd3, 0x04}, {0xe0, 0x00}, {0xFF, 0xFF}};
// OV2640 SVGA 800x600 JPEG framesize (ArduCAM)
static const OV7670_command OV2640_800x600_JPEG[] = {
    {0xff, 0x01}, {0x11, 0x01}, {0x12, 0x00}, {0x17, 0x11}, {0x18, 0x75}, {0x32, 0x36}, {0x19, 0x01}, {0x1a, 0x97}, {0x03, 0x0f}, {0x37, 0x40}, {0x4f, 0xbb}, {0x50, 0x9c}, {0x5a, 0x57}, {0x6d, 0x80}, {0x3d, 0x34}, {0x39, 0x02}, {0x35, 0x88}, {0x22, 0x0a}, {0x37, 0x40}, {0x34, 0xa0}, {0x06, 0x02}, {0x0d, 0xb7}, {0x0e, 0x01}, {0xff, 0x00}, {0xe0, 0x04}, {0xc0, 0xc8}, {0xc1, 0x96}, {0x86, 0x35}, {0x50, 0x89}, {0x51, 0x90}, {0x52, 0x2c}, {0x53, 0x00}, {0x54, 0x00}, {0x55, 0x88}, {0x57, 0x00}, {0x5a, 0xc8}, {0x5b, 0x96}, {0x5c, 0x00}, {0xd3, 0x02}, {0xe0, 0x00}, {0xFF, 0xFF}};
// OV2640 XGA 1024x768 JPEG framesize (ArduCAM)
static const OV7670_command OV2640_1024x768_JPEG[] = {
    {0xff, 0x01}, {0x11, 0x01}, {0x12, 0x00}, {0x17, 0x11}, {0x18, 0x75}, {0x32, 0x36}, {0x19, 0x01}, {0x1a, 0x97}, {0x03, 0x0f}, {0x37, 0x40}, {0x4f, 0xbb}, {0x50, 0x9c}, {0x5a, 0x57}, {0x6d, 0x80}, {0x3d, 0x34}, {0x39, 0x02}, {0x35, 0x88}, {0x22, 0x0a}, {0x37, 0x40}, {0x34, 0xa0}, {0x06, 0x02}, {0x0d, 0xb7}, {0x0e, 0x01}, {0xff, 0x00}, {0xc0, 0xc8}, {0xc1, 0x96}, {0x8c, 0x00}, {0x86, 0x3d}, {0x50, 0x00}, {0x51, 0x90}, {0x52, 0x2c}, {0x53, 0x00}, {0x54, 0x00}, {0x55, 0x88}, {0x5a, 0x00}, {0x5b, 0xc0}, {0x5c, 0x01}, {0xd3, 0x02}, {0xFF, 0xFF}};
// OV2640 SXGA 1280x1024 JPEG framesize (ArduCAM)
static const OV7670_command OV2640_1280x1024_JPEG[] = {
    {0xff, 0x01}, {0x11, 0x01}, {0x12, 0x00}, {0x17, 0x11}, {0x18, 0x75}, {0x32, 0x36}, {0x19, 0x01}, {0x1a, 0x97}, {0x03, 0x0f}, {0x37, 0x40}, {0x4f, 0xbb}, {0x50, 0x9c}, {0x5a, 0x57}, {0x6d, 0x80}, {0x3d, 0x34}, {0x39, 0x02}, {0x35, 0x88}, {0x22, 0x0a}, {0x37, 0x40}, {0x34, 0xa0}, {0x06, 0x02}, {0x0d, 0xb7}, {0x0e, 0x01}, {0xff, 0x00}, {0xe0, 0x04}, {0xc0, 0xc8}, {0xc1, 0x96}, {0x86, 0x3d}, {0x50, 0x00}, {0x51, 0x90}, {0x52, 0x2c}, {0x53, 0x00}, {0x54, 0x00}, {0x55, 0x88}, {0x57, 0x00}, {0x5a, 0x40}, {0x5b, 0xf0}, {0x5c, 0x01}, {0xd3, 0x02}, {0xe0, 0x00}, {0xFF, 0xFF}};
// OV2640 UXGA 1600x1200 JPEG framesize (ArduCAM) - full 2MP
static const OV7670_command OV2640_1600x1200_JPEG[] = {
    {0xff, 0x01}, {0x11, 0x01}, {0x12, 0x00}, {0x17, 0x11}, {0x18, 0x75}, {0x32, 0x36}, {0x19, 0x01}, {0x1a, 0x97}, {0x03, 0x0f}, {0x37, 0x40}, {0x4f, 0xbb}, {0x50, 0x9c}, {0x5a, 0x57}, {0x6d, 0x80}, {0x3d, 0x34}, {0x39, 0x02}, {0x35, 0x88}, {0x22, 0x0a}, {0x37, 0x40}, {0x34, 0xa0}, {0x06, 0x02}, {0x0d, 0xb7}, {0x0e, 0x01}, {0xff, 0x00}, {0xe0, 0x04}, {0xc0, 0xc8}, {0xc1, 0x96}, {0x86, 0x3d}, {0x50, 0x00}, {0x51, 0x90}, {0x52, 0x2c}, {0x53, 0x00}, {0x54, 0x00}, {0x55, 0x88}, {0x57, 0x00}, {0x5a, 0x90}, {0x5b, 0x2c}, {0x5c, 0x05}, {0xd3, 0x02}, {0xe0, 0x00}, {0xFF, 0xFF}};
// ===== OV5640 register tables (canonical ArduCAM, 16-bit register addresses) =====
// Base sensor + ISP init (YUV422, JPEG-capable). Assumes a 24MHz input clock.
static const OV5640_command OV5640_init[] = {
    {0x4740, 0x20}, {0x4050, 0x6e}, {0x4051, 0x8f}, {0x3008, 0x42}, {0x3103, 0x03}, {0x3017, 0x7f}, {0x3018, 0xff}, {0x302c, 0x02}, {0x3108, 0x01}, {0x3630, 0x2e}, {0x3632, 0xe2}, {0x3633, 0x23}, {0x3621, 0xe0}, {0x3704, 0xa0}, {0x3703, 0x5a}, {0x3715, 0x78}, {0x3717, 0x01}, {0x370b, 0x60}, {0x3705, 0x1a}, {0x3905, 0x02}, {0x3906, 0x10}, {0x3901, 0x0a}, {0x3731, 0x12}, {0x3600, 0x08}, {0x3601, 0x33}, {0x302d, 0x60}, {0x3620, 0x52}, {0x371b, 0x20}, {0x471c, 0x50}, {0x3a18, 0x00}, {0x3a19, 0xf8}, {0x3635, 0x1c}, {0x3634, 0x40}, {0x3622, 0x01}, {0x3c04, 0x28}, {0x3c05, 0x98}, {0x3c06, 0x00}, {0x3c07, 0x08}, {0x3c08, 0x00}, {0x3c09, 0x1c}, {0x3c0a, 0x9c}, {0x3c0b, 0x40}, {0x3820, 0x41}, {0x3821, 0x01}, {0x3800, 0x00}, {0x3801, 0x00}, {0x3802, 0x00}, {0x3803, 0x04}, {0x3804, 0x0a}, {0x3805, 0x3f}, {0x3806, 0x07}, {0x3807, 0x9b}, {0x3808, 0x05}, {0x3809, 0x00}, {0x380a, 0x03}, {0x380b, 0xc0}, {0x3810, 0x00}, {0x3811, 0x10}, {0x3812, 0x00}, {0x3813, 0x06}, {0x3814, 0x31}, {0x3815, 0x31}, {0x3034, 0x1a}, {0x3035, 0x21}, {0x3036, 0x46}, {0x3037, 0x13}, {0x3038, 0x00}, {0x3039, 0x00}, {0x380c, 0x07}, {0x380d, 0x68}, {0x380e, 0x03}, {0x380f, 0xd8}, {0x3c01, 0xb4}, {0x3c00, 0x04}, {0x3a08, 0x00}, {0x3a09, 0x93}, {0x3a0e, 0x06}, {0x3a0a, 0x00}, {0x3a0b, 0x7b}, {0x3a0d, 0x08}, {0x3a00, 0x3c}, {0x3a02, 0x05}, {0x3a03, 0xc4}, {0x3a14, 0x05}, {0x3a15, 0xc4}, {0x3618, 0x00}, {0x3612, 0x29}, {0x3708, 0x64}, {0x3709, 0x52}, {0x370c, 0x03}, {0x4001, 0x02}, {0x4004, 0x02}, {0x3000, 0x00}, {0x3002, 0x1c}, {0x3004, 0xff}, {0x3006, 0xc3}, {0x300e, 0x58}, {0x302e, 0x00}, {0x4300, 0x30}, {0x501f, 0x00}, {0x4713, 0x03}, {0x4407, 0x04}, {0x460b, 0x35}, {0x460c, 0x22}, {0x3824, 0x01}, {0x5001, 0xa3}, {0x3406, 0x01}, {0x3400, 0x06}, {0x3401, 0x80}, {0x3402, 0x04}, {0x3403, 0x00}, {0x3404, 0x06}, {0x3405, 0x00}, {0x5180, 0xff}, {0x5181, 0xf2}, {0x5182, 0x00}, {0x5183, 0x14}, {0x5184, 0x25}, {0x5185, 0x24}, {0x5186, 0x16}, {0x5187, 0x16}, {0x5188, 0x16}, {0x5189, 0x62}, {0x518a, 0x62}, {0x518b, 0xf0}, {0x518c, 0xb2}, {0x518d, 0x50}, {0x518e, 0x30}, {0x518f, 0x30}, {0x5190, 0x50}, {0x5191, 0xf8}, {0x5192, 0x04}, {0x5193, 0x70}, {0x5194, 0xf0}, {0x5195, 0xf0}, {0x5196, 0x03}, {0x5197, 0x01}, {0x5198, 0x04}, {0x5199, 0x12}, {0x519a, 0x04}, {0x519b, 0x00}, {0x519c, 0x06}, {0x519d, 0x82}, {0x519e, 0x38}, {0x5381, 0x1e}, {0x5382, 0x5b}, {0x5383, 0x14}, {0x5384, 0x06}, {0x5385, 0x82}, {0x5386, 0x88}, {0x5387, 0x7c}, {0x5388, 0x60}, {0x5389, 0x1c}, {0x538a, 0x01}, {0x538b, 0x98}, {0x5300, 0x08}, {0x5301, 0x30}, {0x5302, 0x3f}, {0x5303, 0x10}, {0x5304, 0x08}, {0x5305, 0x30}, {0x5306, 0x18}, {0x5307, 0x28}, {0x5309, 0x08}, {0x530a, 0x30}, {0x530b, 0x04}, {0x530c, 0x06}, {0x5480, 0x01}, {0x5481, 0x06}, {0x5482, 0x12}, {0x5483, 0x24}, {0x5484, 0x4a}, {0x5485, 0x58}, {0x5486, 0x65}, {0x5487, 0x72}, {0x5488, 0x7d}, {0x5489, 0x88}, {0x548a, 0x92}, {0x548b, 0xa3}, {0x548c, 0xb2}, {0x548d, 0xc8}, {0x548e, 0xdd}, {0x548f, 0xf0}, {0x5490, 0x15}, {0x5580, 0x06}, {0x5583, 0x40}, {0x5584, 0x20}, {0x5589, 0x10}, {0x558a, 0x00}, {0x558b, 0xf8}, {0x5000, 0xa7}, {0x5800, 0x20}, {0x5801, 0x19}, {0x5802, 0x17}, {0x5803, 0x16}, {0x5804, 0x18}, {0x5805, 0x21}, {0x5806, 0x0f}, {0x5807, 0x0a}, {0x5808, 0x07}, {0x5809, 0x07}, {0x580a, 0x0a}, {0x580b, 0x0c}, {0x580c, 0x0a}, {0x580d, 0x03}, {0x580e, 0x01}, {0x580f, 0x01}, {0x5810, 0x03}, {0x5811, 0x09}, {0x5812, 0x0a}, {0x5813, 0x03}, {0x5814, 0x01}, {0x5815, 0x01}, {0x5816, 0x03}, {0x5817, 0x08}, {0x5818, 0x10}, {0x5819, 0x0a}, {0x581a, 0x06}, {0x581b, 0x06}, {0x581c, 0x08}, {0x581d, 0x0e}, {0x581e, 0x22}, {0x581f, 0x18}, {0x5820, 0x13}, {0x5821, 0x12}, {0x5822, 0x16}, {0x5823, 0x1e}, {0x5824, 0x64}, {0x5825, 0x2a}, {0x5826, 0x2c}, {0x5827, 0x2a}, {0x5828, 0x46}, {0x5829, 0x2a}, {0x582a, 0x26}, {0x582b, 0x24}, {0x582c, 0x26}, {0x582d, 0x2a}, {0x582e, 0x28}, {0x582f, 0x42}, {0x5830, 0x40}, {0x5831, 0x42}, {0x5832, 0x08}, {0x5833, 0x28}, {0x5834, 0x26}, {0x5835, 0x24}, {0x5836, 0x26}, {0x5837, 0x2a}, {0x5838, 0x44}, {0x5839, 0x4a}, {0x583a, 0x2c}, {0x583b, 0x2a}, {0x583c, 0x46}, {0x583d, 0xce}, {0x5688, 0x22}, {0x5689, 0x22}, {0x568a, 0x42}, {0x568b, 0x24}, {0x568c, 0x42}, {0x568d, 0x24}, {0x568e, 0x22}, {0x568f, 0x22}, {0x5025, 0x00}, {0x3a0f, 0x30}, {0x3a10, 0x28}, {0x3a1b, 0x30}, {0x3a1e, 0x28}, {0x3a11, 0x61}, {0x3a1f, 0x10}, {0x4005, 0x1a}, {0x3406, 0x00}, {0x3503, 0x00}, {0x3008, 0x02}, {0xFFFF, 0xFF}};

// VGA preview timing (canonical ArduCAM ov5640_vga_preview) - THE SCALING TABLE. Sets
// 2x binning (0x3814/15), the 640x480 DVP output size, line/frame totals (HTS/VTS),
// scaler enable (0x5001) and the DVP clock dividers. MUST be loaded between OV5640_init
// and OV5640_RGB_QVGA: without it the sensor still outputs its raw large frame and a
// "QVGA" capture reads the top-left corner of a 4x bigger image (garbage + timeouts).
static const OV5640_command OV5640_VGA_PREVIEW[] = {
    {0x3035, 0x11}, {0x3036, 0x46}, {0x3c07, 0x08}, {0x3820, 0x41}, {0x3821, 0x01}, {0x3814, 0x31}, {0x3815, 0x31}, {0x3800, 0x00},
    {0x3801, 0x00}, {0x3802, 0x00}, {0x3803, 0x04}, {0x3804, 0x0a}, {0x3805, 0x3f}, {0x3806, 0x07}, {0x3807, 0x9b}, {0x3808, 0x02},
    {0x3809, 0x80}, {0x380a, 0x01}, {0x380b, 0xe0}, {0x380c, 0x07}, {0x380d, 0x68}, {0x380e, 0x03}, {0x380f, 0xd8}, {0x3813, 0x06},
    {0x3618, 0x00}, {0x3612, 0x29}, {0x3709, 0x52}, {0x370c, 0x03}, {0x3a02, 0x17}, {0x3a03, 0x10}, {0x3a14, 0x17}, {0x3a15, 0x10},
    {0x4004, 0x02}, {0x3002, 0x1c}, {0x3006, 0xc3}, {0x4713, 0x03}, {0x4407, 0x04}, {0x460b, 0x35}, {0x460c, 0x22}, {0x4837, 0x22},
    {0x3824, 0x02}, {0x5001, 0xa3}, {0x3503, 0x00},
    {0xFFFF, 0xFF}};

// Overlay: switch to RGB565 output at QVGA 320x240 (preview / change detection).
// Three values differ from the ArduCAM original, all HW-verified (2026-07):
//  0x3035=0x51 (not 0x41): sys divider 5 -> ~11MHz byte clock. 0x41/14MHz is marginal
//    for the bit-bang (occasional speckles); deep dividers (0x71+) break the sensor's
//    ANALOG array readout (light-independent garbage while pre-ISP colour bars stay
//    perfect - the bars bypass the array). 0x51 is the sweet spot.
//  0x4740=0x01 (not 0x21): PCLK polarity bit5 CLEAR - with bit5 set the sensor launches
//    data on the edge the capture loop samples on (latching mid-transition).
//  0x4300=0x6F (not 0x61): RGB565 byte sequence matching the capture/display path.
// HW-verified clean combination (Peter, 2026-07-11): HTS stretched x2 + DVP PCLK divider
// 0x04 + sysclk div 7 + byte order 0x61. Notes:
//  - the table's 0x3035 is always overridden after load with the CPU-speed ladder
//    (378MHz -> 0x51, 315MHz -> 0x71, 252MHz -> 0x81; HW-verified with the spin-only
//    HREF waits in capture() - the old timer-read waits were the 252MHz killer);
//  - 0x4300=0x61 is the TRUE RGB565 byte order. The earlier "0x6F looks right" era was an
//    off-by-one byte-pairing artefact of the old clocking: swapped order approximated the
//    colours while gradients posterised with green/magenta fringes. If colours ever look
//    wrong again, suspect byte PHASE (line-start alignment), not the order;
//  - frame time ~0.5s (HTS x2 at div 7) - fine for stills/motion detection.
static const OV5640_command OV5640_RGB_QVGA[] = {
    {0x3008, 0x02}, {0x3035, 0x71}, {0x4740, 0x01}, {0x4300, 0x61},
    {0x3808, 0x01}, {0x3809, 0x40}, {0x380a, 0x00}, {0x380b, 0xf0},
    {0x380c, 0x0e}, {0x380d, 0xd0}, // HTS 1896->3792: line time x2 so the /4 DVP clock fits
    {0x3824, 0x04},                 // DVP PCLK divider (manual mode 0x460C=0x22 from the preview table)
    {0x501f, 0x01}, {0xFFFF, 0xFF}};

// Overlay: switch to JPEG output at full QSXGA (2592x1944) - the JPEG-mode base.
static const OV5640_command OV5640_JPEG_QSXGA[] = {
    {0x3820, 0x40}, {0x3821, 0x26}, {0x3814, 0x11}, {0x3815, 0x11}, {0x3803, 0x00}, {0x3807, 0x9f}, {0x3808, 0x0a}, {0x3809, 0x20}, {0x380a, 0x07}, {0x380b, 0x98}, {0x380c, 0x0b}, {0x380d, 0x1c}, {0x380e, 0x07}, {0x380f, 0xb0}, {0x3813, 0x04}, {0x3618, 0x04}, {0x3612, 0x4b}, {0x3708, 0x64}, {0x3709, 0x12}, {0x370c, 0x00}, {0x3a02, 0x07}, {0x3a03, 0xb0}, {0x3a0e, 0x06}, {0x3a0d, 0x08}, {0x3a14, 0x07}, {0x3a15, 0xb0}, {0x4001, 0x02}, {0x4004, 0x06}, {0x3002, 0x00}, {0x3006, 0xff}, {0x3824, 0x04}, {0x5001, 0x83}, {0x3036, 0x69}, {0x3035, 0x31}, {0x4005, 0x1a}, {0xFFFF, 0xFF}};

// Overlay: enable the JPEG downscaler (full-frame input). The caller then writes the
// output size (0x3808..0x380b) for the chosen resolution - see OV5640_jpeg_sizes[].
static const OV5640_command OV5640_JPEG_scale[] = {
    {0x3800, 0x00}, {0x3801, 0x00}, {0x3802, 0x00}, {0x3803, 0x00}, {0x3804, 0x0a}, {0x3805, 0x3f}, {0x3806, 0x07}, {0x3807, 0x9f}, {0x380c, 0x0c}, {0x380d, 0x80}, {0x380e, 0x07}, {0x380f, 0xd0}, {0x5001, 0xa3}, {0x5680, 0x00}, {0x5681, 0x00}, {0x5682, 0x0a}, {0x5683, 0x20}, {0x5684, 0x00}, {0x5685, 0x00}, {0x5686, 0x07}, {0x5687, 0x98}, {0xFFFF, 0xFF}};
#endif // rp2350 (OV2640 register tables)

void OV7670_frame_control(uint8_t size, uint8_t vstart,
                          uint16_t hstart, uint8_t edge_offset,
                          uint8_t pclk_delay)
{
  uint8_t value;

  // Enable downsampling if sub-VGA, and zoom if 1:16 scale
  value = (size > OV7670_SIZE_DIV1) ? OV7670_COM3_DCWEN : 0;
  if (size == OV7670_SIZE_DIV16)
    value |= OV7670_COM3_SCALEEN;
  ov7670_set(OV7670_REG_COM3, value);

  // Enable PCLK division if sub-VGA 2,4,8,16 = 0x19,1A,1B,1C
  value = (size > OV7670_SIZE_DIV1) ? (0x18 + size) : 0;
  ov7670_set(OV7670_REG_COM14, value);

  // Horiz/vert downsample ratio, 1:8 max (H,V are always equal for now)
  value = (size <= OV7670_SIZE_DIV8) ? size : OV7670_SIZE_DIV8;
  ov7670_set(OV7670_REG_SCALING_DCWCTR, value * 0x11);

  // Pixel clock divider if sub-VGA
  value = (size > OV7670_SIZE_DIV1) ? (0xF0 + size) : 0x08;
  ov7670_set(OV7670_REG_SCALING_PCLK_DIV, value);

  // Apply 0.5 digital zoom at 1:16 size (others are downsample only)
  value = (size == OV7670_SIZE_DIV16) ? 0x40 : 0x20; // 0.5, 1.0
  // Read current SCALING_XSC and SCALING_YSC register values because
  // test pattern settings are also stored in those registers and we
  // don't want to corrupt anything there.
  uint8_t xsc = readregister(OV7670_REG_SCALING_XSC);
  uint8_t ysc = readregister(OV7670_REG_SCALING_YSC);
  xsc = (xsc & 0x80) | value; // Modify only scaling bits (not test pattern)
  ysc = (ysc & 0x80) | value;
  // Write modified result back to SCALING_XSC and SCALING_YSC
  ov7670_set(OV7670_REG_SCALING_XSC, xsc);
  ov7670_set(OV7670_REG_SCALING_YSC, ysc);

  // Window size is scattered across multiple registers.
  // Horiz/vert stops can be automatically calc'd from starts.
  uint16_t vstop = vstart + 480;
  uint16_t hstop = (hstart + 640) % 784;
  ov7670_set(OV7670_REG_HSTART, hstart >> 3);
  ov7670_set(OV7670_REG_HSTOP, hstop >> 3);
  ov7670_set(OV7670_REG_HREF,
             (edge_offset << 6) | ((hstop & 0b111) << 3) |
                 (hstart & 0b111));
  ov7670_set(OV7670_REG_VSTART, vstart >> 2);
  ov7670_set(OV7670_REG_VSTOP, vstop >> 2);
  ov7670_set(OV7670_REG_VREF,
             ((vstop & 0b11) << 2) | (vstart & 0b11));

  ov7670_set(OV7670_REG_SCALING_PCLK_DELAY, pclk_delay);
}
void OV7670_set_size(OV7670_size size)
{
  // Array of five window settings, index of each (0-4) aligns with the five
  // OV7670_size enumeration values. If enum changes, list must change!
  static struct
  {
    uint8_t vstart;
    uint8_t hstart;
    uint8_t edge_offset;
    uint8_t pclk_delay;
  } window[] = {
      // Window settings were tediously determined empirically.
      // I hope there's a formula for this, if a do-over is needed.
      {
          9,
          162,
          2,
          2}, // SIZE_DIV1  640x480 VGA
      {
          10,
          174,
          4,
          2}, // SIZE_DIV2  320x240 QVGA
      {
          11,
          186,
          2,
          2}, // SIZE_DIV4  160x120 QQVGA
      {
          12,
          210,
          0,
          2}, // SIZE_DIV8  80x60   ...
      {
          15,
          252,
          3,
          2}, // SIZE_DIV16 40x30
  };

  OV7670_frame_control(size, window[size].vstart, window[size].hstart,
                       window[size].edge_offset, window[size].pclk_delay);
}
#define ST_PCLK gpio_get(PCLKGP)
#define ST_HREF gpio_get(HREFGP)
#define ST_VSYNC gpio_get(VSYNCGP)
// capture() timeout codes - identify WHICH signal stalled so the error names the
// misconfigured register (VSYNC polarity vs HREF vs PCLK divider). The RP2040/OV7670
// variant never times out (returns 0) but shares the callers, so these live at file scope.
#define CAPTO_VSYNC_HIGH -1 // VSYNC stuck high (never ends a frame)
#define CAPTO_VSYNC_LOW -2  // VSYNC stuck low (no frame pulse at all)
#define CAPTO_HREF -3       // frame started but no HREF (no line-valid)
#define CAPTO_PCLK -4       // line active but PCLK stalled (divider misconfigured)
// Map a capture() timeout code to a specific error so the failing signal is named.
static void camera_timeout(int code)
{
  if (code == CAPTO_VSYNC_HIGH)
    error("Camera timeout - VSYNC stuck high (polarity?)");
  else if (code == CAPTO_VSYNC_LOW)
    error("Camera timeout - no VSYNC pulse (sensor not streaming?)");
  else if (code == CAPTO_HREF)
    error("Camera timeout - no HREF after frame start");
  else
    error("Camera timeout - PCLK stalled (clock divider?)");
}
// Restore interrupts after a capture and compensate the millisecond/second timers for
// the time spent with interrupts off (the timer tick ISR missed 0.2-0.5s per capture) -
// the same accounting enable_interrupts_pico() does, without its PSRAM/QMI machinery
// (rewriting live QMI registers after every capture corrupted XIP fetches on
// PSRAM-enabled builds -> UNDEFINSTR hard faults in unrelated flash code).
static void camera_restore_irqs(uint32_t irqs)
{
  restore_interrupts(irqs);
  SecondsTimer += (time_us_64() / 1000 - mSecTimer);
  mSecTimer = time_us_64() / 1000;
}
#ifndef rp2350
// Returns 0 on success (the RP2040/OV7670 path is proven and untimed; the RP2350 variant
// adds timeout protection because a misconfigured OV2640/OV5640 can stop VSYNC/PCLK dead).
int __not_in_flash_func(capture)(char *buff)
{
  char *k = buff;
  while (ST_VSYNC)
  {
  } /* wait for the old frame to end */
  while (!ST_VSYNC)
  {
  } /* wait for a new frame to start */
  // At this point VSync has gone high and the frame is about to start
  while (!ST_HREF)
  {
  } // wait for the first line to start
  while (!ST_PCLK)
  {
  } // wait for clock to go high /
  while (ST_PCLK)
  {
  } // wait for clock to go back low /
  for (int i = 0; i < 160; i++)
  {
    while (!ST_PCLK)
    {
    } // wait for clock to go high /
    *k++ = gpio_get_all() >> PinDef[D0].GPno;
    while (ST_PCLK)
    {
    } // wait for clock to go back low /

    // second byte/
    while (!ST_PCLK)
    {
    } // wait for clock to go high /
    *k++ = gpio_get_all() >> PinDef[D0].GPno;
    while (ST_PCLK)
    {
    } // wait for clock to go back low /
  }
  while (ST_HREF)
  {
  } // wait for the first line to end*/
  k = buff;
  for (int j = 0; j < 119; j++)
  {
    while (!ST_HREF)
    {
    } // wait for the first line to end
    for (int i = 0; i < 160; i++)
    {
      while (!ST_PCLK)
      {
      } // wait for clock to go high /
      *k++ = gpio_get_all() >> PinDef[D0].GPno;
      while (ST_PCLK)
      {
      } // wait for clock to go back low /

      // second byte/
      while (!ST_PCLK)
      {
      } // wait for clock to go high /
      *k++ = gpio_get_all() >> PinDef[D0].GPno;
      while (ST_PCLK)
      {
      } // wait for clock to go back low /
    }
    while (ST_HREF)
    {
    } // wait for the first line to end
  }
  return 0;
}
#else
// Frame/line sync waits are timeout-guarded with the timer deadline; a misconfigured
// sensor returns a CAPTO_* code naming the stalled signal instead of hanging with
// interrupts disabled.
#define CAPWAIT(cond, code)                     \
  while (cond)                                  \
  {                                             \
    if ((int32_t)(time_us_32() - deadline) > 0) \
      return code;                              \
  }
// Spin-only wait for the LINE-level (HREF) syncs: CAPWAIT's per-poll time_us_32() is an
// APB timer read, slow enough at lower CPU speeds that line-start detection arrives too
// late and the fixed-count line capture starts mid-byte (preview broken at 252MHz while
// the JPEG loop - which has no line-start dependency - works there). A bounded spin
// count keeps the no-hang guarantee without any timer access in the hot poll.
#define CAPSPIN(cond, code)   \
  {                           \
    uint32_t s_ = 40000000;   \
    while (cond)              \
      if (!--s_)              \
        return code;          \
  }
// FAST bit-banged line capture, its own function so the compiler register-allocates the
// hot loop cleanly (inside capture()'s big frame the data pointer was spilled to the
// stack and reloaded EVERY byte). Design, from the disassembly cycle budget at 378MHz:
//  - each pin's SIO bank is resolved by the caller; polls/reads are direct 32-bit
//    register accesses (the SDK helpers re-select banks / read both banks per call);
//  - the sample is taken IMMEDIATELY on the rising edge (2 cycles after the poll sees
//    it), and the shift + store are DEFERRED into the idle PCLK-low half-period, so the
//    critical sampling latency is poll-granularity (~8 cycles) + 2, well inside the
//    36ns data-valid window at the OV5640's canonical 14MHz byte clock (the old loop
//    sampled up to ~13 cycles after the edge = ~2ns margin -> speckles);
//  - deferring the shift also removes any need for a shift-free special case;
//  - 8x unrolled (nbytes is always a multiple of 8) so the loop counter costs 1/8th
//    per byte, also paid in the idle half;
//  - the PCLK waits use a bounded spin count: cheap, and still can't hang.
// Returns 0 on success, -1 if PCLK stalls. Force-inlined into capture() (which is a RAM
// function, so the inlined body executes from RAM): no per-line call overhead, and the
// register allocation stays clean because the hot loop is small and self-contained.
static inline __attribute__((always_inline)) int capture_line(const volatile uint32_t *pclk_reg, uint32_t pclk_msk,
                                                              const volatile uint32_t *data_reg, int dshift,
                                                              char *k, int nbytes)
{
  uint32_t g = 40000000; // bounded spin for the PCLK waits - can't hang
  uint32_t d;
// Sample deterministically just after the observed rising edge; shift+store deferred to
// the idle low half. (A "track the bus and keep the last pre-fall value" variant was
// tried and is WRONG: reading data before checking PCLK races the falling edge, so the
// kept value can be read mid-transition - corruption at any clock rate.) Which physical
// clock phase this samples depends on the sensor's PCLK polarity (OV5640 0x4740 bit5):
// if data is launched on the same edge we sample on, flip that bit rather than the loop.
#define CAPBYTE                           \
  while (!(*pclk_reg & pclk_msk))         \
    if (!--g)                             \
      return -1;                          \
  d = *data_reg; /* sample at the edge */ \
  while (*pclk_reg & pclk_msk)            \
    if (!--g)                             \
      return -1;                          \
  *k++ = (char)(d >> dshift); /* shift+store in the idle low half */
  for (nbytes >>= 3; nbytes; nbytes--)
  {
    CAPBYTE CAPBYTE CAPBYTE CAPBYTE
    CAPBYTE CAPBYTE CAPBYTE CAPBYTE
  }
#undef CAPBYTE
  return 0;
}
int __not_in_flash_func(capture)(char *buff)
{
  const int width = CameraWidth;   // 160 (QQVGA) or 320 (QVGA)
  const int height = CameraHeight; // 120 (QQVGA) or 240 (QVGA)
  const volatile uint32_t *pclk_reg = (PCLKGP < 32) ? &sio_hw->gpio_in : &sio_hw->gpio_hi_in;
  uint32_t pclk_msk = 1u << (PCLKGP & 31);
  const volatile uint32_t *href_reg = (HREFGP < 32) ? &sio_hw->gpio_in : &sio_hw->gpio_hi_in;
  uint32_t href_msk = 1u << (HREFGP & 31);
  const volatile uint32_t *vs_reg = (VSYNCGP < 32) ? &sio_hw->gpio_in : &sio_hw->gpio_hi_in;
  uint32_t vs_msk = 1u << (VSYNCGP & 31);
  int d0 = PinDef[D0].GPno; // 8 consecutive data GPIOs, all in one bank (checked at OPEN)
  const volatile uint32_t *data_reg = (d0 < 32) ? &sio_hw->gpio_in : &sio_hw->gpio_hi_in;
  const int dshift = d0 & 31;
  char *k = buff;
  uint32_t deadline = time_us_32() + 8000000;
  CAPWAIT((*vs_reg & vs_msk), CAPTO_VSYNC_HIGH) /* wait for the old frame to end */
  CAPWAIT(!(*vs_reg & vs_msk), CAPTO_VSYNC_LOW) /* wait for a new frame to start */
  CAPSPIN(!(*href_reg & href_msk), CAPTO_HREF)  // wait for the first line to start
  for (int j = 0; j < height; j++)
  {
    if (capture_line(pclk_reg, pclk_msk, data_reg, dshift, k, width * 2))
      return CAPTO_PCLK;
    if (j) // line 0 is captured then overwritten: the sync-settling discard, as before
      k += width * 2;
    CAPSPIN((*href_reg & href_msk), CAPTO_HREF) // wait for the line to end
    if (j < height - 1)
      CAPSPIN(!(*href_reg & href_msk), CAPTO_HREF) // wait for the next line to start
  }
  return 0;
}
#endif
#ifdef rp2350 // OV2640 JPEG capture - RP2350 only
// Capture the OV2640's variable-length JPEG byte stream off the DVP bus, bit-banged
// like capture(): sync to a frame, then read bytes while HREF is active. Stops at the
// JPEG EOI marker (FF D9), when the frame ends, or at maxlen. Returns the byte count;
// the caller trims to SOI..EOI.
int __not_in_flash_func(capture_jpeg)(uint8_t *buff, int maxlen)
{
  // Direct SIO-register polling exactly like capture() - see the comment there. JPEG runs
  // at the sensor's canonical (fast) clocks and is byte-fragile, so the loop must be tight.
  // A stalled signal returns what was read so far; the caller's SOI/EOI trim then fails
  // cleanly with "No JPEG frame captured".
  const volatile uint32_t *pclk_reg = (PCLKGP < 32) ? &sio_hw->gpio_in : &sio_hw->gpio_hi_in;
  const uint32_t pclk_msk = 1u << (PCLKGP & 31);
  const volatile uint32_t *href_reg = (HREFGP < 32) ? &sio_hw->gpio_in : &sio_hw->gpio_hi_in;
  const uint32_t href_msk = 1u << (HREFGP & 31);
  const volatile uint32_t *vs_reg = (VSYNCGP < 32) ? &sio_hw->gpio_in : &sio_hw->gpio_hi_in;
  const uint32_t vs_msk = 1u << (VSYNCGP & 31);
  const int d0 = PinDef[D0].GPno;
  const volatile uint32_t *data_reg = (d0 < 32) ? &sio_hw->gpio_in : &sio_hw->gpio_hi_in;
  const int dshift = d0 & 31;
  int n = 0;
  uint8_t b, prev = 0;
  uint32_t deadline = time_us_32() + 8000000;
  CAPWAIT((*vs_reg & vs_msk), 0)  // wait for the current frame to finish (0 = no data)
  CAPWAIT(!(*vs_reg & vs_msk), 0) // wait for the next frame to start
  // PCLK free-runs through the horizontal blanking (ArduCAM's FIFO gates writes with
  // HREF in HARDWARE; software must do the equivalent). Gating the loop on HREF between
  // bytes races every burst boundary: a blanking edge gets captured as a junk byte, or a
  // real first byte is missed - each one shows as a shifted band in the decoded image
  // (the decoder resyncs at restart markers), independent of clock speed. Instead, take
  // EVERY PCLK edge and classify each byte by an HREF snapshot read AT the sampling
  // instant: HREF high = data (keep), HREF low = blanking junk (discard; also the spot
  // to notice frame-end).
  uint32_t g = 40000000; // bounded spin - can't hang even if PCLK is gated off
  while (n < maxlen)
  {
    uint32_t d, h;
    while (!(*pclk_reg & pclk_msk)) // wait for any PCLK rising edge (data or blanking)
      if (!--g)
        return n; // PCLK stopped (gated + frame over): return what we have
    d = *data_reg;  // sample the bus
    h = *href_reg;  // snapshot HREF at the sample - classifies this edge
    while (*pclk_reg & pclk_msk) // wait for PCLK low
      if (!--g)
        return n;
    if (h & href_msk)
    { // data byte (idle low half: shift + store + EOI check)
      b = (uint8_t)(d >> dshift);
      buff[n++] = b;
      if (b == 0xD9 && prev == 0xFF)
        return n; // JPEG end-of-image marker (register-cached compare - no buffer reads)
      prev = b;
    }
    else
    { // blanking edge: nothing stored; cheap spot for the frame-end/deadline checks
      if (!(*vs_reg & vs_msk))
        return n; // frame ended
      if ((int32_t)(time_us_32() - deadline) > 0)
        return n;
    }
  }
  return n;
}
#endif                 // rp2350 (OV2640 JPEG capture)
void saturation(int s) //-2 to 2
{
  // color matrix values
  ov7670_set(0x4f, 0x80 + 0x20 * s);
  ov7670_set(0x50, 0x80 + 0x20 * s);
  ov7670_set(0x51, 0x00);
  ov7670_set(0x52, 0x22 + (0x11 * s) / 2);
  ov7670_set(0x53, 0x5e + (0x2f * s) / 2);
  ov7670_set(0x54, 0x80 + 0x20 * s);
  ov7670_set(0x58, 0x9e); // matrix signs
}

/*  @endcond */
void MIPS16 cmd_camera(void)
{
  union colourmap
  {
    char rgbbytes[4];
    unsigned int rgb;
  } c;
  unsigned char *tp = NULL;
  if ((tp = checkstring(cmdline, (unsigned char *)"OPEN")))
  {
    int pin1, pin2, pin3, pin4, pin5, pin6;
    // Optional leading camera-type keyword: CAMERA OPEN [OV7670|OV2640,] pins...
    // If omitted, default to OV7670 for backward compatibility.
    unsigned char *ct;
    int gotkw = 0;
    CameraType = CAM_OV7670;
    camera_address = ov7670_address;
    if ((ct = checkstring(tp, (unsigned char *)"OV2640")))
    {
      CameraType = CAM_OV2640;
      camera_address = ov2640_address;
      tp = ct;
      gotkw = 1;
    }
    else if ((ct = checkstring(tp, (unsigned char *)"OV5640")))
    {
      CameraType = CAM_OV5640;
      camera_address = ov5640_address;
      tp = ct;
      gotkw = 1;
    }
    else if ((ct = checkstring(tp, (unsigned char *)"OV7670")))
    {
      tp = ct;
      gotkw = 1;
    }
    if (gotkw) // step past the comma separating the keyword from the first pin
    {
      while (*tp == ' ')
        tp++;
      if (*tp == ',')
        tp++;
    }
    getcsargs(&tp, 13);
    if (!(argc == 11 || argc == 13))
      SyntaxError();
    ;
    // Optional trailing resolution keyword (QQVGA default, QVGA = 320x240, RP2350 only)
    CameraWidth = 160;
    CameraHeight = 120;
    if (CameraType == CAM_OV2640 || CameraType == CAM_OV5640)
    {
      // The OV2640/OV5640 preview is fixed QVGA RGB565 (any trailing keyword is ignored).
#ifndef rp2350
      error("The OV2640 and OV5640 are only supported on RP2350");
#endif
      CameraWidth = 320;
      CameraHeight = 240;
    }
    else if (argc == 13)
    {
      if (checkstring(argv[12], (unsigned char *)"QVGA"))
      {
#ifndef rp2350
        error("QVGA (320x240) is only supported on RP2350");
#endif
        CameraWidth = 320;
        CameraHeight = 240;
      }
      else if (!checkstring(argv[12], (unsigned char *)"QQVGA"))
        error("Invalid resolution");
    }
#if defined(HDMI) && !defined(HDMICUTDOWN)
    // On HDMI the camera renders straight into the mode-4 320x240 RGB555 framebuffer
    if (DISPLAY_TYPE != SCREENMODE4)
      error("CAMERA requires MODE 4 (320x240 RGB555)");
    // MODE 4 is only 320x240 at 640x480; at 720x400 it is 360x200 which a QVGA
    // (320x240) capture cannot fit, so block that combination here.
    if (CameraWidth == 320 && Option.Resolution == R720x400)
      error("QVGA not available at 720x400 - use 640x480 resolution");
#endif
    // On non-HDMI builds OPEN is NOT tied to a particular display type: CAMERA CAPTURE JPEG
    // writes to a file and CAMERA CHANGE (motion) needs no display, so OPEN works with any
    // (or no) panel. The display capability is checked in the simple CAPTURE command below
    // (the only sub-command that draws to the panel).
    if (!(I2C0locked || I2C1locked))
      StandardError(44);
    if (XCLK)
      error("Camera already open");
    // pin1: XCLK (master clock out) for the OV7670; for the self-clocked OV2640 this
    // is the PWDN pin instead (no master clock needed).
    pin1 = getpinarg(argv[0]);
    if (ExtCurrentConfig[pin1] != EXT_NOT_CONFIG)
      StandardErrorParam2(27, pin1, pin1);
    if (CameraType == CAM_OV7670) // XCLK uses a PWM slice - check for conflicts
    {
      int slice = getslice(pin1);
      if ((PinDef[Option.DISPLAY_BL].slice & 0x7f) == slice)
        error("Channel in use for backlight");
      if ((PinDef[pin1].slice & 0x7f) == Option.AUDIO_SLICE)
        error("Channel in use for Audio");
    }

    // PCLK pin
    pin2 = getpinarg(argv[2]);
    if (ExtCurrentConfig[pin2] != EXT_NOT_CONFIG)
      StandardErrorParam2(27, pin2, pin2);

    // HREF pin
    pin3 = getpinarg(argv[4]);
    if (ExtCurrentConfig[pin3] != EXT_NOT_CONFIG)
      StandardErrorParam2(27, pin3, pin3);

    // VSYNC pin
    pin4 = getpinarg(argv[6]);
    if (ExtCurrentConfig[pin4] != EXT_NOT_CONFIG)
      StandardErrorParam2(27, pin4, pin4);

    // RESET pin
    pin5 = getpinarg(argv[8]);
    if (ExtCurrentConfig[pin5] != EXT_NOT_CONFIG)
      StandardErrorParam2(27, pin5, pin5);

    // D0-D7 pins
    pin6 = getpinarg(argv[10]);
    int startdata = PinDef[pin6].GPno;
    for (int i = startdata; i < startdata + 8; i++)
    {
      if (IsInvalidPin(PINMAP[i]))
        StandardError(9);
      if (ExtCurrentConfig[PINMAP[i]] != EXT_NOT_CONFIG)
        StandardErrorParam2(27, PINMAP[i], PINMAP[i]);
    }
    XCLK = pin1; // pin1 = XCLK (OV7670) or PWDN (OV2640); also the "camera open" flag / pin to free
    PCLK = pin2;
    HREF = pin3;
    VSYNC = pin4;
    RESET = pin5;
    D0 = pin6;
#ifdef rp2350
    // capture()/capture_jpeg() read all 8 data pins in ONE direct SIO register access,
    // so D0..D7 must not straddle the GPIO0-31 / GPIO32+ bank boundary.
    if ((PinDef[D0].GPno & 31) > 24)
      error("Camera data pins D0..D7 must not cross the GPIO 32 boundary");
#endif
    if (CameraType == CAM_OV7670)
    {
      setpwm(pin1, &CameraChannel, &CameraSlice, 12000000.0, 50.0); // 12MHz master clock
      ExtCfg(XCLK, EXT_COM_RESERVED, 0);
    }
    else
    {
      // OV2640 is self-clocked: pin1 is PWDN - drive it LOW to power the sensor up.
      ExtCfg(pin1, EXT_DIG_OUT, 0);
      ExtCfg(pin1, EXT_COM_RESERVED, 0);
    }
    ExtCfg(PCLK, EXT_DIG_IN, 0);
    ExtCfg(PCLK, EXT_COM_RESERVED, 0);
    ExtCfg(HREF, EXT_DIG_IN, 0);
    ExtCfg(HREF, EXT_COM_RESERVED, 0);
    ExtCfg(VSYNC, EXT_DIG_IN, 0);
    ExtCfg(VSYNC, EXT_COM_RESERVED, 0);
    ExtCfg(RESET, EXT_DIG_OUT, 1);
    ExtCfg(RESET, EXT_COM_RESERVED, 0);
    for (int i = startdata; i < startdata + 8; i++)
    {
      ExtCfg(PINMAP[i], EXT_DIG_IN, 0);
      ExtCfg(PINMAP[i], EXT_COM_RESERVED, 0);
    }
    PCLKGP = PinDef[PCLK].GPno;
    VSYNCGP = PinDef[VSYNC].GPno;
    HREFGP = PinDef[HREF].GPno;
    uSec(1000);
    PinSetBit(pin5, LATCLR);
    uSec(1000);
    PinSetBit(pin5, LATSET);
    uSec(1000);
#ifdef rp2350 // OV2640 init path - RP2350 only
    if (CameraType == CAM_OV2640)
    {
      // OV2640: bank-switch reset, confirm the sensor, then load RGB565 QVGA (no verify).
      sccb_write(0xFF, 0x01); // sensor bank
      sccb_write(0x12, 0x80); // COM7 soft reset
      uSec(50000);
      sccb_write(0xFF, 0x01);         // sensor bank (reset returns to bank 0)
      if (readregister(0x0A) != 0x26) // sensor-bank PIDH = 0x26 for OV2640
        error("Camera not found");
      load_camera_regs(OV2640_QVGA, 0); // RGB565 QVGA init (table driven, no read-back)
    }
    else if (CameraType == CAM_OV5640)
    {
      // The preview divider (0x3035) is chosen per CPU speed below; JPEG capture has its
      // own clocking and works at all speeds, so OPEN is not gated on CPU speed.
      uint32_t cpukhz = LiveCPUSpeed ? LiveCPUSpeed : Option.CPU_Speed;
      // OV5640: software reset, confirm chip id (0x300A/0x300B = 0x5640), then load the
      // base init + RGB565 QVGA preview overlay. 16-bit register addresses (sccb_write16).
      sccb_write16(0x3103, 0x11); // system clock from pad during reset
      sccb_write16(0x3008, 0x82); // software reset
      uSec(20000);
      if (readregister16(0x300A) != 0x56 || readregister16(0x300B) != 0x40)
        error("Camera not found");
      load_camera_regs16(OV5640_init);
      load_camera_regs16(OV5640_VGA_PREVIEW); // scaling/binning/timing - REQUIRED (see table)
      load_camera_regs16(OV5640_RGB_QVGA);
      // Preview divider follows the CPU speed (HW-verified ladder with the spin-only HREF
      // waits): 378MHz -> 0x51, 315MHz -> 0x71, 252MHz -> 0x81.
      sccb_write16(0x3035, cpukhz >= 378000 ? 0x51 : (cpukhz >= 315000 ? 0x71 : 0x81));
      // Run the canonical ArduCAM config UNMODIFIED - the OV2640 streams its canonical
      // config through the same pins/bit-bang, and at RP2350 speeds the poll loop keeps up
      // with the sensor's normal QVGA pixel rate (ArduCAM needs a FIFO only because its
      // host MCUs are slow). Do NOT re-add clock overrides: lowering the PLL multiplier
      // (0x3036) destabilises the chip and corrupts SCCB; large DVP divider values
      // (0x3824 >= 0x10) stall the whole DVP timing generator (VSYNC dies).
      // Verify the register interface is still solid after the full configuration - this
      // catches a mis-configured/half-configured camera instead of a bad image.
      if (readregister16(0x300A) != 0x56)
        error("Camera configuration failed");
    }
    else
#endif
    {
      if (readregister(REG_PID) != 118)
        error("Camera not found");
      load_camera_regs(OV7670_init, 1); // OV7670 RGB565 init (table driven)
      saturation(2);                    // boost colour-matrix gains - OV7670 RGB565 is otherwise washed out
#ifdef rp2350                           // QVGA (320x240) is RP2350 only; the RP2040 is always QQVGA (DIV4)
      if (CameraWidth == 320)
      {
        // QVGA's PCLK would otherwise run at 2x the QQVGA rate, which the bit-banged
        // capture loop can't follow without a large CPU overclock (~396MHz). Halving
        // the sensor master clock (CLKRC prescaler /2) brings QVGA's PCLK down to the
        // QQVGA rate so the same capture loop keeps up at normal CPU speeds. CLKRC
        // scales the whole pixel chain, so DCW decimation stays matched to PCLK (unlike
        // forcing SCALING_PCLK_DIV 0x73, which would desync and corrupt the image).
        // Trade-off: lower frame rate, fine for still capture. XCLK stays 12MHz (in spec).
        ov7670_set(REG_CLKRC, 0x01);
        OV7670_set_size(OV7670_SIZE_DIV2);
      }
      else
#endif
        OV7670_set_size(OV7670_SIZE_DIV4);
      ov7670_set(REG_COM10, 0x02); // 0x02   VSYNC negative (http://nasulica.homelinux.org/?p=959)
    }
    // check the input signals
    uint64_t us = time_us_64() + 1000000;
    while (!ST_PCLK && time_us_64() < us)
    {
    } /* wait for clock to go high */
    while (ST_PCLK && time_us_64() < us)
    {
    } /* wait for clock to go back low */
    if (time_us_64() > us)
      error("Timeout on camera PCLK signal");
    while (ST_HREF && time_us_64() < us)
    {
    } /* wait for a line to end */
    while (!ST_HREF && time_us_64() < us)
    {
    } /* wait for a line to end */
    if (time_us_64() > us)
      error("Timeout on camera HREF signal");
    while (ST_VSYNC && time_us_64() < us)
    {
    } /* wait for the old frame to end */
    while (!ST_VSYNC && time_us_64() < us)
    {
    } /* wait for a new frame to start */
    if (time_us_64() > us)
      error("Timeout on camera VSYNC signal");

    //			OV7670_test_pattern(OV7670_TEST_PATTERN_COLOR_BAR);
  }
  else if ((tp = checkstring(cmdline, (unsigned char *)"TEST")))
  {
    if (CameraType != CAM_OV7670)
      error("TEST not supported on this camera");
    getcsargs(&tp, 1);
    OV7670_test_pattern(getint(argv[0], 0, 3));
  }
  else if ((tp = checkstring(cmdline, (unsigned char *)"REGISTER")))
  {
    getcsargs(&tp, 3);
    if (!XCLK)
      error("Camera not open");
    int a, b, c;
#ifdef rp2350
    if (CameraType == CAM_OV5640)
    {
      a = getint(argv[0], 0, 0xFFFF); // OV5640: 16-bit register address
      b = getint(argv[2], 0, 255);
      c = readregister16(a);
      sccb_write16(a, b);
    }
    else
#endif
    {
      a = getint(argv[0], 0, 255);
      b = getint(argv[2], 0, 255);
      c = readregister(a);
      if (CameraType == CAM_OV7670)
        ov7670_set(a, b); // read-back verified
#ifdef rp2350
      else
        sccb_write(a, b); // OV2640 regs may not read back; set the bank with REGISTER &HFF,n first
#endif
    }
    MMPrintString("Register &H");
    PIntH(a);
    MMPrintString(" was &H");
    PIntH(c);
    MMPrintString(" now &H");
    PIntH(b);
    PRet();
  }
  else if ((tp = checkstring(cmdline, (unsigned char *)"CHANGE")))
  {
    int size = 0;
    unsigned char *cp = NULL;
    int totaldifference = 0, difference;
    if (!XCLK)
      error("Camera not open");
    getcsargs(&tp, 9);
    if (!(argc == 3 || argc == 5 || argc == 9))
      SyntaxError();
    ;
    int xs = 0, ys = 0;
    if (!XCLK)
      error("Camera not open");
    int scale = 1;
    int64_t *aint;
    size = parseintegerarray(argv[0], &aint, 1, 1, NULL, true, NULL);
    cp = (unsigned char *)aint;
    // get the two variables
    MMFLOAT *outdiff = findvar(argv[2], V_FIND);
    if (!(VREC(g_VarIndex)->type & T_NBR))
      StandardError(6);
    if (size < CameraWidth * CameraHeight / 8)
      error("Array too small");
    int picout = 0;
    if (argc >= 5)
    {
      scale = getint(argv[4], 1, HRes / CameraWidth);
      picout = 1;
      if (argc == 9)
      {
        xs = getint(argv[6], 0, HRes - 1);
        ys = getint(argv[8], 0, VRes - 1);
      }
    }
    // OV7670: switch to YUV so the first byte per pixel is luma. OV2640 stays in its
    // RGB565 preview mode (no per-call mode switch - keeps the change-detection loop
    // fast); its high RGB565 byte is a fine brightness proxy for motion detection.
    if (CameraType == CAM_OV7670)
      for (int i = 0; OV7670_yuv[i].reg <= OV7670_REG_LAST; i++)
        ov7670_set(OV7670_yuv[i].reg, OV7670_yuv[i].value);
#if defined(HDMI) && !defined(HDMICUTDOWN)
    // A full QVGA capture is too big for a fast temp buffer (GetTempMainMemory returns
    // slow PSRAM for a 150KB request, which garbles the bit-banged capture), so capture
    // it straight into the framebuffer (fast SRAM); it fits 1:1 at 640x480 with scale 1,
    // so the optional difference display can't overwrite the capture. QQVGA is small
    // enough for a fast temp buffer, which also keeps a scaled difference image from
    // overwriting the capture (separate buffer).
    char *buff = (CameraWidth == HRes && CameraHeight <= VRes)
                     ? (char *)WriteBuf
                     : GetTempMainMemory(CameraWidth * CameraHeight * 2);
#else
    char *buff = GetTempMainMemory(CameraWidth * CameraHeight * 2);
#endif
    char *k = buff;
    c.rgb = 0;
    uint32_t cirqs = save_and_disable_interrupts();
    int cres = capture(buff);
    camera_restore_irqs(cirqs);
    if (cres)
      camera_timeout(cres);
    char *linebuff = NULL;
    if (scale)
      linebuff = GetTempMainMemory(CameraWidth * 3 * scale);
    for (int y = ys; y < CameraHeight * scale + ys; y += scale)
    {
      int kk = 0;
      for (int x = 0; x < CameraWidth; x++)
      {
        c.rgbbytes[1] = *k++;
        c.rgbbytes[0] = *k++;
        if (c.rgbbytes[1] > *cp)
          difference = (c.rgbbytes[1] - *cp);
        else
          difference = (*cp - c.rgbbytes[1]);
        totaldifference += difference;
        *cp++ = c.rgbbytes[1];
        if (picout)
        {
          for (int r = 0; r < scale; r++)
          {
            linebuff[kk++] = difference;
            linebuff[kk++] = difference;
            linebuff[kk++] = difference;
          }
        }
      }
      if (picout)
      {
        for (int r = 0; r < scale; r++)
        {
          if (y + r < VRes)
          {
            int w = CameraWidth * scale;
            if (w > HRes - xs)
              w = HRes - xs;
            DrawBuffer(xs, y + r, xs + w - 1, y + r, (unsigned char *)linebuff);
          }
        }
      }
    }
    *outdiff = (MMFLOAT)totaldifference / ((MMFLOAT)CameraWidth * CameraHeight * 255.0) * 100.0;
  }
#ifdef rp2350 // CAMERA CAPTURE JPEG (OV2640 hardware JPEG to file) - RP2350 only
  else if ((tp = checkstring(cmdline, (unsigned char *)"CAPTURE JPEG")))
  {
    // Capture a 640x480 JPEG using the OV2640's hardware JPEG engine and save it to a file.
    if (!XCLK)
      error("Camera not open");
    if (CameraType != CAM_OV2640 && CameraType != CAM_OV5640)
      error("JPEG capture requires the OV2640 or OV5640");
    getcsargs(&tp, 5);
    if (!(argc == 1 || argc == 3 || argc == 5))
      error("Filename [, resolution [, quality]] expected");
    // Optional 2nd arg: resolution keyword. jpegmax sizes the non-HDMI capture buffer;
    // qsbase is the best-quality QS that reliably fits at that resolution (bigger frames
    // need a higher QS to stay within the buffer). Either way the frame is capped at the
    // buffer - one that overflows fails cleanly with "No JPEG frame captured".
    const OV7670_command *framesize = OV2640_640x480_JPEG; // OV2640 framesize table
    int jpegmax = 64 * 1024;                               // VGA default
    int qsbase = 2;
    int ov5640_w = 640, ov5640_h = 480; // OV5640 JPEG output size (-> 0x3808..0x380b)
    if (CameraType == CAM_OV2640)
    {
      if (argc >= 3) // resolution is argv[2] whether or not a quality arg (argv[4]) follows
      {
        if (checkstring(argv[2], (unsigned char *)"VGA"))
        {
          framesize = OV2640_640x480_JPEG;
          jpegmax = 64 * 1024;
          qsbase = 2;
        }
        else if (checkstring(argv[2], (unsigned char *)"SVGA"))
        {
          framesize = OV2640_800x600_JPEG;
          jpegmax = 96 * 1024;
          qsbase = 2;
        }
        else if (checkstring(argv[2], (unsigned char *)"XGA"))
        {
          framesize = OV2640_1024x768_JPEG;
          jpegmax = 128 * 1024;
          qsbase = 4;
        }
        else if (checkstring(argv[2], (unsigned char *)"SXGA"))
        {
          framesize = OV2640_1280x1024_JPEG;
          jpegmax = 160 * 1024;
          qsbase = 5;
        }
        else if (checkstring(argv[2], (unsigned char *)"UXGA"))
        {
          framesize = OV2640_1600x1200_JPEG;
          jpegmax = 200 * 1024;
          qsbase = 8;
        }
        else
          error("Resolution must be VGA, SVGA, XGA, SXGA or UXGA");
      }
    }
    else // OV5640: the output size drives the JPEG downscaler; qsbase is the 0x4407 QS base.
    {
      jpegmax = 64 * 1024;
      qsbase = 4;
      if (argc >= 3)
      {
        if (checkstring(argv[2], (unsigned char *)"VGA"))
        {
          ov5640_w = 640;
          ov5640_h = 480;
          jpegmax = 64 * 1024;
          qsbase = 4;
        }
        else if (checkstring(argv[2], (unsigned char *)"XGA"))
        {
          ov5640_w = 1024;
          ov5640_h = 768;
          jpegmax = 96 * 1024;
          qsbase = 6;
        }
        else if (checkstring(argv[2], (unsigned char *)"SXGA"))
        {
          ov5640_w = 1280;
          ov5640_h = 960;
          jpegmax = 128 * 1024;
          qsbase = 8;
        }
        else if (checkstring(argv[2], (unsigned char *)"UXGA"))
        {
          ov5640_w = 1600;
          ov5640_h = 1200;
          jpegmax = 150 * 1024;
          qsbase = 10;
        }
        else if (checkstring(argv[2], (unsigned char *)"QXGA"))
        {
          ov5640_w = 2048;
          ov5640_h = 1536;
          jpegmax = 150 * 1024;
          qsbase = 14;
        }
        else if (checkstring(argv[2], (unsigned char *)"5MP"))
        {
          ov5640_w = 2592;
          ov5640_h = 1944;
          jpegmax = 150 * 1024;
          qsbase = 30; // 20 overflowed the buffer at HIGH (5MP needs heavy compression to fit 150K)
        }
        else
          error("Resolution must be VGA, XGA, SXGA, UXGA, QXGA or 5MP");
      }
    }
    // Optional 3rd arg: quality HIGH/MEDIUM/LOW (default MEDIUM). The QS register (DSP 0x44)
    // is a quantization scale: LOWER = higher quality / bigger file. HIGH uses the per-
    // resolution qsbase (best that fits); MEDIUM/LOW raise QS (x2 / x4) for smaller files.
    int qsmult = 2; // MEDIUM
    if (argc == 5)
    {
      if (checkstring(argv[4], (unsigned char *)"HIGH"))
        qsmult = 1;
      else if (checkstring(argv[4], (unsigned char *)"MEDIUM"))
        qsmult = 2;
      else if (checkstring(argv[4], (unsigned char *)"LOW"))
        qsmult = 4;
      else
        error("Quality must be HIGH, MEDIUM or LOW");
    }
    int quality = qsbase * qsmult; // QS value: OV2640 -> DSP reg 0x44, OV5640 -> reg 0x4407
    if (CameraType == CAM_OV2640 && quality < 2)
      quality = 2; // QS=1 makes the OV2640 emit a valid but blank JPEG - never go below 2
    if (CameraType == CAM_OV5640)
    {
      if (quality < 1)
        quality = 1;
      // The register is a 6-bit field but the encoder stops producing frames well below
      // its numeric max: QS 56+ emits nothing (QXGA/5MP at LOW failed), QS 40 (UXGA LOW)
      // is the highest HW-verified working value - cap there.
      if (quality > 40)
        quality = 40;
    }
    unsigned char *fname = getFstring(argv[0]);
    AppendDefaultExtension((char *)fname, ".jpg");
    // Open the output file FIRST - a bad path/unmountable drive then fails cleanly,
    // before the disruptive mode switch + capture.
    if (!InitSDCard())
      return;
    int fnbr = FindFreeFileNbr();
    if (!BasicFileOpen((char *)fname, fnbr, FA_WRITE | FA_CREATE_ALWAYS))
      return;
    // The bit-bang needs FAST internal SRAM - PSRAM is too slow and drops bytes, corrupting
    // the JPEG. On HDMI mode 4 the framebuffer (WriteBuf) is the fast scratch (capturing
    // trashes the screen; the next preview CAMERA CAPTURE restores it). Otherwise
    // GetSystemMemory best-efforts internal RAM and we reject a PSRAM result.
    int maxlen;
    uint8_t *buff;
    int allocated = 0;
#if defined(HDMI) && !defined(HDMICUTDOWN)
    if (DISPLAY_TYPE == SCREENMODE4)
    {
      buff = (uint8_t *)WriteBuf;
      maxlen = ScreenSize;
    }
    else
#endif
    {
      maxlen = jpegmax;
      buff = (uint8_t *)GetSystemMemory(maxlen);
      allocated = 1;
#ifdef rp2350
      if (PSRAMsize && (uint8_t *)buff >= (uint8_t *)PSRAMbase &&
          (uint8_t *)buff < (uint8_t *)PSRAMbase + PSRAMsize)
      {
        FreeMemory(buff);
        FileClose(fnbr);
        error("Not enough fast RAM for JPEG capture");
      }
#endif
    }
    int n;
    if (CameraType == CAM_OV2640)
    {
      // Snapshot the running preview's converged auto-exposure/gain (sensor bank) before the
      // mode switch, so we can freeze it for the JPEG. The resolution change resets the AEC,
      // which otherwise needs many frames to re-converge - a still taken immediately after a
      // motion trigger would be badly over/under exposed.
      sccb_write(0xff, 0x01);           // sensor bank
      int ae_gain = readregister(0x00); // AGC gain[7:0]
      int ae_aec = readregister(0x10);  // AEC[9:2]
      int ae_r45 = readregister(0x45);  // AEC[15:10] + AGC[9:8]
      // Switch the OV2640 to JPEG mode at the chosen resolution.
      load_camera_regs(OV2640_JPEG_INIT, 0);
      load_camera_regs(OV2640_YUV422, 0);
      load_camera_regs(OV2640_JPEG, 0);
      sccb_write(0xff, 0x01);
      sccb_write(0x15, 0x00);
      load_camera_regs(framesize, 0);
      // Freeze auto-exposure/gain at the snapshotted preview values - the JPEG is then
      // correctly exposed immediately, with no AEC re-convergence wait.
      sccb_write(0xff, 0x01);           // sensor bank
      sccb_write(0x13, 0xe0);           // AEC (bit0) + AGC (bit2) OFF, keep banding/fast-AEC bits
      sccb_write(0x00, ae_gain);        // restore gain[7:0]
      sccb_write(0x10, ae_aec);         // restore AEC[9:2]
      sccb_write(0x45, ae_r45);         // restore AEC[15:10] + AGC[9:8]
      sccb_write(0xff, 0x00);           // DSP bank
      sccb_write(0xd3, OV2640_DVP_CLK); // slow DVP PCLK so the bit-banged read stays byte-perfect (same as preview)
      sccb_write(0x44, quality);        // QS (DSP bank): lower = higher quality / bigger JPEG
      uSec(50000);                      // brief settle for the mode change (exposure is frozen - no AEC wait)
      uint32_t cirqs = save_and_disable_interrupts();
      n = capture_jpeg(buff, maxlen);
      camera_restore_irqs(cirqs);
      // Restore RGB565 QVGA preview mode (soft reset first - the JPEG init changed
      // resolution/format/windowing the OV2640_QVGA table alone doesn't undo).
      sccb_write(0xFF, 0x01);
      sccb_write(0x12, 0x80);
      uSec(50000);
      load_camera_regs(OV2640_QVGA, 0);
    }
    else // OV5640
    {
      // Snapshot the running preview's CONVERGED auto-white-balance gains (in auto mode
      // the sensor updates 0x3400-0x3405 live). The mode switch reloads the full init,
      // which RESETS the AWB - it then needs several frames to re-converge, but a JPEG
      // frame takes ~0.5s and we capture after 100ms, so the still was shot with cold
      // AWB gains (visible red cast that the long-running preview doesn't have).
      int awb[6];
      for (int i = 0; i < 6; i++)
        awb[i] = readregister16(0x3400 + i);
      // Switch the OV5640 to JPEG mode: reload the base (restores the JPEG-capable YUV format
      // that the RGB565 preview overlay changed), enable JPEG QSXGA + the downscaler, then set
      // the output size and QS. capture_jpeg reads the variable-length stream to EOI/maxlen.
      load_camera_regs16(OV5640_init);
      load_camera_regs16(OV5640_JPEG_QSXGA);
      load_camera_regs16(OV5640_JPEG_scale);
      sccb_write16(0x3808, (ov5640_w >> 8) & 0xff); // JPEG output width  (0x3808/0x3809)
      sccb_write16(0x3809, ov5640_w & 0xff);
      sccb_write16(0x380a, (ov5640_h >> 8) & 0xff); // JPEG output height (0x380a/0x380b)
      sccb_write16(0x380b, ov5640_h & 0xff);
      sccb_write16(0x4407, quality); // JPEG QS: lower = higher quality / bigger file
      // Same transport fixes as the (working) RGB_QVGA preview table - the JPEG tables
      // leave 0x4740=0x20 (VSYNC polarity bit0=0: capture_jpeg misreads the first
      // horizontal blanking as frame-end -> "one line then abort"; PCLK phase bit5=1:
      // samples mid-transition) and 0x3035=0x31 (too fast for the bit-bang).
      sccb_write16(0x4740, 0x01); // VSYNC polarity + PCLK phase to match the capture loop
      // div 8 on the JPEG PLL (0x3036=0x69) -> ~10.5MHz byte clock. The HREF-snapshot
      // capture loop removed the burst-boundary races (which were clock-independent),
      // so the clock only needs to stay inside the loop's sampling budget - ~10.5MHz is
      // just under the preview's proven ~11MHz. If banding ever reappears, drop back
      // to 0xA1 (8.4MHz, verified clean).
      sccb_write16(0x3035, 0x81);
      // Freeze white balance at the preview's converged gains for the still (manual AWB
      // + write the snapshot back). The restore below reloads the init -> auto AWB again.
      sccb_write16(0x3406, 0x01);
      for (int i = 0; i < 6; i++)
        sccb_write16(0x3400 + i, awb[i]);
      if (readregister16(0x300A) != 0x56) // config sanity check before the capture
      {
        if (allocated)
          FreeMemory(buff);
        FileClose(fnbr);
        error("Camera configuration failed");
      }
      uSec(100000); // settle the mode change
      uint32_t cirqs = save_and_disable_interrupts();
      n = capture_jpeg(buff, maxlen);
      camera_restore_irqs(cirqs);
      // Restore the RGB565 QVGA preview, including the speed-dependent divider that OPEN
      // applies (the table reload resets 0x3035; ladder: 378->0x51, 315->0x71, 252->0x81).
      load_camera_regs16(OV5640_init);
      load_camera_regs16(OV5640_VGA_PREVIEW);
      load_camera_regs16(OV5640_RGB_QVGA);
      uint32_t rkhz = LiveCPUSpeed ? LiveCPUSpeed : Option.CPU_Speed;
      sccb_write16(0x3035, rkhz >= 378000 ? 0x51 : (rkhz >= 315000 ? 0x71 : 0x81));
    }
    // Trim to the JPEG SOI (FF D8) .. EOI (FF D9).
    int start = -1, end = -1;
    for (int i = 0; i < n - 1; i++)
      if (buff[i] == 0xFF && buff[i + 1] == 0xD8)
      {
        start = i;
        break;
      }
    if (start >= 0)
      for (int i = n - 2; i > start; i--)
        if (buff[i] == 0xFF && buff[i + 1] == 0xD9)
        {
          end = i + 2;
          break;
        }
    if (start < 0 || end < 0)
    {
      if (allocated)
        FreeMemory(buff);
      FileClose(fnbr); // leaves an empty file
      error("No JPEG frame captured");
    }
    FilePutData((char *)(buff + start), fnbr, end - start);
    FileClose(fnbr);
    if (allocated)
      FreeMemory(buff);
  }
#endif // rp2350 (CAMERA CAPTURE JPEG)
  else if ((tp = checkstring(cmdline, (unsigned char *)"CAPTURE")))
  {
    getcsargs(&tp, 5);
    int xs = 0, ys = 0;
    if (!XCLK)
      error("Camera not open");
#if !(defined(HDMI) && !defined(HDMICUTDOWN))
    // Simple CAPTURE draws the live image to the panel, so it needs a display whose
    // DrawBuffer routine renders at least RGB565 colour. Test the routine (the real
    // capability) rather than a panel-type number: direct SPI TFTs (DrawBufferSPI/SCR) and
    // SSD1963 panels (DrawBufferSSD1963, and DrawBuffer320 which upscales via it) are true
    // RGB565. Excluded: DrawBuffer16 (buffered framebuffer is 4-bit RGB121 / 16 colour),
    // DrawBuffer222 (RGB222), DrawBufferMEM332 (RGB332), DrawBuffer2 (mono) and the
    // not-set stub.
    if (!(DrawBuffer == DrawBufferSPI || DrawBuffer == DrawBufferSPISCR ||
          DrawBuffer == DrawBufferSSD1963 || DrawBuffer == DrawBuffer320))
      error("CAMERA CAPTURE needs a display with at least RGB565 colour");
#endif
    int scale = 1;
    if (argc >= 1)
    {
      scale = getint(argv[0], 1, HRes / CameraWidth);
      if (argc == 5)
      {
        xs = getint(argv[2], 0, HRes - 1);
        ys = getint(argv[4], 0, VRes - 1);
      }
      else if (argc == 3)
        SyntaxError();
      ;
    }
    if (CameraType == CAM_OV7670) // OV2640 is already RGB565 from its init table
      for (int i = 0; OV7670_rgb[i].reg <= OV7670_REG_LAST; i++)
        ov7670_set(OV7670_rgb[i].reg, OV7670_rgb[i].value);
    c.rgb = 0;
#if defined(HDMI) && !defined(HDMICUTDOWN)
    if (CameraWidth == HRes && CameraHeight <= VRes && xs == 0 && ys == 0)
    {
      // Direct path: capture RGB565 straight into the HDMI framebuffer (no temp
      // buffer), then convert RGB565->RGB555 in place. Requires the framebuffer row
      // stride to match the capture width (CameraWidth==HRes, i.e. QVGA into a
      // 640x480/mode-4 320x240 framebuffer) so each camera pixel lands on its own
      // framebuffer pixel with no stride mismatch. RGB565->RGB555 just drops
      // the green LSB. (The image shows wrong colours/tears during the IRQ-disabled
      // capture, then snaps right as the convert pass runs - the cost of drawing live.)
      uint32_t cirqs = save_and_disable_interrupts();
      int cres = capture((char *)WriteBuf);
      camera_restore_irqs(cirqs);
      if (cres)
        camera_timeout(cres);
      uint16_t *fb = (uint16_t *)WriteBuf;
      for (int y = 0; y < CameraHeight && y < VRes; y++)
      {
        uint16_t *row = fb + y * HRes;
        for (int x = 0; x < CameraWidth; x++)
        {
          // Column 0 is the OV7670 HREF-edge junk pixel - read pixel 1 instead (OV7670 only).
          // Only ever peeks forward, so converting left-to-right is safe in place.
          unsigned char *b = (unsigned char *)(row + ((x == 0 && CameraType == CAM_OV7670) ? 1 : x));
          uint16_t v = (b[0] << 8) | b[1];           // RGB565, high byte first from capture()
          row[x] = ((v & 0xFFC0) >> 1) | (v & 0x1F); // -> RGB555
        }
      }
    }
    else if (CameraWidth == 320)
    {
      // A full QVGA capture only has a fast buffer when it goes direct to the
      // framebuffer (full screen, 640x480). With an x,y offset it can't, and a
      // 150KB PSRAM temp is too slow for the bit-banged capture (garbled image).
      error("QVGA capture must fill the screen (no x,y offset; MODE 4 at 640x480)");
    }
    else
    {
      // QQVGA (160x120): small enough for a fast temp buffer, so capture there and
      // scale up / position into the framebuffer via DrawBufferFast (= DrawBuffer555Fast
      // in mode 4). e.g. scale 2 fills the 320x240 screen. RGB565->RGB555 drops green LSB.
      char *buff = GetTempMainMemory(CameraWidth * CameraHeight * 2);
      uint32_t cirqs = save_and_disable_interrupts();
      int cres = capture(buff);
      camera_restore_irqs(cirqs);
      if (cres)
        camera_timeout(cres);
      uint16_t *line555 = (uint16_t *)GetTempMainMemory(CameraWidth * scale * 2);
      char *k = buff;
      for (int y = ys; y < CameraHeight * scale + ys; y += scale)
      {
        int kk = 0;
        for (int x = 0; x < CameraWidth; x++)
        {
          uint16_t v = ((unsigned char)k[0] << 8) | (unsigned char)k[1]; // RGB565, high byte first
          uint16_t v555 = ((v & 0xFFC0) >> 1) | (v & 0x1F);
          k += 2;
          for (int r = 0; r < scale; r++)
            line555[kk++] = v555;
        }
        for (int r = 0; r < scale; r++)
        {
          if (y + r < VRes)
          {
            int w = CameraWidth * scale;
            if (w > HRes - xs)
              w = HRes - xs;
            DrawBufferFast(xs, y + r, xs + w - 1, y + r, -1, (unsigned char *)line555);
          }
        }
      }
    }
#else
    char *buff = GetTempMainMemory(CameraWidth * CameraHeight * 2);
    uint32_t cirqs = save_and_disable_interrupts();
    int cres = capture(buff);
    camera_restore_irqs(cirqs);
    if (cres)
      camera_timeout(cres);
    char *linebuff = GetTempMainMemory(CameraWidth * 3 * scale);
    char *k = buff;
    for (int y = ys; y < CameraHeight * scale + ys; y += scale)
    {
      int kk = 0;
      for (int x = 0; x < CameraWidth; x++)
      {
        // The first pixel of each QVGA line is junk (an OV7670 HREF-edge artifact
        // that can't be removed via the window registers). Show a copy of the
        // second pixel in column 0 instead of garbage (OV7670 only).
        char *px = (x == 0 && CameraWidth == 320 && CameraType == CAM_OV7670) ? k + 2 : k;
        c.rgbbytes[1] = px[0];
        c.rgbbytes[0] = px[1];
        k += 2;
        for (int r = 0; r < scale; r++)
        {
          linebuff[kk++] = (c.rgbbytes[0] & 0x1F) << 3;
          linebuff[kk++] = (c.rgb & 0x07E0) >> 3;
          linebuff[kk++] = (c.rgbbytes[1] & 0xF8);
        }
      }
      for (int r = 0; r < scale; r++)
      {
        if (y + r < VRes)
        {
          int w = CameraWidth * scale;
          if (w > HRes - xs)
            w = HRes - xs;
          DrawBuffer(xs, y + r, xs + w - 1, y + r, (unsigned char *)linebuff);
        }
      }
    }
#endif
  }
  else if (checkstring(cmdline, (unsigned char *)"CLOSE"))
  {
    cameraclose();
  }
  else
    SyntaxError();
  ;
}
#else
void MIPS16 cmd_camera(void)
{
  error("Camera not supported on this device");
}
#endif
#endif
#if PICOCALC
/* ============================================================================
 * PicoCalc keyboard: FIFO decode, and a held-key table where PICOCALC_KEYDOWN.
 *
 * What the STM32 southbridge actually reports, measured on a PicoCalc by
 * reading register 9 directly over the system I2C bus (Bas/pckeyprobe.bas):
 *
 *   ordinary keys  press(1), then press(1) again every ~121ms after a ~322ms
 *                  typematic delay, then release(3) exactly once
 *   modifiers      press(1) once, then hold(2) every ~121ms while held, then
 *                  release(3) once - Shift 0xa2/0xa3, Ctrl 0xa5, Alt 0xa1
 *   Shift/CapsLock applied by the BIOS to the character itself, so 'a' arrives
 *                  as 0x41 not 0x61 and the modifier is consumed here
 *
 * Several keys can be down together and each repeats on its own cycle, so a
 * held-key table can be built from press and release alone.  The repeats
 * double as a keep-alive: anything still down re-announces itself well inside
 * PC_KEY_STALE_US, so a release lost to an I2C timeout or a FIFO overflow
 * clears itself rather than sticking forever.  That matters because the BIOS
 * has no "keys currently down" register to resynchronise against.
 * ==========================================================================*/
#if PICOCALC_KEYDOWN
extern int PS2KeyDown[7];      // input/Keyboard.c - what fun_keydown() reads
extern volatile char CapsLock; // input/Keyboard.c

#define PC_KEY_SLOTS 6           // KEYDOWN(1..6); PS2KeyDown[6] is the modifier mask
#define PC_KEY_STALE_US 450000   // longer than the 322ms typematic delay
#define PC_MAX_EVENTS_PER_POLL 4 // each event costs a ~2.5ms I2C round trip

static unsigned char PCActiveRaw[PC_KEY_SLOTS]; // raw key codes, 0 = free slot
static uint64_t PCActiveSeen[PC_KEY_SLOTS];     // when each was last announced
static uint64_t PCModsSeen;

// Record a key as down, or refresh one that already is.  PS2KeyDown[] is kept
// packed, so KEYDOWN(1)..KEYDOWN(n) are the n keys currently held.
static void MIPS16 PicoCalcKeyDownAdd(int raw, int mapped)
{
  int i;
  for (i = 0; i < PC_KEY_SLOTS; i++)
  {
    if (PCActiveRaw[i] == raw)
    {
      PS2KeyDown[i] = mapped; // the character can change under shift or ctrl
      PCActiveSeen[i] = time_us_64();
      return;
    }
  }
  for (i = 0; i < PC_KEY_SLOTS; i++)
  {
    if (PCActiveRaw[i] == 0)
    {
      PCActiveRaw[i] = raw;
      PS2KeyDown[i] = mapped;
      PCActiveSeen[i] = time_us_64();
      return;
    }
  }
}

static void MIPS16 PicoCalcKeyDownRemove(int raw)
{
  int i, j;
  for (i = 0; i < PC_KEY_SLOTS; i++)
  {
    if (PCActiveRaw[i] != raw)
      continue;
    for (j = i; j < PC_KEY_SLOTS - 1; j++)
    {
      PCActiveRaw[j] = PCActiveRaw[j + 1];
      PS2KeyDown[j] = PS2KeyDown[j + 1];
      PCActiveSeen[j] = PCActiveSeen[j + 1];
    }
    PCActiveRaw[PC_KEY_SLOTS - 1] = 0;
    PS2KeyDown[PC_KEY_SLOTS - 1] = 0;
    PCActiveSeen[PC_KEY_SLOTS - 1] = 0;
    return;
  }
}

// Drop anything that has stopped announcing itself - see the keep-alive note.
static void MIPS16 PicoCalcKeyDownExpire(void)
{
  uint64_t now = time_us_64();
  int i;
  for (i = 0; i < PC_KEY_SLOTS; i++)
  {
    if (PCActiveRaw[i] && now - PCActiveSeen[i] > PC_KEY_STALE_US)
    {
      PicoCalcKeyDownRemove(PCActiveRaw[i]);
      i--;
    }
  }
  if (PS2KeyDown[6] && now - PCModsSeen > PC_KEY_STALE_US)
    PS2KeyDown[6] = 0;
}

// Modifier bits follow the PS/2 layout in input/Keyboard.c so that KEYDOWN(7)
// means the same thing on either keyboard.  The PicoCalc has no AltGr.  Alt is
// ambiguous by design: the BIOS sends 0xa1 for Shift+Enter as well.
static void MIPS16 PicoCalcModEvent(int raw, int state)
{
  int bit;
  switch (raw)
  {
  case 0xa1:
    bit = 1; // Alt
    break;
  case 0xa5:
    bit = 2; // Ctrl
    break;
  case 0xa2:
    bit = 8; // Shift (left)
    break;
  case 0xa3:
    bit = 128; // Shift (right)
    break;
  default:
    return;
  }
  if (state == 3)
    PS2KeyDown[6] &= ~bit;
  else
    PS2KeyDown[6] |= bit;
  PCModsSeen = time_us_64();
}
#else
#define PC_MAX_EVENTS_PER_POLL 1 // unchanged: one event per poll, no tracking
#endif

// Decode one FIFO word - state in the low byte, key code in the high byte.
static void MIPS16 PicoCalcKeyEvent(uint16_t buff)
{
  static int ctrlheld = 0;
  int state = buff & 0xff;
  int raw = buff >> 8;

  // Modifiers are consumed here and never delivered as characters.  Ctrl used
  // to be taken from its hold event alone, which left a ~322ms window after
  // Ctrl went down in which Ctrl+key still produced a plain letter; the press
  // event now sets it too.
  switch (raw)
  {
  case 0xa2: // Shift (left) - the BIOS has already shifted the character
  case 0xa3: // Shift (right)
  case 0xa5: // Ctrl
  case 0xc1: // CapsLk - the BIOS applies caps to the character itself
    if (raw == 0xa5)
      ctrlheld = (state != 3);
#if PICOCALC_KEYDOWN
    if (raw == 0xc1)
    {
      if (state == 1)
        CapsLock = !CapsLock; // for KEYDOWN(8); nothing else reads it here
    }
    else
      PicoCalcModEvent(raw, state);
#endif
    return;
  default:
    break;
  }

  if (state == 3)
  { // released
#if PICOCALC_KEYDOWN
    PicoCalcKeyDownRemove(raw);
    PicoCalcModEvent(raw, state); // Alt is both a character and a modifier
#endif
    return;
  }

  if (state == 1 || state == 2)
  { // pressed, or a repeat of a key that is still down
    int c = raw;
    int realc = 0;
    switch (c)
    {
    // Refer to Appendix H in PicoMite User Manual
    // PicoCalc must be mapped to expected PicoMite keys
    case 0xd4:
      realc = DEL;
      break;
    case 0xb5:
      realc = UP;
      break;
    case 0xb6:
      realc = DOWN;
      break;
    case 0xb4:
      realc = LEFT;
      break;
    case 0xb7:
      realc = RIGHT;
      break;
    case 0xd1:
      realc = INSERT;
      break; // ALT + I
    case 0xd2:
      realc = HOME;
      break; // SHIFT + TAB (collision, see below)
    case 0xd5:
      realc = END;
      break; // SHIFT + DEL (collision, see below)
    case 0xd6:
      realc = PUP;
      break; // SHIFT + UP
    case 0xd7:
      realc = PDOWN;
      break; // SHIFT + DOWN (collision, see below)
    case 0xa1:
      realc = ALT;
      break; // Note: SHIFT + ENTER also sends ALT!
    case 0x81:
      realc = F1;
      break;
    case 0x82:
      realc = F2;
      break;
    case 0x83:
      realc = F3;
      break;
    case 0x84:
      realc = F4;
      break;
    case 0x85:
      realc = F5;
      break;
    case 0x86:
      realc = F6;
      break; // SHIFT + F1
    case 0x87:
      realc = F7;
      break; // SHIFT + F2
    case 0x88:
      realc = F8;
      break; // SHIFT + F3
    case 0x89:
      realc = F9;
      break; // SHIFT + F4
    case 0x90:
      realc = F10;
      break; // SHIFT + F5
    // F11 and F12 are not on the PicoCalc: Ctrl+Shift+F1 and F2 give them (below)
    // PrtScr/SysRq not on PicoCalc
    case 0xd0:
      realc = BreakKey;
      break;
    // SHIFT_TAB sends Home on PicoCalc
    // SHIFT_DEL sends End on PicoCalc
    // DOWNSEL (SHIFT_DOWN_ARROW) sends Page Down (PDOWN) on PicoCalc
    //   Note: (SHIFT_UP_ARROW) sends Page Up (PUP) on PicoCalc
    // RIGHTSEL (SHIFT_RIGHT_ARROW) sends nothing on PicoCalc
    //   Note: (SHIFT_LEFT_ARROW) sends nothing on PicoCalc
    // A USB keyboard now reports all four as UPSEL/DOWNSEL/LEFTSEL/RIGHTSEL
    // (0xA4/0xA1/0xA2/0xA3); the PicoCalc keyboard still cannot send them.
    // Note: PicoCalc cannot send shifted Fn keys!
    // --- Appendix H ends
    case 0xb1:
      realc = ESC;
      break;
    case 0x0a:
      realc = ENTER;
      break;
    // --- This will only work when using the custom BIOS at:
    //     https://github.com/shtirlic/picocalc_southbridge
    //     Official BIOS (currently 1.4) does not support this key.
    case 0x91:
      realc = 0x66;
      break; // USB_HID_KEYBOARD_KEYPAD_KEYBOARD_POWER
    // --- Modifier keys (0xa2/0xa3 Shift, 0xa5 Ctrl, 0xc1 CapsLk) never get
    //     this far: they are consumed at the top of PicoCalcKeyEvent().
    default:
      realc = c;
      break;
    }
    c = realc;

    /* F11 and F12, which the keyboard has not: Ctrl+Shift+F1 and F2, as Shift+F1 to F5 are F6 to F10 (Peter,
       3 December 2026; the NES emulator's menu is on F12). The BIOS sends Shift+F1 and F2 as F6 and F7 while Ctrl is
       held, measured on a PicoCalc. */
    if (ctrlheld && (c == F6 || c == F7))
      c = c == F6 ? F11 : F12;
    if (c >= 'a' && c <= 'z' && ctrlheld)
      c = c - 'a' + 1;
    else if (c == '\\' && ctrlheld)
      c = CTRLKEY('\\'); // Ctrl-\: Print Screen's other key, which every keyboard must be able to type
#if PICOCALC_KEYDOWN
    PicoCalcKeyDownAdd(raw, c);   // idempotent - a repeat just refreshes the slot
    PicoCalcModEvent(raw, state); // Alt is both a character and a modifier
#endif
    if (state != 1)
      return; // a hold or repeat refreshes the table but types nothing
    if (c == BreakKey)
    {                                      // if the user wants to stop the progran
      MMAbort = true;                      // set the flag for the interpreter to see
      ConsoleRxBufHead = ConsoleRxBufTail; // empty the buffer
                                           // break;
    }
    else if (PrtScrTake(c))
      ; // OPTION PRINTSCREEN ON: the running program's screenshot (FileIO.c), not a key
    else
    {
      ConsoleRxBuf[ConsoleRxBufHead] = c; // store the byte in the ring buffer
      if (ConsoleRxBuf[ConsoleRxBufHead] == keyselect && KeyInterrupt != NULL)
      {
        Keycomplete = true;
        IntSignal();
      }
      else
      {
        ConsoleRxBufHead = (ConsoleRxBufHead + 1) % CONSOLE_RX_BUF_SIZE; // advance the head of the queue
        if (ConsoleRxBufHead == ConsoleRxBufTail)
        {                                                                  // if the buffer has overflowed
          ConsoleRxBufTail = (ConsoleRxBufTail + 1) % CONSOLE_RX_BUF_SIZE; // throw away the oldest char
        }
        if (OnKeyGOSUB != NULL)
          IntSignal(); // ON KEY: a key is waiting
      }
    }
  }
  return;
}

/* The southbridge answers a register read about 2 ms after the register's number is written (the BIOS's pace), and
 * routinechecks' poll used to wait that out with sleep_ms(2) every 20 ms: ~12% of core 0 standing still under a BASIC
 * program or a loadable one (Peter, 3 December 2026). PicoCalcKeyboardPoll writes the FIFO's register in one call and
 * reads it in a later one, 2 ms on, and between the two it holds the southbridge (PCSTMPoll). Everything else that
 * talks to the southbridge takes it first (PicoCalcSTMTake), which makes the poll's pending read there and then
 * (waiting out the rest of its 2 ms) and acts on its key, so each read is of the register its own write named. Only
 * core 0, in thread mode, talks to the southbridge, so the lock is a flag. */
#define PC_REPLY_US 2000
static bool PCSTMPoll;      // the poll's FIFO register written, its read not yet made
static uint64_t PCSTMAsked; // when
static int PCPollEvents;    // the events this poll has taken

// the FIFO's register written: false if the southbridge did not answer
static bool MIPS16 PicoCalcFifoAsk(void)
{
  // A deferred poll must not overwrite BASIC's shared transfer parameters.
  const uint8_t reg = 9;
  uint32_t timeout_us = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout) * 1000u;
  if (i2c_write_timeout_us(i2c1, 0x1f, &reg, 1, false, timeout_us) != 1)
    return false;
  PCSTMPoll = true;
  PCSTMAsked = time_us_64();
  return true;
}

// the FIFO's word (0: empty), or -1
static int MIPS16 PicoCalcFifoTake(void)
{
  uint16_t buff = 0x0000;
  PCSTMPoll = false;
  uint32_t timeout_us = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout) * 1000u;
  if (i2c_read_timeout_us(i2c1, 0x1f, (uint8_t *)&buff, 2, false, timeout_us) != 2)
    return -1;
  return buff;
}

void MIPS16 PicoCalcSTMTake(void)
{
  int64_t wait; // (not left: the camera code #defines it)
  int buff;
  if (!PCSTMPoll)
    return;
  wait = PC_REPLY_US - (int64_t)(time_us_64() - PCSTMAsked);
  if (wait > 0)
    busy_wait_us((uint64_t)wait);
  if ((buff = PicoCalcFifoTake()) > 0)
    PicoCalcKeyEvent(buff);
}

/* routinechecks' poll: each pass takes up to PC_MAX_EVENTS_PER_POLL events, as CheckPicoCalcKeyboard below, but a
 * step at a time. 0 when this pass is over (the next in KEYCHECKTIME), else the ms until its next step. */
int MIPS16 PicoCalcKeyboardPoll(void)
{
  int buff;
  if (!PCSTMPoll)
  {
    PCPollEvents = 0;
    if (PicoCalcFifoAsk())
      return 2;
  }
  else if (time_us_64() - PCSTMAsked < PC_REPLY_US)
    return 1;
  else if ((buff = PicoCalcFifoTake()) > 0)
  {
    PicoCalcKeyEvent(buff);
    if (++PCPollEvents < PC_MAX_EVENTS_PER_POLL && PicoCalcFifoAsk()) // (a chord's next event)
      return 2;
  }
#if PICOCALC_KEYDOWN
  PicoCalcKeyDownExpire();
#endif
  return 0;
}

/* Poll the southbridge.  Each pass pops up to PC_MAX_EVENTS_PER_POLL events and
 * stops the moment the FIFO reads back empty, so an idle keyboard costs exactly
 * what it did before.  Draining matters because a chord going down or coming up
 * queues several events at once, and at one event per 20ms poll a three-key
 * chord would take 60ms to register and another 60ms to clear. */
void MIPS16 CheckPicoCalcKeyboard(int noerror, int read)
{
  int events;

  PicoCalcSTMTake(); // (a poll's pending read made first)
  for (events = 0; events < PC_MAX_EVENTS_PER_POLL; events++)
  {
    uint16_t buff = 0x0000;
    int i2cret;

    I2C2_Sendlen = 1;       // send one byte
    I2C_Send_Buffer[0] = 9; // the first register to read
    I2C2_Addr = 0x1f;       // address of the device
    I2C2_Status = 0;
    I2C2_Timeout = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout);

    i2cret = i2c_write_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)I2C_Send_Buffer, I2C2_Sendlen, false, I2C2_Timeout * 1000);
    if (i2cret != I2C2_Sendlen)
      break;

    sleep_ms(2);

    I2C2_Rcvlen = 2; // get 2 bytes
    i2cret = i2c_read_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)&buff, I2C2_Rcvlen, false, I2C2_Timeout * 1000);
    if (i2cret != I2C2_Rcvlen)
      break;

    if (buff == 0x0000) // the FIFO is empty
      break;

    PicoCalcKeyEvent(buff);
  }
#if PICOCALC_KEYDOWN
  PicoCalcKeyDownExpire();
#endif
}
void CheckKbdBacklight()
{
#if PICOCALC
  PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first)
#endif
  int i2cret = 0;
  char buff[2];
  I2C2_Sendlen = 2;          // send two bytes^
  I2C2_Status = 0;           //
  I2C_Send_Buffer[0] = 0x0a; // the register + write bit
  I2C2_Addr = 0x1f;          // address of the device
  I2C2_Timeout = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout);
  ;

  i2cret = i2c_write_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)I2C_Send_Buffer, I2C2_Sendlen, false, I2C2_Timeout * 1000);
  if (i2cret != I2C2_Sendlen)
    return;

  sleep_ms(1);

  buff[0] = 0x00;

  i2cret = i2c_read_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)&buff, 2, false, I2C2_Timeout * 1000);
  if (i2cret == 2 && buff[0] == 0x0a)
  {
    if (Option.BACKLIGHT_KBD != buff[1])
    {
      Option.BACKLIGHT_KBD = buff[1];
      SaveOptions();
    }
  }
  return;
}

int set_kbd_backlight(uint8_t val)
{
#if PICOCALC
  PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first)
#endif

  static uint16_t buff = 0x0000; // *EB*
  int i2cret = 0;
  I2C2_Sendlen = 2;          // send two bytes
  I2C2_Status = 0;           //
  I2C_Send_Buffer[0] = 0x8A; // the register + write bit
  I2C_Send_Buffer[1] = val;  // backlight value
  I2C2_Addr = 0x1f;          // address of the device
  I2C2_Timeout = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout);

  i2cret = i2c_write_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)I2C_Send_Buffer, I2C2_Sendlen, false, I2C2_Timeout * 1000);
  if (i2cret == PICO_ERROR_GENERIC || i2cret == PICO_ERROR_TIMEOUT)
  {
    return -1;
  }

  sleep_ms(2); // avoid overloading the bios

  I2C2_Rcvlen = 2; // get 2 bytes

  i2cret = i2c_read_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)&buff, I2C2_Rcvlen, false, I2C2_Timeout * 1000);
  if (i2cret == PICO_ERROR_GENERIC || i2cret == PICO_ERROR_TIMEOUT)
  {
    return -1;
  }

  if (buff != 0)
  {
    return buff;
  }
  return -1;
}
void CheckLcdBacklight()
{
#if PICOCALC
  PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first)
#endif

  int i2cret = 0;
  char buff[2];
  I2C2_Sendlen = 1;          // send one byte
  I2C2_Status = 0;           //
  I2C_Send_Buffer[0] = 0x05; // the register to read
  I2C2_Addr = 0x1f;          // address of the device
  I2C2_Timeout = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout);

  i2cret = i2c_write_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)I2C_Send_Buffer, I2C2_Sendlen, false, I2C2_Timeout * 1000);
  if (i2cret != I2C2_Sendlen)
    return;

  sleep_ms(1);

  buff[0] = 0x00;
  i2cret = i2c_read_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)buff, 2, false, I2C2_Timeout * 1000);
  if (i2cret == 2 && buff[0] == 0x05)
  {
    if (Option.BACKLIGHT_LCD != buff[1])
    {
      Option.BACKLIGHT_LCD = buff[1];
      SaveOptions();
    }
  }
  return;
}
int set_lcd_backlight(uint8_t val)
{
#if PICOCALC
  PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first)
#endif

  static uint16_t buff = 0x0000; // *EB*
  int i2cret = 0;
  I2C2_Sendlen = 2;          // send two bytes
  I2C2_Status = 0;           //
  I2C_Send_Buffer[0] = 0x85; // the register + write bit
  I2C_Send_Buffer[1] = val;  // backlight value
  I2C2_Addr = 0x1f;          // address of the device
  I2C2_Timeout = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout);

  i2cret = i2c_write_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)I2C_Send_Buffer, I2C2_Sendlen, false, I2C2_Timeout * 1000);
  if (i2cret == PICO_ERROR_GENERIC || I2C2_Status == PICO_ERROR_TIMEOUT)
  {
    // printf("set_lcd_backlight i2c write error\r\n");
    return -1;
  }

  sleep_ms(2); // avoid overloading the bios

  I2C2_Rcvlen = 2; // get 2 bytes

  i2cret = i2c_read_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)&buff, I2C2_Rcvlen, false, I2C2_Timeout * 1000);
  if (i2cret == PICO_ERROR_GENERIC || i2cret == PICO_ERROR_TIMEOUT)
  {
    // printf("set_lcd_backlight i2c read error read\r\n");
    return -1;
  }

  if (buff != 0)
  {
    return buff;
  }
  return -1;
}
int read_battery()
{
#if PICOCALC
  PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first)
#endif

  static uint16_t buff = 0x0000; // *EB*
  static uint64_t rqtime;        // *EB*
  int i2cret = 0;
  I2C2_Sendlen = 1;          // send one byte
  I2C2_Status = 0;           //
  I2C_Send_Buffer[0] = 0x0b; // the register to read
  I2C2_Addr = 0x1f;          // address of the device
  I2C2_Timeout = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout);

  if (rqtime < time_us_64()) // *EB*
  {
    rqtime = time_us_64() + 2000000;

    i2cret = i2c_write_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)I2C_Send_Buffer, I2C2_Sendlen, false, I2C2_Timeout * 1000);
    if (i2cret == PICO_ERROR_GENERIC || i2cret == PICO_ERROR_TIMEOUT)
    {
      // printf("read_battery i2c write error\n");
      return -1;
    }

    sleep_ms(2); // avoid overloading the bios

    I2C2_Rcvlen = 2; // get 2 bytes
    buff = 0x0000;

    i2cret = i2c_read_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)&buff, I2C2_Rcvlen, false, I2C2_Timeout * 1000);
    if (i2cret == PICO_ERROR_GENERIC || i2cret == PICO_ERROR_TIMEOUT)
    {
      // printf("read_battery i2c read error read\n");
      return -1;
    }
  }

  if (buff != 0)
  {
    return buff;
  }
  return -1;
}
int read_biosversion()
{ // *EB*
#if PICOCALC
  PicoCalcSTMTake(); // (the southbridge: a keyboard poll's pending read made first)
#endif

  uint16_t buff = 0x0000; // *EB*
  int i2cret = 0;
  I2C2_Sendlen = 1;          // send one byte
  I2C2_Status = 0;           //
  I2C_Send_Buffer[0] = 0x01; // the register to read
  I2C2_Addr = 0x1f;          // address of the device
  I2C2_Timeout = (Option.SYSTEM_I2C_SLOW ? SystemI2CTimeout * 5 : SystemI2CTimeout);

  i2cret = i2c_write_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)I2C_Send_Buffer, I2C2_Sendlen, false, I2C2_Timeout * 1000);
  if (i2cret == PICO_ERROR_GENERIC || i2cret == PICO_ERROR_TIMEOUT)
  {
    // printf("read_biosversion i2c write error\n");
    return -1;
  }

  sleep_ms(2); // avoid overloading the bios

  I2C2_Rcvlen = 2; // get 2 bytes
  buff = 0x0000;   //

  i2cret = i2c_read_timeout_us(i2c1, (uint8_t)I2C2_Addr, (uint8_t *)&buff, I2C2_Rcvlen, false, I2C2_Timeout * 1000);
  if (i2cret == PICO_ERROR_GENERIC || i2cret == PICO_ERROR_TIMEOUT)
  {
    // printf("read_biosversion i2c read error read\n");
    return -1;
  }

  if (buff != 0)
  {
    return buff;
  }
  return -1;
}

#if PICOCALC // *EB*
/**
 * @brief Test if firmware is running on a PicoCalc by attempting I2C battery read
 *
 * This function is called during initialization to detect if the firmware is actually
 * running on a PicoCalc device (vs other PicoMite variants). It temporarily enables I2C,
 * attempts to read the battery monitor, and updates the platform setting if successful.
 */
void MIPS16 TestPicoCalc(void) // *EB*
{
  // Only run if platform is not already set to PicoCalc or something else
  if (*Option.platform)
    return;
#ifdef PICOMITEPICOCALC
  /* The PicoMitePicoCalc runs only in a PicoCalc (Peter, 3 December 2026: its settings hardcoded, the radio's
     pins apart): configured without the battery test, which did not configure COM29's on its first boot. */
  configure((unsigned char *)"PICOCALC", true);
  return;
#endif
  // Set the PicoCalc-specific I2C pins (9 for SDA, 10 for SCL)
  int sda_pin = PinDef[9].GPno;
  int scl_pin = PinDef[10].GPno;

  // If pins are not configured, cannot test
  if (sda_pin == 0 || scl_pin == 0)
    return;

  // Initialize the GPIO pins for I2C
  gpio_init(sda_pin);
  gpio_init(scl_pin);
  gpio_set_function(sda_pin, GPIO_FUNC_I2C);
  gpio_set_function(scl_pin, GPIO_FUNC_I2C);
  gpio_pull_up(sda_pin);
  gpio_pull_up(scl_pin);

  // Initialize I2C1 with standard speed
  i2c_init(i2c1, 100 * 1000); // 100 kHz

  // Give the I2C bus time to settle
  sleep_ms(10);

  // Try to read battery to verify I2C is working
  int battery_result = read_battery();

  // Deinitialize I2C
  i2c_deinit(i2c1);

  // Return pins to uninitialized state
  gpio_deinit(sda_pin);
  gpio_deinit(scl_pin);

  // If battery read succeeded, we're on a PicoCalc
  if (battery_result > 0)
  {
    configure((unsigned char *)"PICOCALC", true);
  }
}
#endif // *EB*

#endif