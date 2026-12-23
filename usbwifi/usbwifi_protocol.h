/***********************************************************************************************************************
PicoMite MMBasic

usbwifi_protocol.h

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
/***********************************************************************************************************************
usbwifi_protocol.h - the USB Wi-Fi adapter's control requests, shared by the adapter's firmware (usbwifi/dongle, a Pico W
or Pico 2 W) and the PicoMite's host driver.

The adapter is a USB network card (CDC-NCM): Ethernet frames go both ways in NCM transfer blocks, and the interrupt
endpoint says when the Wi-Fi link goes up or down. Its MAC address string (iMACAddress) is the radio's own, which the
host takes as its interface's address: a Wi-Fi station can only receive frames sent to its own address. The adapter
runs no IP stack: DHCP, DNS, TCP and TLS are the host's.

Everything else is a vendor request on endpoint 0, addressed to the device (bmRequestType 0x40 out, 0xC0 in):
  USBWIFI_REQ_INFO     in   usbwifi_info_t: the protocol version, the firmware's version, the MAC address
  USBWIFI_REQ_JOIN     out  usbwifi_join_t: join a network (and set the country first if it differs)
  USBWIFI_REQ_LEAVE    out  (no data): leave it
  USBWIFI_REQ_STATUS   in   usbwifi_status_t: the link, the signal, the counters
  USBWIFI_REQ_SCAN     out  (no data): start a scan
  USBWIFI_REQ_RESULTS  in   usbwifi_results_t: the scan's state and the networks found so far
All values little-endian, as the two processors are.
***********************************************************************************************************************/
#ifndef USBWIFI_PROTOCOL_H
#define USBWIFI_PROTOCOL_H
#include <stdint.h>

#define USBWIFI_PROTO 4          // usbwifi_info_t.proto: a host refuses an adapter with another (4: sockets, TLS, acknowledged)

#define USBWIFI_REQ_INFO 0x01
#define USBWIFI_REQ_JOIN 0x02
#define USBWIFI_REQ_LEAVE 0x03
#define USBWIFI_REQ_STATUS 0x04
#define USBWIFI_REQ_SCAN 0x05
#define USBWIFI_REQ_RESULTS 0x06

/* usbwifi_status_t.link: cyw43_wifi_link_status()'s values */
#define USBWIFI_LINK_DOWN 0      // not joined (or leaving)
#define USBWIFI_LINK_JOINING 1   // joined, or trying to: the frames flow once it is (the host's DHCP follows)
#define USBWIFI_LINK_FAIL -1
#define USBWIFI_LINK_NONET -2    // no such network
#define USBWIFI_LINK_BADAUTH -3  // wrong password

typedef struct __attribute__((packed))
{
    uint8_t proto;               // USBWIFI_PROTO
    uint8_t mac[6];              // the radio's
    uint8_t chip;                // 1 Pico W (RP2040), 2 Pico 2 W (RP2350): both a CYW43439
    char version[32];            // the firmware's, nul-terminated
} usbwifi_info_t;

typedef struct __attribute__((packed))
{
    uint8_t ssid_len;
    uint8_t ssid[32];
    uint8_t key_len;             // 0: an open network
    uint8_t key[64];
    char country[2];             // ISO 3166 (GB, DE, ...), or XX for worldwide
} usbwifi_join_t;

typedef struct __attribute__((packed))
{
    int8_t link;                 // USBWIFI_LINK_
    int8_t rssi;                 // dBm, 0 if not joined
    uint8_t channel;             // 0 if not joined
    uint8_t scanning;            // 1 while a scan runs
    uint32_t frames_to_host, frames_to_air;     // (socket messages each way)
    uint32_t dropped_to_host, dropped_to_air;   // (UDP that found no room; messages refused)
    uint8_t ip[4], mask[4], gw[4], dns[4];      // the interface's, by DHCP or IP_CONFIG
    uint32_t resent;             // times the messages not acknowledged were sent again (UW_ACK)
} usbwifi_status_t;

