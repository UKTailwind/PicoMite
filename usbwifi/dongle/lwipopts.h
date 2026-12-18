/* lwIP's settings on the USB Wi-Fi adapter (usbwifi/dongle): the whole stack is here, for the PicoMite (README.md).
   NO_SYS, polled (pico_cyw43_arch_lwip_poll). The Pico W's RAM is spent on what the PicoMite no longer holds: TCP
   windows and send buffers, the packet pool, and TLS (mbedTLS, in the C heap: mbedtls_config.h). */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H

#define NO_SYS 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define MEM_LIBC_MALLOC 0
#define MEM_ALIGNMENT 4
#define MEM_SIZE (32 * 1024)                /* (what is sent: TCP keeps a copy until it is acknowledged) */
#define PBUF_POOL_SIZE 40
#define MEMP_NUM_TCP_PCB 24
#define MEMP_NUM_TCP_PCB_LISTEN 8
#define MEMP_NUM_UDP_PCB 12
#define MEMP_NUM_RAW_PCB 2
#define MEMP_NUM_TCP_SEG 96
#define MEMP_NUM_SYS_TIMEOUT (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 4)
#define LWIP_ARP 1
#define LWIP_ETHERNET 1
#define LWIP_ICMP 1
#define LWIP_RAW 1
#define LWIP_DHCP 1
#define LWIP_DNS 1
#define DNS_TABLE_SIZE 4
#define LWIP_TCP 1
#define LWIP_UDP 1
#define LWIP_IPV4 1
#define TCP_MSS 1460
#define TCP_WND (16 * TCP_MSS)              /* a whole TLS record (the PicoMite's #153) */
#define TCP_SND_BUF (8 * TCP_MSS)
#define TCP_SND_QUEUELEN ((4 * (TCP_SND_BUF) + (TCP_MSS - 1)) / (TCP_MSS))
#define LWIP_TCP_KEEPALIVE 1
#define LWIP_ALTCP 1                        /* TLS (mbedTLS) under the PicoMite's connections that ask for it */
#define LWIP_ALTCP_TLS 1
#define LWIP_ALTCP_TLS_MBEDTLS 1
#define MEMP_NUM_ALTCP_PCB (2 * MEMP_NUM_TCP_PCB) /* (a TLS connection is two: TLS over TCP) */
#define LWIP_NETIF_STATUS_CALLBACK 1
#define LWIP_NETIF_LINK_CALLBACK 1
#define LWIP_NETIF_HOSTNAME 1
#define LWIP_NETIF_TX_SINGLE_PBUF 1
#define DHCP_DOES_ARP_CHECK 0
#define LWIP_DHCP_DOES_ACD_CHECK 0
#define LWIP_CHKSUM_ALGORITHM 3
#define SO_REUSE 1
#define LWIP_STATS 0
#define LWIP_DEBUG 0
#endif
