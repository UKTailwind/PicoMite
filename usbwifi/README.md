# usbwifi: the network on a Pico W, over USB

A Raspberry Pi Pico W or Pico 2 W plugged into the PicoMite's USB host as its Wi-Fi, for a board whose RP2350 has no
radio. The Pico W runs `dongle/` (copy its .uf2 to it once). Three builds use it:

- HDMIUSBWIFI (COMPILE=HDMIUSBWIFI, define USBWIFI; MM.DEVICE$ "PicoMiteHDMIUSBWEB"): the Pico Computers, with HDMI;
  the adapter is its only network.
- PICOUSBRP2350 (the PicoMite USB RP2350, an LCD and a USB keyboard): the adapter is its network too, from 19 December
  2026 (below).
- PC3 (define USBWIFI_DUAL): the Pico Computer 3's firmware, which uses its own radio chip, and the adapter on a board
  without one (a Pico Computer 2, the RP2350pc) or a PC3 whose chip does not answer (In the PC3 firmware, below).

## The release files

usbwifi/release holds what is posted with each release of the firmware for the adapter and for a USB Bluetooth dongle
(tools/release_preflight.py checks them; Peter, 19 December 2026: "add the adapter and Realtek files to the release
assets"): the adapter's firmware, usbwifi_adapter_picow_v0.8.uf2 and usbwifi_adapter_pico2w_v0.8.uf2, with
usbwifi_adapter_LICENCES.txt (the licences of the Pico SDK, TinyUSB, lwIP, Mbed TLS and the CYW43 driver, in full);
Realtek's rtl8761bu_fw.bin and rtl8761bu_config.bin for a TP-Link UB500 or another RTL8761B dongle, unchanged from
linux-firmware's rtl_bt, with LICENCE.rtlwifi-firmware.txt; and SHA256SUMS.txt. All but the adapter's two .uf2 files
and its licence file, which names them, are the Colour Maximite 2's 8.00.00RC5 assets, byte for byte (that release had
v0.5; v0.6, 23 December 2026, ends a scan that a join cut off, after which v0.5 did no other until it lost its power;
v0.8, 30 December 2026: a port can be listened on again at once after the machine restarts (it was refused for two
minutes after a page), a router that vanishes is reported, so that the machine joins it again, no memory for what a
connection sends ends that connection and not the adapter, and a closed connection whose data nobody takes is given up
after 30 s; v0.7 was test builds only). To make the adapter's again after a change to dongle/ or usbwifi_protocol.h,
build dongle/ with the Pico SDK for each board, name the .uf2 after main.c's VERSION, and write SHA256SUMS.txt again:

    cmake -G Ninja -DPICO_BOARD=pico_w -DCMAKE_BUILD_TYPE=Release -S usbwifi/dongle -B build_pico_w
    cmake -G Ninja -DPICO_BOARD=pico2_w -DCMAKE_BUILD_TYPE=Release -S usbwifi/dongle -B build_pico2_w

## Where the work is done

Peter, 18 December 2026: "The issue is more about memory usage on the host, the more we can use [of] the rp2040 the
better". So the Pico W does as much of the network as it can, and the PicoMite keeps only what its own code calls:

