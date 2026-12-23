# The USB Wi-Fi adapter on the Colour Maximite 2 G1 and G2: a plan

18 December 2026. Peter: "when we are happy with this, the next stage will be to extend the use of the dongle to the
cmm2 g1 and g2 to make them almost equivalent to a G3", then "Then plan the work for the CMM2. The single firmware should
be able to cope with the cyw43 dongle or the new rp2040 dongle for the G1 and G2 automatically checking which if any is
connected on boot."

Peter's decisions, the same day (section 7): C1 "We don't want to re-open the Pico firmware so the frames issue should be
decided based on that"; C2 "which ever is easiest to code"; C3 "don't wait but set a timer for say 5 seconds and
re-evaluate then"; C4 "For the G1 and G2 bluetooth will only come from add on module or UB500. No bluetooth via the Pico
dongle"; C5 "as most efficient"; C6 "there is a cmm1/st-link with the dongle plugged in on com65". The plan below is
revised for them: **sockets, not frames** (sections 1, 3 and 4.2-4.4).

Built and tested on the G1 the same day (section 8), in a worktree of its own (D:\Dropbox\VSCode-STM32\CMM2V1.5-usbwifi,
branch usb-wifi, made from usb-bt-dongle), not in the CMM2 firmware session's checkout. Nothing is committed yet.

## 1. The answer in short

- One CMM2 firmware, as now, that at start-up finds which Wi-Fi it has: the RM2 module on a G3 V1.2's board, the CYW43
  add-on module on the connector (the "cyw43 dongle"), the USB Wi-Fi adapter (a Pico W or Pico 2 W running
  usbwifi/dongle), or none; and takes a USB adapter that is plugged in later too.
- The adapter's firmware is not changed (C1): the CMM2 talks to it as the PicoMite does, in its socket messages
  (protocol 4: TCP/IP and TLS on the adapter, the messages numbered and checked). The CMM2 keeps its own lwIP and mbedTLS
  for the module; each lwIP and TLS call the network code makes is wrapped at link time and goes to the real one, or to
  the PicoMite's stand-in for it (net/USBWiFi.c), by which Wi-Fi was found. So both live in one firmware.
- Bluetooth on a G1 or G2 comes from the add-on module, or from a USB Bluetooth dongle (the UB500 port,
  usb-bluetooth-dongle/cmm2.patch) on a hub beside the adapter. With the adapter and a UB500, a G1 or G2 has Wi-Fi and
  Bluetooth as a G3 does.

## 2. How the CMM2 stands (read from CMM2V1.5, 18 December 2026)

- **Boards**: `getVersion` (main.c) reads straps: PF9 high on a G1, low on a G2 and G3; PF6 low as well on a G3 V1.2,
  whose RM2 module is on the board (`RM2OnBoard`, on SPI6). `G1Hardware` sets the clocks (400 or 480 MHz).
- **The add-on module**: SPI2 on the connector (PB13 SCK, PB15 the data line, PI3 CS, PI8 WL_ON: connector pins 32,
  33, 38 and 40), gSPI in half-duplex, polled (Src/net/cyw43_bus_cmm2.c). Tested on a G3 and a G1, 27-28 November 2026
  (curl's 8 MB downloads, 512 MB clean at 24 MHz).
- **The start** (Src/net/WebMite_cmm2.c, `WebStart`): with OPTION WIFI set and OPTION RADIO's Wi-Fi half on, one
  `cyw43_arch_init_with_country`; with no answer to the gSPI test read, "WiFi module not found", the network block back
  in the heap, SPI2 off and the four pins free (a G3 V1.2 without its module: OPTION RADIO NONE saved).
- **The network code**: the PicoMite's own (Src/net/picomite), on a full lwIP and mbedTLS on the CMM2, in a 128 KB
  network block (the SDRAM below the executable window on a G2 or G3; the top of the display memory on a G1).
  `cyw43_cb_process_ethernet` is already wrapped at link time (`--wrap`).
- **Bluetooth**: BTstack over the module's CYW43 (Src/net/bt). The UB500 port (USB, btstack's own USB transport) is a
  patch, tested on the G3 (radio to a speaker, the dongle unplugged and back, a keyboard), not yet merged.
