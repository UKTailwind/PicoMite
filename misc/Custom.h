/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/* *********************************************************************************************************************
PicoMite MMBasic

Custom.h

<COPYRIGHT HOLDERS>  Geoff Graham, Peter Mather
Copyright (c) 2021, <COPYRIGHT HOLDERS> All rights reserved.
Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
   in the documentation and/or other materials provided with the distribution.
3. The name MMBasic be used when referring to the interpreter in any documentation and promotional material and the original copyright message be displayed
   on the console at startup (additional copyright messages may be added).
4. All advertising materials mentioning features or use of this software must display the following acknowledgement: This product includes software developed
   by the <copyright holder>.
5. Neither the name of the <copyright holder> nor the names of its contributors may be used to endorse or promote products derived from this software
   without specific prior written permission.
THIS SOFTWARE IS PROVIDED BY <COPYRIGHT HOLDERS> AS IS AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDERS> BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

************************************************************************************************************************/

#ifndef CUSTOM_HEADER
#define CUSTOM_HEADER

/* ============================================================================
 * Platform-specific includes - PICOMITEWEB
 * ============================================================================ */
#ifdef PICOMITEWEB
#include "pico/cyw43_arch.h"
#include "lwip/dns.h"
#include "lwip/pbuf.h"
#include "lwip/udp.h"
#include "lwip/tcp.h"
#include "lwip/apps/mqtt.h"
#include "lwip/apps/mqtt_priv.h"
#include "lwip/timeouts.h"
#include "lwip/ip_addr.h"
#include "lwip/mem.h"
#include "lwip/err.h"
#endif
/* ============================================================================
 * Function declarations and external variables
 * ============================================================================ */
#if !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE)
#include "hardware/pio.h"
#include "hardware/pio_instructions.h"
/* ============================================================================
 * Constants
 * ============================================================================ */
#define TCP_READ_BUFFER_SIZE 2048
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
);
void startPIO(PIO pio, int sm);
void syncPIO(int pio, int my, int prev, int next);
void setup_dma_pio_lines(
    PIO pio, uint sm,
    uint dma_chan,
    const uint32_t *Tadd, uint32_t N,
    uint32_t M);
extern uint32_t dma_tx_chan3;
/* ============================================================================
 * External variables - PIO configuration
 * ============================================================================ */
extern uint8_t pioTXlast[4][3];
extern char *pioRXinterrupts[4][3];
extern char *pioTXinterrupts[4][3];
extern int piointerrupt;
extern uint8_t nextline[4];
extern bool PIO0;
extern bool PIO1;
extern bool PIO2;
extern uint64_t piomap[];

/* ============================================================================
 * External variables - DMA configuration
 * ============================================================================ */
extern char *DMAinterruptRX;
extern char *DMAinterruptTX;
extern uint32_t dma_rx_chan;
extern uint32_t dma_tx_chan;
extern uint32_t dma_rx_chan2;
extern uint32_t dma_tx_chan2;
extern int dma_tx_pio;
extern int dma_tx_sm;
extern int dma_rx_pio;
extern int dma_rx_sm;

/* ============================================================================
 * External variables - Directory and file system
 * ============================================================================ */
extern int dirOK;

/* ============================================================================
 * PICOMITEWEB - Type definitions
 * ============================================================================ */
#ifdef PICOMITEWEB

/* TCP Server structure */
typedef struct TCP_SERVER_T_
{
   struct tcp_pcb *server_pcb;
   struct tcp_pcb *telnet_pcb;
   struct tcp_pcb *client_pcb[MaxPcb];
   volatile int inttrig[MaxPcb];
   uint8_t *buffer_sent[MaxPcb];
   uint8_t *buffer_recv[MaxPcb];
   volatile int sent_len[MaxPcb];
   volatile int recv_len[MaxPcb];
   volatile int total_sent[MaxPcb];
   volatile int to_send[MaxPcb];
   volatile uint64_t pcbopentime[MaxPcb];
   volatile int keepalive[MaxPcb];
   /* connection counts the clients that have had this number, and answer is the count when the answer being sent on it
      began: if they differ, its client has gone and the number is another's (tcp_answering, MMtcpserver.c) */
   volatile uint16_t connection[MaxPcb];
   uint16_t answer[MaxPcb];
   volatile int telnet_pcb_no;
   volatile int telnet_init_sent;
} TCP_SERVER_T;
int LongStringSent(const int64_t *a, int n); // the length of the long string in a, n elements; an error if it is not in them