#define USBWIFI_MAX_RESULTS 24
typedef struct __attribute__((packed))
{
    uint8_t ssid_len;
    uint8_t ssid[32];
    uint8_t bssid[6];
    int8_t rssi;
    uint8_t channel;
    uint8_t auth;                // cyw43's auth_mode bits: 0 open
} usbwifi_net_t;

typedef struct __attribute__((packed))
{
    uint8_t scanning;            // 1 while the scan runs: ask again
    uint8_t count;
    usbwifi_net_t net[USBWIFI_MAX_RESULTS];
} usbwifi_results_t;


/* ---- the socket messages (README.md): one to an Ethernet frame of this type, inside the NCM blocks ---- */
#define USBWIFI_ETHERTYPE 0x88B5
#define USBWIFI_MSG_MAX 1500     // a message's most bytes (its frame's payload)
#define USBWIFI_DATA_MAX (USBWIFI_MSG_MAX - 16) // the most data in one TCP_DATA, TCP_WRITE, UDP_ or RAW_ message
/* The adapter's frames to the host: seq[4] epoch[1], the message, crc[4] (CRC-32, as Ethernet's, of all before it). seq is
   the message's place in the adapter's queue, counted in bytes (each message takes 2 + its length); epoch the host's last
   UW_RESET's (0 after the adapter starts or the host goes). The host takes a message only if its CRC is right and its seq
   is the next it expects, and acknowledges (UW_ACK) what it has taken; it asks for the rest again when one is wrong or
   missing (a 64-byte USB packet of an NTB lost or taken twice: an RP2350 host's DATA_SEQ). The adapter keeps each message
   until it is acknowledged, and sends again what is not after 250 ms. */
#define USBWIFI_FRAME_HEAD 5
#define USBWIFI_FRAME_TAIL 4
static inline uint32_t usbwifi_crc32(const uint8_t *p, uint32_t n)
{
    static const uint32_t t[16] = {0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158,
                                   0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4,
                                   0xA00AE278, 0xBDBDF21C};
    uint32_t c = 0xFFFFFFFF;
    while (n--)
    {
        c ^= *p++;
        c = (c >> 4) ^ t[c & 15];
        c = (c >> 4) ^ t[c & 15];
    }
    return ~c;
}

#define UW_TCP_CONNECT 0x01
#define UW_TCP_LISTEN 0x02
#define UW_TCP_WRITE 0x03
#define UW_TCP_RECVED 0x04
#define UW_TCP_CLOSE 0x05
#define UW_TCP_ABORT 0x06
#define UW_UDP_OPEN 0x10
#define UW_UDP_SENDTO 0x11
#define UW_UDP_CLOSE 0x12
#define UW_RAW_OPEN 0x18
#define UW_RAW_SENDTO 0x19
#define UW_RAW_CLOSE 0x1A
#define UW_DNS 0x20
#define UW_IP_CONFIG 0x21
#define UW_HOSTNAME 0x22
#define UW_RESET 0x23
#define UW_TLS_CA 0x24           // sock: the config (1-7); flags[1] (1 first, 2 last), then PEM or DER
#define UW_TLS_FREE 0x25         // sock: the config
#define UW_TLS_AUTH 0x26         // sock: the config; mode[1] (mbedTLS's: 0 none, 1 optional, 2 required)
#define UW_TLS_CONFIGS 8
#define UW_ACK 0x27              // ack[4] flags[1] epoch[1]: the adapter's messages taken up to ack; flags 1: send again from it

#define UW_TCP_CONNECTED 0x81
#define UW_TCP_ACCEPT 0x82
#define UW_TCP_DATA 0x83
#define UW_TCP_SENT 0x84
#define UW_TCP_FIN 0x85
#define UW_TCP_ERR 0x86
#define UW_UDP_DATA 0x90
#define UW_RAW_DATA 0x98
#define UW_DNS_RESULT 0xA0
#define UW_NETIF 0xA1
#define UW_TLS_CA_RESULT 0xA2    // sock: the config; ok[1]

#define UW_SOCKS 160             // socket numbers 1-31 the host's, 128-159 the adapter's (accepted connections)
#define UW_FIRST_ACCEPTED 128
#endif