- **USB host**: TinyUSB 0.21, DWC2 in slave mode on OTG_FS (full speed), polled from routinechecks every OPTION
  USBPOLLING ms (2 by default). Not yet merged: the re-arm and channel-race fixes of hcd_dwc2.c
  (usb-wifi-dongle/cmm2_hcd_dwc2_fixes_v8dev.patch, tested on the G3) and the bulk-IN NAK pacing (in cmm2.patch).

## 3. Sockets on the CMM2, both paths in one firmware (C1)

The frame mode first planned here would have meant changing the adapter's firmware; Peter's C1 rules that out. So the
CMM2 speaks the adapter's protocol 4 as the PicoMite does, with its host side (net/USBWiFi.c) ported. What that needs:
- **Two implementations of lwIP's API in one link.** The module needs lwIP's own tcp_*, udp_*, raw_*, dns_*, dhcp_* and
  mbedTLS (altcp_tls); the adapter needs the stand-ins that turn those calls into messages. The stand-ins are compiled
  under other names (uw_tcp_new, ...) and each call from outside lwIP is wrapped (`--wrap=tcp_new` and the rest, as
  `cyw43_cb_process_ethernet` already is): `__wrap_tcp_new` calls `uw_tcp_new` when the Wi-Fi is the adapter, and
  `__real_tcp_new` otherwise. Only one is ever in use (the one found at the start), so a single flag decides, and pcbs
  never pass from one to the other. lwIP's own core still runs (its timers), idle with the adapter.
- **Calls inside lwIP** between its own files are wrapped too (`--wrap` changes every reference from another object);
  with the adapter they are never made, as no frame reaches lwIP's core, and with the module they go straight through.
- **TLS** on the adapter (protocol 4) with it, mbedTLS on the CMM2 with the module: altcp_tls_* and the two mbedTLS calls
  the network code makes are wrapped the same way.
- **The radio's calls** (cyw43_arch_*, cyw43_wifi_*: joining, scanning, the link's status) likewise.
- What the adapter cannot carry is not used with it: Bluetooth (C4).

Why not frames on the adapter's side after all: the CMM2 would keep one lwIP, but the adapter's firmware would need a new
mode (C1). Sockets cost the CMM2 a little flash (the stand-ins, about 30 KB) and give it the numbered, checked link the
PicoMite already has.

## 4. The work

### 4.1 First: the CMM2's USB host (with the CMM2 firmware session)

1. Merge the hcd_dwc2.c fixes (an IN asked for again only after a whole packet; the channel allocation with the USB
   interrupt masked; a packet that does not fit dropped), tested on the G3, 18 December.
