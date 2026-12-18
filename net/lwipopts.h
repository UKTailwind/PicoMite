/*
 * @cond
 * The following section will be excluded from the documentation.
 */
#ifndef _LWIPOPTS_H
#define _LWIPOPTS_H

// Generally you would define your own explicit list of lwIP options
// (see https://www.nongnu.org/lwip/2_1_x/group__lwip__opts.html)
//
// This example uses a common include to avoid repetition
#include "lwipopts_examples_common.h"
#include "ffconf.h"
/* The receive window must hold a whole TLS record: altcp_tls_mbedtls.c opens
   the window again only for decrypted data, and mbedTLS decrypts only whole
   records (up to 16,413 bytes on the wire).  At 8 * TCP_MSS (11,680) a
   download stopped dead at the server's first full-size record (#153).
   This is only the window advertised; the data still arrives in PBUF_POOL. */
#undef TCP_WND
#define TCP_WND (16 * TCP_MSS)

/* altcp is always on for PICOMITEWEB so the TCP client code path is the
   same whether TLS is compiled in or not — altcp_tcp_* on plain TCP, and
   altcp_tls_* on TLS sessions when PICOMITEWEB_TLS is defined. */
#define LWIP_ALTCP 1
#ifdef PICOMITEWEB_TLS
#define LWIP_ALTCP_TLS 1
#define LWIP_ALTCP_TLS_MBEDTLS 1
/* mbedtls allocations are routed through lwIP's mem_malloc, capped at
   MEM_SIZE. tls_malloc in altcp_tls_mbedtls_mem.c rejects any request
   bigger than MEM_SIZE, so this must hold the largest single allocation
   (the 8 KB TLS IN buffer + ~256 bytes overhead) plus the rest of the
   session state. Peak ~22 KB for one TLS session; 40 KB gives headroom
   for X.509 cert chain parsing transients. */
#define MEM_SIZE 40960
#endif
#define DNS_TABLE_SIZE 1
// #define IP_SOF_BROADCAST         1
// #define IP_SOF_BROADCAST_RECV    1
#define LWIP_DEBUG 1
#define TFTP_MAX_FILENAME_LEN FF_MAX_LFN
// #define ALTCP_MBEDTLS_DEBUG  LWIP_DBG_ON
#define MEMP_NUM_SYS_TIMEOUT (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 3) // <-------- +1 for MQTT
extern int MMerrno;
extern char MMErrMsg[];
#define LWIP_PLATFORM_DIAG(x) \
   {                          \
      MMerrno = 17;           \
   }
#include <stdio.h>
#include <stdlib.h>

/* NOTE: lwIP's heap (pbufs + DHCP etc.) deliberately stays on the C library
   heap (MEM_LIBC_MALLOC=1 from lwipopts_examples_common.h). It must NOT be
   routed to the MMBasic heap: lwIP's mem_malloc serves both transient pbufs
   AND persistent state — notably the DHCP struct (held by the netif across the
   WiFi session, see lwip/core/ipv4/dhcp.c). The MMBasic heap is wiped by
   InitHeap(true) on every program RUN, so persistent lwIP state placed there
   would be reclaimed under lwIP's feet and fault on the next DHCP renewal.
   The big transient that motivated moving things off the C heap (the ~28 KB
   mbedtls TLS handshake) is handled separately via MBEDTLS_PLATFORM_CALLOC_MACRO
   in mbedtls_config.h — that is the ONLY allocator routed to the MMBasic heap,
   and TLS sessions never persist across a RUN. All lwIP-facing state structs
   (TCP server, TCP client, NTP) stay on the C heap via calloc precisely because
   any of them can outlive a RUN. Size the C heap to hold pbufs + DHCP + those
   calloc'd structs. */
#ifdef USBWIFI
/* HDMIUSBWIFI: TCP/IP and TLS are on the USB Wi-Fi adapter (usbwifi/README.md). Here only lwIP's buffers, timers and
   altcp are compiled, with net/USBWiFi.c in place of tcp, udp, raw, dns, dhcp and altcp_tls: no packet pool, no
   segments, no reassembly. Received data is a pbuf from the C heap (PBUF_RAM) until the program takes it. */
#undef PBUF_POOL_SIZE
#define PBUF_POOL_SIZE 1
#undef MEMP_NUM_TCP_SEG
#define MEMP_NUM_TCP_SEG 1
#undef MEMP_NUM_TCP_PCB
#define MEMP_NUM_TCP_PCB 1
#define MEMP_NUM_TCP_PCB_LISTEN 1
#define MEMP_NUM_UDP_PCB 1
#define MEMP_NUM_RAW_PCB 1
#define MEMP_NUM_ALTCP_PCB 8       /* (one a connection: TLS is the adapter's) */
#define TCP_QUEUE_OOSEQ 0
#define IP_REASSEMBLY 0
#define IP_FRAG 0
#endif
#endif
/*  @endcond */