/* A server slot whose idle connection the housekeeping closed (WiFi.c) is kept from reuse for a while
   with this mark in it: it holds no connection. pcb_live() is true only for a real connection. */
#define PCB_TIMED_OUT ((struct tcp_pcb *)44)
#define pcb_live(p) ((p) != NULL && (p) != PCB_TIMED_OUT)

/* NTP structure */
typedef struct NTP_T_
{
   ip_addr_t ntp_server_address;
   bool dns_request_sent;
   struct udp_pcb *ntp_pcb;
   absolute_time_t ntp_test_time;
   alarm_id_t ntp_resend_alarm;
   volatile bool complete;
} NTP_T;

/* TCP Client structure.
   tcp_pcb is held as a void* because MMTCPclient.c uses the altcp API,
   which means the underlying pointer is a struct altcp_pcb* (not a
   struct tcp_pcb*). altcp_* functions transparently dispatch to either
   plain TCP or TLS depending on how the pcb was created. */
typedef struct TCP_CLIENT_T_
{
   void *volatile tcp_pcb;
   ip_addr_t remote_addr;
   volatile uint8_t *buffer;
   volatile int buffer_len;
   volatile bool complete;
   volatile bool connected;
   volatile bool tls;
   volatile int BUF_SIZE;
   volatile int TCP_PORT;
   volatile int *buffer_write;
   volatile int *buffer_read;
   volatile char *hostname;
   struct pbuf *kept; // what arrived while no command was reading, for the next READ (tcp_client_keep)
} TCP_CLIENT_T;

/* ============================================================================
 * PICOMITEWEB - External variables
 * ============================================================================ */
extern TCP_SERVER_T *TCPstate;
extern TCP_CLIENT_T *TCP_CLIENT;

extern volatile bool TCPreceived;
extern char *TCPreceiveInterrupt;

extern char *UDPinterrupt;
extern volatile bool UDPreceive;

/* ============================================================================
 * PICOMITEWEB - Function declarations
 * ============================================================================ */

/* NTP functions */
void GetNTPTime(void);
void cmd_ntp(unsigned char *tp);
void BootNTP(void); // the PicoMitePicoCalc's and WebMiteRP2350USB's clock by NTP at boot (net/MMntp.c)
void NtpSetClock(int timeout); // the clock by NTP, in UTC: an MMBasic error if it fails (net/MMntp.c)

/* PING command */
void cmd_ping(unsigned char *tp);

/* TCP functions */
void checkTCPOptions(void);
void open_tcp_server(void);
int cmd_tcpclient(void);
int cmd_tcpserver(void);
void cleanserver(void);
err_t tcp_server_close(void *arg, int pcb);
void tcp_server_forget(TCP_SERVER_T *state, int pcb);
err_t tcp_server_send_data(void *arg, struct tcp_pcb *tpcb, int pcb);
int checksent(void *arg, int fn, int pcb); // 1: timed out, connection (and file fn) closed
err_t starttelnet(struct tcp_pcb *client_pcb, int pcb, void *arg);

/* TCP Client functions */
TCP_CLIENT_T *tcp_client_init(void);
void tcp_dns_found(const char *hostname, const ip_addr_t *ipaddr, void *arg);

/* TLS sub-command dispatch (only present when PICOMITEWEB_TLS is enabled) */
#ifdef PICOMITEWEB_TLS
int cmd_tls(void);
#endif

/* UDP functions */
void open_udp_server(void);
void cmd_udp(unsigned char *tp);

/* TCP client functions */
void close_tcpclient(void);

/* MQTT functions */
int cmd_mqtt(void);
void closeMQTT(void);
bool mqtt_tls_open(void); // an MQTT connection over TLS is open (TLS builds only)

/* TFTP functions */
int cmd_tftp_server_init(void);
void cmd_tftp_client(unsigned char *tp); // WEB TFTP GET / PUT (MMtftpclient.c)
void tftp_client_stop(void);

/* TLS functions */
int cmd_tls(void);

/* Telnet functions */
void TelnetPutC(int c, int flush);

#endif /* PICOMITEWEB */

#endif /* !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE) */

#endif /* CUSTOM_HEADER */

/*  @endcond */