2. Merge the bulk-IN NAK pacing from the UB500 patch, and use it for the adapter's bulk IN, which is armed all the time
   (without it each NAK is two interrupts, every few microseconds: the review's finding 3).
3. Merge the UB500 port itself (Bluetooth over USB), so that Bluetooth can come from either source (4.5).

### 4.2 The adapter: unchanged (C1)

Protocol 4 as it is, v0.5 (the watchdog) on a Pico W or Pico 2 W: built for both already, so putting v0.5 on the Pico W
is a flash, not a change.

### 4.3 The CMM2's adapter driver (sockets)

1. net/USBWiFi.c ported to the CMM2: its TinyUSB application class driver (the adapter's set-up: SET_INTERFACE, the MAC
   string, INFO; NTBs in and out, padded; STATUS and RESULTS in the background), the numbered and checked messages
   (protocol 4), the stand-ins for tcp_*, udp_*, raw_*, dns_*, dhcp_*, netif_set_addr, altcp_tls_* and the cyw43 calls,
   and the adapter's going and coming back (connections ended, then the same set-up and the last network joined again).
2. The stand-ins under their own names, and a `__wrap_` for each lwIP, TLS and radio entry point the network code
   calls, choosing by one flag (the Wi-Fi found: module, board, adapter or none).
3. Everything from the main loop (routinechecks, as the module's poll), never from the USB interrupt.

### 4.4 Finding which Wi-Fi there is (C2, C3)

At `WebStart`, with OPTION WIFI set:
1. A G3 V1.2 (`RM2OnBoard`): its module, as now.
2. Otherwise the add-on module, as now: the gSPI test read. Found: the module. (C2: the module first is the easiest, as
   it leaves today's start as it is.)
3. Otherwise a USB adapter already set up: the adapter.
4. Otherwise no wait (C3): the start goes on, the four connector pins freed as now, and a timer set for 5 s. When it runs
   out (from routinechecks), an adapter set up by then is taken and joined to OPTION WIFI's network ("WiFi on the USB
   adapter"); none: "WiFi not found", as "WiFi module not found" is today.

MM.INFO(WIFI ADAPTER) (or similar) could say which: "MODULE", "USB", "BOARD" or "NONE".

### 4.5 Bluetooth's source

On a G1 or G2 (C4): OPTION RADIO's Bluetooth half from the add-on module when there is one, otherwise from a USB
Bluetooth dongle (the UB500 port) when one is there; never from the adapter. A G1 or G2 with the adapter and a UB500 on a hub
then has both, as a G3 has.

### 4.6 Documents

The User Manual (OPTION WIFI, the adapters a CMM2 takes, a hub for an adapter beside a keyboard), the App User Guide
where the programs say which Wi-Fi they need, and usbwifi/README.md (the CMM2 as a second host).

## 5. What to watch

- **Speed**: OTG_FS is 12 Mbit/s; NCM gives up to about 1 MB/s, but an NTB is asked for again only when routinechecks
  runs `tuh_task` (every OPTION USBPOLLING ms), which caps it near 1 MB/s at 2 ms. The add-on module does about
  1.7 MB/s. OPTION USBPOLLING 1 would help, if the rest of the system allows.
- **One USB socket**: a G1 or G2 needs a hub for the adapter beside a keyboard (and a UB500). The adapter takes up to a few
  hundred mA at 5 V from it while its radio sends: a powered hub is safer.
- **Pins**: the module's check drives connector pins 32, 33, 38 and 40 (pin 40 is also the factory reset pin at
  power-up). Looking for the adapter first means a board with an adapter never drives them.
- **Memory**: the adapter's driver adds two NTB buffers (4 KB), the stand-ins' state and about 30 KB of flash; lwIP's
  block is as now (with the adapter, received data waits in it until the program reads it).
- **The G1**: its network block is the top of its display memory, lent while the network runs (WebLend, WebGiveBack);
  nothing changes there, but the G1 is where to test first.
- **The radio app and the loader's network services** run over lwIP as they do with the module: nothing of them
  changes.

## 6. Tests

On a G1 (COM65) and a G2, with a Pico W and a Pico 2 W as adapters, the add-on module, a hub, a keyboard and a UB500;
the G3 for regression; each board only with the CMM2 firmware session's leave:
1. Each start: module only, adapter only, both, none; an adapter plugged in a minute after the start; an adapter
   unplugged and back, and restarted by its watchdog.
2. WEB SCAN, joining, MM.INFO(WIFI STATUS), DHCP and a static address, NTP, ping.
3. HTTP and HTTPS downloads (curl.app, WEB TCP CLIENT), checked to the byte, and their speed against the module's.
4. The radio app on BBC Radio 3 (HLS), and GIT; the web server and TFTP.
5. Bluetooth from a UB500 beside the adapter (a speaker, a keyboard) at the same time as the Wi-Fi.
6. The G3 (on-board module) unchanged.

## 7. Decisions (answered 18 December 2026: see the top)

- **C1** Frames on the CMM2 (as here), or sockets (the PicoMite's protocol, which would mean a second firmware or a
  rewrite of the module's path onto it)?
- **C2** With both an adapter and a module, which wins: the module (faster, no USB bandwidth), the adapter, or an
  option (OPTION WIFI ADAPTER MODULE | USB | AUTO)?
- **C3** At start-up, wait for an adapter that is still enumerating (a second or two, only with OPTION WIFI set and no
  module), or never wait and let it start the Wi-Fi when it comes?
- **C4** Bluetooth's source as in 4.5 (module first, then a UB500), and the UB500 port merged with this work?
- **C5** The order: the CMM2's USB host fixes first (4.1), then the CMM2's driver (4.3-4.4)?
- **C6** Which boards: the G1 on COM65 and which G2, and when the CMM2 firmware session can spare them?

## 8. Done and measured (18 December 2026)

Built in CMM2V1.5-usbwifi, from branch usb-bt-dongle (the UB500 port), with the DWC2 host fixes (4.1) in it:
- Src/net/USBWiFi_cmm2.c: the PicoMite's net/USBWiFi.c with only the platform's details changed (the clock, USBTask,
  lwIP's core and timers the CMM2's own). Its stand-ins are named uw_... by Inc/net/usbwifi_names.h.
- Src/net/uw_dispatch.c and 62 `--wrap`s in CMakeLists.txt: each lwIP, TLS and radio call goes to uw_... when
  WifiOnAdapter is set, otherwise to the real one.
- WebStart (Src/net/WebMite_cmm2.c): the module is looked for first, as before (C2). With none answering, an adapter
  already set up is taken; otherwise it is looked for again 5 s later from WebPoll (C3). Then "WiFi on the USB adapter",
  or "WiFi not found". The adapter is the third class driver in Src/USBXInput.c, and USBKeyboard.c no longer calls it
  "not supported".
- Text +9.6 KB, bss +7 KB. Firmware: usb-wifi-dongle/CMM2-G1_usbwifi_v1.elf.

**A fault found, mended on the host (C1)**: every other HTTPS connection hung for 18 s and then failed. The adapter had
connected to port 256, not 443, and BBC News answered "400 Bad Request". The cause is the adapter's TinyUSB
(class/net/ncm_device.c): it puts a received block back in its free list as soon as it has handed over the block's last
frame, before the adapter has acted on it. With two receive blocks, the host's next block but one (an ACK, sent every
millisecond) could land on the message while it was still being read. 256 is the ACK's flags byte (0) and epoch byte (1)
read as the port. The host now ends every block with a 14-byte filler frame, which the adapter ignores (it takes only
frames of more than 14 bytes). The message is then never a block's last frame, so its block is kept until the adapter
is done with it. The same change is in the PicoMite's net/USBWiFi.c (built, not yet run on a PicoMite). The adapter's
firmware is unchanged.

Measured on the G1 (COM65, 400 MHz, no module) with the Pico 2 W adapter (v0.5):
- Start: "WiFi module not found", the adapter found at the 5 s look, joined. With the adapter held halted, "WiFi not
  found" 5 s later.
- HTTPS (WEB TCP CLIENT STREAM, TLS on the adapter): Cloudflare 2 MB at 439 KB/s; 1 MB 415-467 KB/s; BBC News
  1,062,330 bytes at 454-466 KB/s. TLS open 0.47-0.68 s. Six runs back to back: all good.
- curl.app: 2,000,000 bytes exact over HTTPS to the card, 344-356 KB/s.
- radio.app: BBC Radio 3 (AAC 48 kHz stereo, 323 kbit/s HLS) for 60 s.
- TFTP: 256 KB in at 146 KB/s and back out at 140-149 KB/s, identical. Telnet console: works.
- No bad or missing frames, no send errors; the adapter sent nothing again over the downloads after the fix.
- The adapter restarted (watchdog, by its probe): ping answered at 4.6 s and the G1's Telnet at 5.1 s, without anything
  typed. TLS worked again at once (a configuration without certificates is sent again).

More on the G1, the same afternoon (Peter: "CMM2 tests first"):
- WEB SCAN (3 networks), WEB NTP (the clock within 2 s of the PC's), WEB PING (8.8.8.8 4/4 at 10 ms, the router 2.5
  ms), MM.INFO(WIFI STATUS) 1 and (TCPIP STATUS) 3.
- GIT CLONE "octocat/Spoon-Knife" (3 files in 1.96 s, its certificate checked against A:/git/cacert.pem), GIT LOG.
- WEB TLS CA with that GitHub-only bundle: BBC refused (TLS client error -15), api.github.com accepted; the check
  is the adapter's.
- The web server: a page, and files sent from the G1 to the PC: 2 MB at 800-810 KB/s, 256 KB five times identical at
  706-757 KB/s.
- An adapter that comes after "WiFi not found" (held halted by its probe during the start, then reset): the driver
  sets it up quietly, the Wi-Fi stays off ("WiFi radio not running") until the next start, as C3 has it.

Also in the worktree: WEB TFTP GET and PUT, the PicoMite's TFTP client (its commit 4011400, net/MMtftpclient.c),
ported by tools/port_net.py's rules plus one for the CMM2 (a GET's ".part" file named from the path with its drive:
the CMM2's drives are all FatFS), shims in Inc/net/WebMite_cmm2.h, and its stop in NetErrorRelease (an error) and
WebClearIO (RUN, NEW). Tested on the G1 through the adapter against a Python RFC 1350 server on the PC: 0, 512,
256 KB and 1 MB both ways byte-exact (1 MB in 8.7-8.9 s); default names; ASCII both ways; 15% packet loss both ways;
the errors ("TFTP server error: File not found", "tftp dns request failed", "TFTP timeout" at 14 s, a missing local
file, syntax); Ctrl-C (the server told, an existing file kept, no ".part" left); ON ERROR SKIP; the G1's own server
serving 1 MB at the same time; 40 transfers in a program, no memory lost. In the manual's File Transfer section.
Firmware: usb-wifi-dongle/CMM2-G1_usbwifi_v2_tftpclient.elf.

A G2 and the G3, the same evening (Peter: "there is also a g2 replacing the g1"; "flash the g3 ... and check the new code
hasn't done any damage"):
- The G2 (console COM58 at 460800, ST-Link of a Nucleo-F446RE) was on 7.00.00b1. This build was written as an
  upgrade is, sector 7 of bank 2 left alone: the first start moved its options (OPTION BAUDRATE 460800, USBKEYBOARD).
  With OPTION WIFI (typed by Peter): "WiFi module not found", the adapter at the 5 s look, joined; HTTPS 422-465 KB/s,
  WEB PING, WEB NTP.
- A module and the adapter together on the G2 (Peter's test): the SPI module takes precedence and works.
- The G3 (its own RM2 module; OPTION WIFI set): joined through the module, its USB serial adapter, Bluetooth dongle and
  touch panel all there; HTTPS 860-890 KB/s; WEB PING, WEB NTP.
- TFTP between them, each the other's server, every copy byte-exact: the G2 (adapter) got 1 MB from the G3 in 11.3 s
  and put 256 KB in 3.8 s; the G3 (module) got 1 MB from the G2 in 12.1 s and put 256 KB in 3.6 s.
- An HTTPS download through the module came up short (2 MB requested: 1.91-1.93 MB arrived). The G3's firmware from
  before this work does the same (1.91-1.98 MB). It is WEB TCP CLIENT STREAM's ring, the PicoMite's MMTCPclient.c:
  full, it overwrites the oldest data and still opens the TCP window, so a 64 KB ring overflows at the module's 880
  KB/s; with a 512 KB ring every byte arrived (2,001,302 three times, BBC 1,063,252). Not changed here: a fix (holding
  the window shut while the ring is full) would be the PicoMite's, taken by port_net.py.

The Pico W (RP2040) as the adapter, on the G2 (Peter: "We should check the cmm2 with the rp2040 dongle"): updated
from 0.4 to 0.5 by its probe (its flash saved first: usb-wifi-dongle/PicoW_flash_20261218_before_v05.bin). HTTPS 2 MB at
417-430 KB/s (its TLS handshake 0.68 s), BBC News 1.06 MB at 329 KB/s, curl.app 2,000,000 bytes exact at 320 KB/s, TFTP
with the G3 both ways byte-exact, PING and NTP. Restarted by its watchdog: back in 4.8 s, silently. After openocd's
reset at the end of programming (the cores reset while the USB stays attached), the G2 did not take it again until
CPU RESTART, even through a later watchdog reset of the adapter: a debugger's reset only, but a wedge of the CMM2's
USB host to watch for.

Not yet done: a UB500 beside the adapter; a static address (OPTION WIFI with the password).