| On the Pico W (dongle/) | On the PicoMite (net/USBWiFi.c) |
|---|---|
| The Wi-Fi: joining, WPA2/3, scanning (the CYW43's own firmware) | `OPTION WIFI`, `WEB SCAN`, `MM.INFO(WIFI STATUS)` as before |
| lwIP: IP, ARP, DHCP, DNS, ICMP, TCP and UDP, with TCP's buffers and windows | `tcp_*`, `udp_*`, `raw_*`, `dns_gethostbyname`, `dhcp_*` and the interface: messages to the Pico W |
| TLS (mbedTLS through lwIP's `altcp_tls`): the handshake, the certificates, the records | `altcp_tls_*` and the two mbedTLS calls the WEB commands make: messages to the Pico W |
| | lwIP's buffers (`pbuf`), its timers and `altcp`, with MQTT and TFTP on top, unchanged |

TLS is on the Pico W too (Peter, 18 December 2026: "Move TLS to Pico W"), run at 378 MHz as a WebMite RP2040 can be,
with the CYW43's PIO divided as the WebMite divides it (the gSPI at 40 MHz or less). The PicoMite's altcp_tls_new and
the rest (net/USBWiFi.c) only mark a connection as TLS: it sends the server's name, its certificates (WEB TLS CA) and the
time, and sees the data in clear. A Pico 2 W (the same firmware, built with -DPICO_BOARD=pico2_w) runs at 315 MHz and
does the handshake's arithmetic several times faster; it has about 339 KB of C heap for mbedTLS, the Pico W about 83 KB.

What it frees on the PicoMite: lwIP's packet pool (32 buffers, 49 KB), its TCP segments and reassembly, ARP, DHCP and
the IP layer's code, and mbedTLS (about 130 KB of flash, and the 20-35 KB of heap each TLS connection took). Received
data is held only until the program has taken it, and no more than 8 KB of a connection's at once. With that RAM the
PicoMiteHDMIUSBWEB has the full HDMI framebuffer (153,600 bytes, as the PicoMiteHDMIUSB) and a 180 KB BASIC heap.

Measured on a Pico Computer 2 with a Pico W, 18 December 2026: HTTPS at 260-360 KB/s (letsencrypt.org, BBC News,
Wikipedia, raw.githubusercontent.com, Cloudflare), plain HTTP at 509 KB/s; the PicoMite's C heap peaked at 6 KB.

## In the PC3 firmware

The PicoMitePC3 firmware also runs on the two Pico Computers' relations without the radio chip, the Pico Computer 2
(platform HDMIUSBI2S) and the Olimex RP2350pc (RP2350PC). On those the WiFi half of OPTION RADIO is the adapter, as the
Bluetooth half is a USB dongle (input/USBBluetooth.c), so that each is, in effect, a Pico Computer 3 (Peter, 18 December
2026). A fresh one of either now starts with OPTION RADIO BOTH. On a Pico Computer 3 the chip is used as before, and an
adapter plugged in is not taken. Which board it is comes from the platform (PC3_HAS_CHIP, Hardware_Includes.h): the
chip's pins are never probed on the other two, and the heartbeat stays on GP25.

- **Beside the chip's network.** That firmware has lwIP, mbedTLS and the chip's driver. net/USBWiFi.c is built with
  USBWIFI_DUAL: its stand-ins are named uw_... (net/usbwifi_names.h), and each of the 61 calls they stand in for is a
  --wrap of the linker's that goes to the stand-in or the real one (net/uw_dispatch.c, as the CMM2's), as radioready
  says: 1 the chip, 2 the adapter. net/WiFi.c's wrap of cyw43_arch_poll does the same for the poll.
- **No RAM of its own** (Peter: "use ram that would normally be for the onboard radio ... and not allocate any more
  ram"). Every variable of net/USBWiFi.c is a field of one struct, uw_vars_t (about 7 KB). In HDMIUSBWIFI it is a static;
  in the PC3 firmware it lies over the start of lwIP's PBUF_POOL (49 KB), the pool the chip's frames come in, which
  nothing uses without the chip. usbwifi_take, at the start, starts lwIP and the async context (as the chip's start
  would), takes the pool's entries under the struct off its free list, and lays the struct down; nothing of the adapter's
  touches it before (its USB callbacks wait for radioready 2). The look 5 s after the start is made from the USB task
  (input/USBBluetooth.c's USBTask), as the poll and CheckAbort run from RAM. The firmware's static RAM is to the byte what
  it was. Flash: it fits at the PC3's FLASH_TARGET_OFFSET of 1840 KB with 11.3 KB to spare (the TLS change gave the room;
  Peter had allowed "you can increase the flash offset by 16k").

Tried on a Pico Computer 2 (RP2350B, 5 MB PSRAM) with a Pico W adapter and a TP-Link UB500, 18 December 2026: the
prompt 2.5 s after a restart, the dongle at 3.1 s, the WiFi joined at 16.5 s; WEB SCAN; TLS connections in 0.86-1.1 s;
HTTPS (Wikipedia) at 278 KB/s; TFTP both ways, byte for byte; curl.app 2,000,000 bytes exact; radio.app's BBC Radio 3
at 322 kbit/s through I2S, then through a Bluetooth speaker on the dongle with OPTION AUDIO BLUETOOTH. On a Pico Computer 3 with its chip (19 December 2026) the chip is used as before and an adapter
plugged in is left alone; on a PC3 without its chip the firmware falls back to the adapter; the RP2350pc runs it too.

Two hold-ups found on the way, which held up a Bluetooth speaker on a USB dongle (and anything else fed from the main
loop) during HTTPS: the ACKs and window updates waited for an adapter busy with a TLS handshake (now uw_send_now: sent
only when the last block has gone), and the WEB commands' waits did not feed Bluetooth (now NetYield calls
bt_keyboard_poll on the Bluetooth host builds, core/MMBasic.h).

## In the PicoMite USB RP2350

PICOUSBRP2350 (Peter, 19 December 2026: "I would like the wifi functionality added to the PICOUSBRP2350 build. That will
then cover users who want an LCD rather than hdmi") has WEBUSBRP2350's shape (PICOMITE, PICOMITEWEB and USBKEYBOARD,
with PICOMITEWEBUSB where they meet) and USBWIFI's network, and keeps its own name (PicoMiteUSB), program size (208 KB)
and freedom from PSRAM: it runs on a plain Pico 2. Its options are new (MagicKey 0x6B1D2E94), its flash offset 1280 KB
(1232 before: the network is 34 KB, and DRAW3D, TURTLE and TILEMAP(), which the WiFi builds leave out, were given back
with 23.3 KB more, as was MM.SUPPLY: Peter, 19 December 2026, "Restore them, 1280 KB") and its BASIC heap 336 KB (356 before: the network's 12.4 KB of RAM and the WiFi
builds' C heap of 0x2800). PICOMITEUSBWIFI now marks only what is HDMIUSBWIFI's own (the Pico Computer's set-up at the
first boot, its PSRAM probe). Not yet run on a board.

## The USB

The Pico W is a USB network card (CDC-NCM, usbwifi_protocol.h): its NCM transfer blocks carry Ethernet frames, and the
PicoMite's host driver (net/USBWiFi.c) and TinyUSB's device side take care of packing and of short packets. The frames
are not IP: each is one message of the socket protocol below, with EtherType 0x88B5 (IEEE's "local experimental"), at
most 1500 bytes of message. Joining, scanning and the link's status are vendor requests on endpoint 0, as they were.

Every message: `type` (1 byte), `sock` (1 byte), then its own fields, little-endian. `sock` is the PicoMite's number for
the connection, 1 to 31; a connection the Pico W accepts for a listener is given one by the Pico W, 128 to 159.

### PicoMite to Pico W

| type | name | fields | |
|---|---|---|---|
| 0x01 | TCP_CONNECT | ip[4], port[2], tls[1], utc[8], server name | connect; TCP_CONNECTED or TCP_ERR follows. tls: 0 plain, or the TLS config (1-7); utc: the PicoMite's clock, for the certificates' dates; the name for SNI and the check |
| 0x02 | TCP_LISTEN | port[2], backlog[1] | listen; TCP_ACCEPT for each connection |
| 0x03 | TCP_WRITE | data | queued and sent (the PicoMite never writes more than the credit TCP_SENT gives it back) |
| 0x04 | TCP_RECVED | len[2] | the program has taken len bytes: the window opens again, and more is sent |
| 0x05 | TCP_CLOSE | | close (the Pico W finishes sending first) |
| 0x06 | TCP_ABORT | | reset |
| 0x10 | UDP_OPEN | port[2], flags[1] | bind (port 0: any); flags bit 0: broadcast allowed |
| 0x11 | UDP_SENDTO | ip[4], port[2], data | |
| 0x12 | UDP_CLOSE | | |
| 0x18 | RAW_OPEN | proto[1] | (ICMP, for WEB PING) |
| 0x19 | RAW_SENDTO | ip[4], data | the IP payload (the ICMP message) |
| 0x1A | RAW_CLOSE | | |
| 0x20 | DNS | name (nul-terminated) | sock is the request's number; DNS_RESULT follows |
| 0x21 | IP_CONFIG | ip[4], mask[4], gw[4], dns[4] | all zero: DHCP |
| 0x22 | HOSTNAME | name | |
| 0x23 | RESET | epoch[1] | every socket closed: the PicoMite has started again. The Pico W's queue starts again too, its frames marked with this epoch |
| 0x24 | TLS_CA | flags[1], data | a TLS config (sock 1-7) made from certificates (PEM or DER), sent in pieces: flags 1 first, 2 last; none: no check. Each PEM certificate is parsed as soon as it has all come. TLS_CA_RESULT follows the last |
| 0x25 | TLS_FREE | | |
| 0x26 | TLS_AUTH | mode[1] | mbedTLS's authmode for the config (2: the certificate must check, as after WEB TLS CA) |
| 0x27 | ACK | ack[4], flags[1], epoch[1] | the Pico W's messages taken up to ack (see Frames below); flags 1: send them again from ack |

### Pico W to PicoMite

| type | name | fields | |
|---|---|---|---|
| 0x81 | TCP_CONNECTED | local_port[2], sndbuf[2] | sndbuf: the credit for TCP_WRITE |
| 0x82 | TCP_ACCEPT | listener[1], ip[4], port[2], local_port[2], sndbuf[2] | sock: the new connection's |
| 0x83 | TCP_DATA | data | |
| 0x84 | TCP_SENT | len[2] | len bytes taken by lwIP: credit back |
| 0x85 | TCP_FIN | | the other end has closed |
| 0x86 | TCP_ERR | err[1] (lwIP's err_t) | the connection has gone |
| 0x90 | UDP_DATA | ip[4], port[2], data | |
| 0x98 | RAW_DATA | ip[4], data | the whole IP packet, as lwIP's raw receive gives it |
| 0xA0 | DNS_RESULT | ok[1], ip[4] | |
| 0xA1 | NETIF | up[1], ip[4], mask[4], gw[4], dns[4] | when the address changes (DHCP) |
| 0xA2 | TLS_CA_RESULT | ok[1] | the certificates were taken, or not |

### Flow control

- To the Pico W: TCP_CONNECTED gives the credit for writes (TCP_SND_BUF), and each TCP_SENT gives back what lwIP has
  taken: over TLS, once mbedTLS has made it a record and TCP has room for it. The PicoMite's `tcp_sndbuf()` is that
  credit, as lwIP's would be.
- From the Pico W: the Pico W opens its window (`altcp_recved`) only when the PicoMite's program has taken the data
  (TCP_RECVED). Of the window (16 x 1460 bytes: a whole TLS record) no more than 8 KB is sent to the PicoMite before
  its program has read it, as unread data there is in the C heap, which is small with the full HDMI framebuffer; the
  rest waits on the Pico W.
- The Pico W never drops a message for the PicoMite: it waits for room in its NTBs, and keeps each until it is
  acknowledged.

### Frames from the Pico W

Each message from the Pico W goes in its frame as seq[4], epoch[1], the message, crc[4] (usbwifi_protocol.h). seq is the
message's place in the Pico W's queue in bytes (each message takes 2 + its length), the epoch the PicoMite's last RESET's
(0 after the Pico W starts or the PicoMite goes), and the CRC is Ethernet's CRC-32 of all before it.

The PicoMite takes a message only if its CRC is right, its epoch is the current one and its seq is the next it expects.
It acknowledges what it has taken every millisecond (ACK), and asks for the rest again (ACK with flags 1) as soon as one is
wrong or missing, once for each place and again 20 ms on. The Pico W keeps every message until it is acknowledged, sends
again from the place asked for, and sends again all it has not had acknowledged after 250 ms.

Why (18 December 2026): the data in an NTB was sometimes wrong, with a data toggle error on the PicoMite's console
([USB DATA_SEQ n @182]), and curl.app's TLS refused a record ("Verification of the message MAC failed"). The cause was
TinyUSB's host driver on the RP2350: a short packet or ZLP that ends a double-buffered IN drops whatever the other buffer
has already taken, and the Pico W sends its next NTB straight after, so that NTB's first 64 bytes (its header) were lost
and the toggle left wrong. Host INs are now single-buffered on the RP2350 (rp2040_usb.c, in the private TinyUSB copy this
build uses: not yet in the shared one). An NTB has no check of its own, so the frames' CRC, numbering and resending stay
as well: they keep the link right whatever the USB does, on any host, a Colour Maximite 2's included. TinyUSB's interrupt
path is in RAM on both sides (PICO_RP2040_USB_FAST_IRQ), and the PicoMite no longer polls the notification endpoint (the
link comes from the status).

The other way, each block the host sends ends with a filler frame of 14 bytes, which the adapter ignores (it takes only
frames of more than 14 bytes). The adapter's TinyUSB (class/net/ncm_device.c) puts a received block back in its free
list as soon as it has handed over the block's last frame, before the adapter has acted on it. With two receive blocks,
the host's next block but one could be written over a message while the adapter was still reading it. A Colour Maximite
2 hit this on 18 December 2026 (usbwifi/CMM2_Plan.md, section 8): a TLS connection's port was read as 256, the ACK sent
after it. With the filler, a message is never a block's last frame, so its block is kept until the adapter is done.

Measured after (18 December 2026, PicoMiteHDMIUSBWEB with 8 MB PSRAM on GP47, Pico W at 378 MHz): curl.app fetched 226 KB,
1.38 MB and 2,000,000 bytes over HTTPS exactly, radio.app played BBC Radio 3 (AAC 320 kbit/s HLS), and no frame was bad
or missing; WEB downloads at 416 KB/s (HTTP) and 368-376 KB/s (HTTPS, TLS on the Pico W).

With a Pico 2 W (the same firmware for pico2_w, 315 MHz, first run 18 December 2026): joined at once, curl.app's 2,000,000
bytes exact, Radio 3, no frame bad or missing; WEB HTTPS (TLS on the adapter) 427-440 KB/s (Cloudflare, BBC News), plain
HTTP 460 KB/s; WEB OPEN TLS CLIENT, DNS and handshake included, 0.50 s (github.com) to 0.86 s (en.wikipedia.org).

On the original Pico Computer (a Pico 2: RP2350A, 4 MB flash, no PSRAM; first run 18 December 2026, the Pico 2 W as its
adapter): a fresh board set itself up as PICO COMPUTER (console GP8/GP9, SD card, PWM audio, RTC) with the full HDMI at
640x480, and 177 KB of BASIC heap; joined at once; HTTP 464 KB/s, HTTPS 301-448 KB/s, TLS connect 0.48-0.80 s, the C heap
at most 5.2 KB; TFTP 256 KB at 147 KB/s; RUN of a .app refused ("Loadable programs need PSRAM, enabled with OPTION PSRAM
PIN"); the adapter restarted by its watchdog: joined again within 9 s.

### The adapter going and coming back

When the adapter goes (unplugged, restarted, or its power lost), the PicoMite ends every TCP connection that was open on
it with an error (the program's error callback, ERR_ABRT: a program's next WEB command says "WIFI not connected" until the
link is back), answers a DNS question that was waiting with no address, and puts the link down. It keeps its listeners
and its UDP and raw sockets (WEB TCP SERVER, TFTP, ping), which it set up at the start.

When an adapter comes back (the same one or another), the PicoMite sets it up again as the last was: a RESET with a new
epoch, the host name, the kept sockets under their numbers, the network it last joined (not one it left), a static
address once the link is up, and the TLS configurations without certificates. Those with certificates (WEB TLS CA) cannot
be made again, as their text is not kept: WEB's next TLS connection says "Run WEB TLS CA again: the Wi-Fi adapter has
started again". Tested 18 December 2026 with a Pico 2 W reset by its watchdog (all of the chip, so its USB let go): the
link was back in under 8 s, then NTP, HTTPS and TFTP worked, and a download that was running ended with its bytes so far.

A reset that leaves the adapter's USB controller as it was (a debugger's reset of the processors only) is not seen as
the adapter going: the PicoMite then talks to an adapter that has forgotten it until the USB is reset.

An adapter that hangs restarts itself: its firmware (from v0.5, 18 December 2026) runs a hardware watchdog of 8 s, fed once a
pass of the main loop (the longest pass, a TLS handshake's arithmetic or the radio started again, takes a second or two).
The SDK's watchdog resets all of the chip but its oscillators, the USB included, so the PicoMite sees the adapter go and
come back. Its scratch register 0 counts these restarts (4 to 7 are the SDK's and the boot ROM's). Tested on the Pico 2 W
by pointing its core 0 at a branch to itself: the PicoMite lost the adapter after about 10 s and was joined again within
22 s, and the count went up by one.
