# An internet radio and podcast player for the PicoMite and the Colour Maximite 2: a design study

*6 December 2026. Whether one loadable program (`radio.app`) can play today's internet radio stations and podcasts on
both machines, what it has to handle, which decoders it should carry, and what it would cost. Written as a study,
with nothing built; what was then built and measured, on 6 and 7 December, is in its own section near the end.*

*Peter's terms (6 Dec): one app for both platforms if possible; every transport in current use; the firmware's
codecs or the app's own; podcasts downloaded and played as well.*

## The answer in brief

- **Yes, on both, from one source tree.** `radio.app` is practical on:
  - the **Colour Maximite 2**, G1, G2 and G3, with the Wi-Fi module;
  - the **PicoMitePC3** firmware (PicoComputer 3, PicoComputer 2, Olimex RP2350pc) and the **PicoMitePicoCalc**
    firmware, the two PicoMite builds that have both loadable programs and Wi-Fi.
- **No firmware change is needed on either.** Everything the app needs is in the services programs have today:
  sockets and DNS, the 44.1 kHz sound stream, files, the screen and the keys. The two service tables have the same
  names, so the app is one set of C sources built twice, as curl is.
- **The app should carry its own decoders,** not use the firmware's:
  - The firmware's decoders (MP3, FLAC, WAV) cannot be called by a program, read only from files, and cover 69% of
    stations but none of the BBC's national ones.
  - The firmware's MP3 decoder is 13 KB of code. The app compiles the same `dr_mp3.h`, so nothing is saved by
    sharing the firmware's copy.
  - AAC with SBR (HE-AAC) is needed for one station in seven and for the BBC, and the firmware has no AAC at all.
- **What it has to play,** measured on 6 Dec from the 67,207 working stations in the radio-browser directory and a
  probe of 900 of them:
  - Codecs: MP3 69%, AAC 27% (60% of it HE-AAC), Ogg (Vorbis, Opus, FLAC) under 1%.
  - Transports: plain HTTP or HTTPS streams 94%, HLS 6%. Nothing else is in use: no MMS, RTSP, RTMP or DASH
    address is in the directory.
  - HTTPS on 72% of stations. TLS 1.2 is enough for 99% of the servers.
- **The transport is already ported:** libcurl, mbedTLS and zlib run on both machines as `curl.app`, with a socket
  layer the radio reuses. They handle HTTPS, redirects, chunked transfers, compressed feeds and resumed downloads.
- **Podcasts fit the same engine.** All of the UK's top 100 podcasts are MP3 files behind HTTPS redirects, found
  through an RSS feed. An episode downloads to the card 8 to 20 times faster than it plays, so it can be played
  while it downloads.
- **The processor is enough on all of them.** On a Pico 2 (the same RP2350), the BackgroundAudio library measures
  MP3 and AAC at about 23 MHz of processor and HE-AAC at about 66 MHz. A PicoComputer 3 runs at 315 MHz, a PicoCalc
  at 436 MHz and a CMM2's faster M7 at 400 or 480 MHz. The same library plays an HE-AAC web station on a Pico 2 W.
- **The one thing to measure before committing** is what running from the PSRAM costs on the PicoComputer 3, which
  has only about 90 KB of fast memory for a program. Other apps lose between a quarter and a half of their speed
  there, which HE-AAC can afford. Step 1 of the plan is that measurement, on the real decoders.
- **Limits that cannot be designed away:**
  - Sound from a program does not reach a Bluetooth speaker on either machine today (a firmware change, optional).
  - The radio plays only while the app runs: a program owns the machine, so there is no radio behind a BASIC
    program.
  - On the PicoMite it needs OPTION AUDIO set to PWM, an SPI DAC or I2S; a VS1053 is refused.

## What a program has

| | PicoMitePC3 | PicoMitePicoCalc | CMM2 G1 | CMM2 G2 and G3 |
|---|---|---|---|---|
| Processor | RP2350B, 315 MHz at 640x480 (252 to 504) | RP2350B, 436 MHz fixed | STM32H743, 400 MHz | STM32H743, 480 MHz |
| Program memory | The PSRAM heap, 5.5 MB less what BASIC holds | The same | The heap's largest free run, about 4.2 MB | 8 MB of its own |
| Fast memory for hot code | About 90 KB of SRAM heap, shared with the stack and the sound's 8 KB (55.5 KB at 720x576) | About 200 KB | None | 512 KB of AXI RAM and 24 KB of ITCM |
| Code speed elsewhere | From PSRAM through a 16 KB cache shared with data | The same | From SDRAM, as fast as flash | The same |
| Sound for a program | 16-bit stereo at 44.1 kHz, 1024-frame buffers, to PWM, an SPI DAC or I2S | The same, to PWM | The same, to the DACs | The DACs, and HDMI on a G3 |
| Network | 8 TCP/UDP handles and DNS, IPv4, no TLS service | The same | The same | The same |
| Network speed measured | 400 to 500 KB/s HTTP, 300 KB/s HTTPS (curl to the card) | Not measured | As the G3, on a slower SPI clock | 2.36 MB/s TCP, 1.14 MB/s HTTPS |
| TLS handshake measured | 1.7 s to a new HTTPS site, all told | Not measured | Not measured | 0.13 to 0.24 s, plus the CA bundle |

Points that shape the app:

- **Builds without it.** The PicoMiteHDMIUSB has loadable programs but no Wi-Fi. The WebMite builds (WEB,
  WEBRP2350, HDMIWEB) have Wi-Fi but no loadable programs. Those have BASIC's own route instead (Prior art, below).
- **The sound stream is fixed at 44.1 kHz** on both machines, and is not exactly 44,100 Hz: a G3 runs at
  44,117.6 Hz, locked to its HDMI audio, and the PicoMite's PWM at about 44,102 to 44,105 Hz. `audio_start` returns
  the rate. The firmware's own PLAY changes the output's rate to suit the file; a program cannot. So the app
  resamples everything (The engine, below).
- **`fill` runs in an interrupt** and may call no service. It only copies from a ring of decoded sound. All
  decoding is done in the main loop.
- **The network moves only when it is pumped:** `net_poll` every few milliseconds. On the CMM2 the firmware pumps
  it for a program that has not done so for 5 ms. curl's socket layer already pumps every 250 us while it waits.
- **TLS is the app's own** on both, as in curl and MicroPython. The CA bundle (`cacert.pem`, 200 KB, about 300 KB
  parsed) is read from the card once.
- **A G1 keeps its network** for a plain program. Only a `--vram` program loses it, and the radio is not one.
- **The clock must be right** for certificates to be checked: WEB NTP or an RTC.
- **Bluetooth:** both firmwares send PLAY's sound to a Bluetooth speaker, and both leave a program's stream out
  (`AppSoundStart` returns -1 on the PicoMite; "is not heard" on the CMM2).
- **The radio module's two jobs.** On the PC3 a TFTP transfer fell to 40 KB/s with Bluetooth merely enabled
  (PC3_All_In_Build_Design_Review.md). A 128 kbit/s station needs 16 KB/s and a 320 kbit/s one 40 KB/s, so Wi-Fi
  radio to a Bluetooth speaker would be marginal there even with the firmware change.

## What today's radio asks for

All figures were taken on 6 December 2026 from the PC.

### The stations

From the radio-browser directory (radio-browser.info, a free community database that most open-source radios use),
every station it lists as working:

| What | Figure | What it means here |
|---|---|---|
| Working stations | 67,207 | The directory is the app's station search |
| Codec | MP3 69.2%, AAC+ 14.1%, AAC 13.2%, unknown 2.5%, Ogg 0.7%, FLAC 6 stations | MP3 and AAC are the two that matter |
| By listeners' clicks | MP3 69%, AAC 15%, AAC+ 11%, Ogg 0.8% | The same picture |
| HLS | 5.9% of stations, 8.5% of clicks | Needed: it includes the BBC |
| HTTPS | 71.5% of stations | TLS is not optional |
| Bit rate | 64 kbit/s or less 16%, 65 to 128 51%, 129 to 192 11%, 193 to 320 8%, over 320 under 1% | 40 KB/s covers 99% |
| Addresses | Longest 932 characters; 672 are over 255; 25% use a port other than 80 or 443 | No 255-character limits anywhere |
| Other schemes | None: no `mms:`, `rtsp:`, `rtmp:` or `.mpd` address in the directory | See Transports left out |
| Playlist wrappers | 1,613 `.pls`, 1,501 `.m3u`, 47 `.asx`, 14 `.xspf` as entered | The directory resolves them (`url_resolved`); an address typed by hand needs them read |
| United Kingdom | 1,966 stations: MP3 75%, AAC 19%, HLS 6.7%; 81 of them the BBC's HLS | |

### Plain streams: 600 probed, 580 answered 200

| What | Figure | What it means here |
|---|---|---|
| Status line | HTTP/1.1 54%, HTTP/1.0 45%, `ICY 200 OK` 1% | The old SHOUTcast answer still exists; libcurl takes it as an alias |
| In-stream titles | 98% sent `icy-metaint` when asked | Titles for nearly every station |
| Chunked transfer | 38% | Must be decoded (libcurl does) |
| Redirects | None 71%, one 27%, two or three 2% | |
| HTTPS to HTTP redirects | 1% | Allowed, for radio |
| Content type | audio/mpeg 69%, audio/aacp 16%, audio/aac 13%, Ogg 1% | Not to be trusted: the first bytes decide |
| First bytes | MP3 frames 55%, ADTS AAC 26%, Ogg 1%, the rest began mid-frame | Raw frames, no container, for 99% |
| MP3 sample rate | 44.1 kHz 80%, 48 kHz 13%, 32 kHz 3%, 22.05 and 24 kHz 3%; stereo 95% | A resampler is needed |
| AAC core rate | 22.05 kHz 48%, 24 kHz 12%, 44.1 kHz 31%, 48 kHz 7% | **60% of AAC streams are HE-AAC** (a half-rate core with SBR): 16% of all stations |

### HLS: 300 probed, 286 answered

| What | Figure | What it means here |
|---|---|---|
| Master playlist first | 65% | Variants must be chosen from |
| Segments | MPEG-TS 49%, ADTS AAC after an ID3 tag 38%, bare ADTS 4%, MP3 1%, **fragmented MP4 under 1%** | A TS demultiplexer and an ID3 skip cover 92%; most of the rest listed no segments |
| Encrypted (EXT-X-KEY) | None | AES-128 can wait |
| With video (TV channels) | 5% | Left out |
| Declared codecs | AAC-LC 30%, HE-AAC 12%, HE-AAC v2 9%, none given 42%, E-AC-3 one | HE-AAC v2 (parametric stereo) is real |
| Segment length | 4 to 12 s; three to six segments listed | About 20 to 60 s of stream in hand at any time |
| HTTPS | 81% | Keep the connection open between segments |

### TLS: 500 HTTPS stream hosts, limited to TLS 1.2 with ECDHE and AES-GCM or ChaCha20

| What | Figure | What it means here |
|---|---|---|
| Handshake completed | 99.2% (4 failed) | TLS 1.2 with that short list is enough; curl.app has TLS 1.3 as well |
| Certificate | RSA 61%, ECDSA 39% | Both, as curl.app already verifies |
| Certificate verifies | 97.2%; the rest expired, misnamed or missing their chain | A per-station "do not verify" setting is needed |

### The BBC

- National and local stations are HLS from `as-hls-ww-live.akamaized.net`, over plain HTTP: MPEG-TS segments of
  6.4 s, five listed, AAC at 48, 96, 128 and 320 kbit/s. A 320 kbit/s segment is 268 KB.
- The World Service also has a plain MP3 stream (56 kbit/s, HTTPS, ICY titles).
- The DASH address tried answered 404. HLS is enough for the BBC.

### Podcasts: the UK's top 100 (Apple's chart), each feed and its newest episode

| What | Figure | What it means here |
|---|---|---|
| Episode format | **MP3: 100 of 100** | The MP3 path is the podcast path; M4A can wait |
| Feed size | Median 1.9 MB, a tenth over 6.7 MB, largest 31 MB; median 433 episodes, most 4,785 | Never held in memory: parsed as it arrives, and stopped early |
| Feed compression | 93 of 100 sent gzip when asked: median 317 KB on the wire | zlib, which curl has |
| Redirects before the file | One 42, two 22, three 23, four to six or more 20 | Follow at least 10 |
| Addresses | Up to 382 characters in the feed, **up to 2,280 after redirection** | Long buffers |
| HTTPS | 86 of 100 | |
| Episode size | Median 50 MB, a tenth over 82 MB, largest 143 MB | 3 to 8 minutes to download; to the SD card |
| Byte ranges | 93 of 100 | Downloads can be resumed, and a stream can seek |
| ID3 tag at the start | 89 of 100: median 37 KB, largest 581 KB (cover art) | Skipped before the first frame |
| Chapters in the feed | 1 of 100 | Not worth doing first |

## Prior art in the firmware

- **BASIC can already play a station on some WebMites,** through a VS1053 decoder chip:
  `WEB OPEN TCP STREAM` and `WEB TCP CLIENT STREAM` fill a ring in an integer array, and `PLAY STREAM` feeds the
  ring to the chip, which decodes MP3, AAC, Ogg Vorbis, WMA and FLAC itself. `WEB OPEN TLS STREAM` does the same
  over HTTPS. It is on the builds with Wi-Fi and VS1053 support (WEB, WEBRP2350, HDMIWEB, PicoCalc), not the PC3,
  and not the CMM2, which has neither command.
  - It plays plain streams only: the BASIC program would have to strip ICY titles, undo chunked transfers, follow
    redirects and fetch HLS segments itself, in real time.
  - **A possible fault, from reading the code (not tested):** `WEB TCP CLIENT STREAM` writes its ring from element 1
    of the array with a length of (n-1) x 8 bytes (net/MMTCPclient.c:836-841), and `PLAY STREAM` reads the ring from
    element 0 with a length of n x 8 (io/Audio.c:2806-2808). If that is right, 8 stale bytes are played on every
    lap of the ring. It is worth a look, whatever is decided about this app.
- **The firmware's decoders:** dr_mp3, dr_flac (built without Ogg) and dr_wav on both machines, read through
  callbacks bound to an open file and refilled from BASIC's main loop. MP3 in software is RP2350-only and needs
  200 MHz or more. No program can reach them: neither service table has a decoder.
- **Sound and network together** have been used by MicroPython on both machines, but no test of both at once is
  recorded. The radio would be the first program to depend on it.

## The decoders

Researched 6 Dec 2026 from each project's repository. Processor figures are published measurements, not ours; none
was found for a Cortex-M7.

| Format | Share | Decoder | Licence | Code and memory | Processor |
|---|---|---|---|---|---|
| MP3 (and MP2) | 69% of stations, every podcast sampled | **dr_mp3**, the file both firmwares have | Public domain or MIT-0 | 13 KB of code as built in the firmware; 7 KB of state, 16 KB of stack while decoding | libmad on a Pico 2: 23 MHz for 44.1 kHz stereo. minimp3 on an STM32F411: about 30% of 100 MHz |
| AAC-LC | 11% of stations, the BBC at 128 and 320 kbit/s | **Helix AAC** (fixed point) | RPSL: free, not GPL-compatible | 20 KB code, 27 KB tables, 21 KB of state | 24 MHz on a Pico 2 |
| HE-AAC (SBR) | 16% of stations, the BBC at 48 and 96 kbit/s | Helix AAC | | 42 KB code, 38 KB tables, 80 KB of state | 66 MHz on a Pico 2 |
| HE-AAC v2 (parametric stereo) | 9% of HLS stations | Helix plays it in mono; **libfaad3** or FAAD2 in stereo | LGPL-2.1 (libfaad3); GPL-2 (FAAD2 2.11) | libfaad3: 116 KB of state and 53 KB of tables | None published |
| Ogg Vorbis | Under 1% | **Tremor**, lowmem branch | BSD | About 76 KB in all for a 128 kbit/s stream | A fifth of an ESP32 at 240 MHz |
| Opus (in Ogg) | 40 addresses | **libopus 1.6**, fixed point, decoder only | BSD | About 100 KB of code, 30 to 50 KB of state, a 120 KB work block | About 38 MHz on a Cortex-M4 (the list post gives no clock: an estimate) |
| FLAC (bare and in Ogg) | 57 addresses | **dr_flac**, built with Ogg | Public domain or MIT-0 | 24 KB of code | Small; its data rate is the cost (about 125 KB/s) |

- **MP3: dr_mp3,** the same header file as the firmware, compiled into the app with MPEG layers 1 and 2 left in
  (5 of 362 MP3 streams probed were layer 2). Its 16 KB of work space goes in fast memory.
- **AAC: Helix first.** It is small enough for the PicoComputer 3's fast memory, it is fixed point, and it is the
  one AAC decoder with a published measurement on the RP2350. The Spectrum app already carries Helix's MP3 decoder,
  so its licence is already among the apps'.
  - What it lacks is parametric stereo: an HE-AAC v2 station plays in mono. Those are low-rate stations (24 to
    48 kbit/s).
  - **libfaad3** is the alternative: LC, HE-AAC and HE-AAC v2, LGPL, single-precision floating point, which both
    processors have. It was first released on 26 Nov 2026 and has no track record or timing on a microcontroller.
    Step 1 times it beside Helix.
  - **FAAD2 2.11.4** is the proven decoder with parametric stereo (ESP32-audioI2S uses it), under the GPL, which
    cannot be mixed with Helix's licence in one program: it would replace Helix, not join it.
  - **FDK AAC** adds xHE-AAC, which no station in the samples used. Its licence is not GPL-compatible and it is
    the largest. Not needed.
- **Vorbis, Opus and FLAC come last** (step 6): together they are under 1% of stations. All three arrive in Ogg
  pages, which each decoder's own library reads.
- **No decoder for:** AC-3 and E-AC-3 (one HLS station in 286), xHE-AAC, WMA, RealAudio.
- **The licences together:** curl (MIT-style), mbedTLS (Apache-2.0), zlib, dr_mp3 and dr_flac, Tremor and libopus
  (BSD), Helix (RPSL). None is GPL, so they can be combined, and the app's own code can be MIT as the SDK is. The
  source is published with the app, as the other apps' is.

## The design: `radio.app`

### The parts

```
 The screens (stations, search, podcasts, now playing, settings)     the app's own, drawn in character cells
 The library: favourites, the station directory, podcast feeds, episodes, downloads
   |
 The player:  source  ->  stream ring  ->  demultiplexer  ->  decoder  ->  resampler  ->  sound ring  ->  fill()
   |
 Sources:  plain stream (ICY)  |  HLS  |  a file on the card  |  a file still downloading
   |
 libcurl (multi interface) + mbedTLS + zlib                           as built for curl.app
   |
 apps/curl/port: BSD sockets on net_poll, net_dns and sock_*          as it is, on each machine
   |
 The services: network, sound, files, screen, keys                    cmm2.h on both
```

One main loop, no threads: each pass pumps the network (`curl_multi_perform`), moves bytes from the stream ring
through the demultiplexer, decodes a frame if the sound ring has room, and looks at the keys. `fill` is the only
code that runs in an interrupt.

### The fetcher: libcurl, as curl.app has it

- **libcurl, not a client of our own.** The samples show why: chunked transfers on 38% of streams, redirects on
  29% (and up to six or more before a podcast file), HTTPS on 72%, gzip on 93% of feeds, the old `ICY 200 OK`
  answer, addresses of 2,280 characters, resumed downloads. libcurl does every one, and it is already built for
  both machines with mbedTLS and zlib.
  - `CURLOPT_HTTP200ALIASES` takes the `ICY 200 OK` line.
  - `CURL_WRITEFUNC_PAUSE` holds a transfer while a ring is full, so TCP's own flow control paces a download.
  - `CURLOPT_RESUME_FROM` restarts a download where it stopped, and seeks in a stream.
  - `CURLOPT_MAXREDIRS` 10.
- **Its cost** is code, not speed: 346 KB for libcurl, 228 KB for mbedTLS and 17 KB for zlib in curl.app. A
  station's 16 to 40 KB/s is a small part of what curl was measured at (300 KB/s over HTTPS on a PC3).
- **Connections at once:** two as a rule (the stream, and a directory search, a feed or a download), three at
  most. Each TLS connection is about 40 KB.
- **TLS:** as the browser study settled it. mbedTLS in the app, the CA bundle read once from the card and shared
  (as the CMM2 browser's `cmm2_ca.c` does), TLS 1.2 and 1.3. Each station carries a "do not verify" flag for the
  3% with bad certificates; when the clock is wrong the app says so.
- **Connections kept open** between HLS segments and playlist reloads, so there is one handshake a station and not
  one every six seconds.

### The sources

| Source | Share | What the app does |
|---|---|---|
| A plain stream over HTTP or HTTPS (Icecast, SHOUTcast and the rest) | 94% of stations | Asks for titles (`Icy-MetaData: 1`), strips a title block every `icy-metaint` bytes, shows `StreamTitle`. Reconnects when the stream stops |
| A playlist wrapper (`.m3u`, `.pls`, `.asx`, `.xspf`) | For addresses typed by hand | Reads the first address in it and starts again |
| HLS (`.m3u8`) | 6%, with the BBC | Below |
| A file on the card (MP3, AAC, and later Ogg, FLAC, M4A) | Podcasts | Read through the same demultiplexers |
| A file still downloading | Podcasts | The same, reading behind the download |

- **What a stream is, is decided by its first bytes,** never by its Content-Type or its address: `#EXTM3U`,
  `[playlist]`, `<asx`, `<?xml`, `ID3`, an MP3 or ADTS frame header (checked against the next frame), `OggS`,
  `fLaC`, 0x47 every 188 bytes, `ftyp`.
- **HLS:**
  - A master playlist's variants are chosen once: the best audio-only variant at or under a bit-rate limit in the
    settings. No switching while playing, as a station's variants differ only in quality.
  - The media playlist is reloaded every target duration. Playing starts three segments from the end, as RFC 8216
    asks, and segments are fetched in order on the same connection.
  - Segments: MPEG-TS (49%) through a small demultiplexer (PAT, PMT, the first audio stream's PES packets, about
    300 lines), and packed audio (42%) after skipping its ID3 tag. A discontinuity resets the decoder.
  - Left for later: fragmented MP4 segments (under 1%), AES-128 keys (none seen; mbedTLS has the cipher), and
    Low-Latency HLS's part segments, which a player may ignore.
- **Transports left out, and why:**
  - MMS and Windows Media, RTSP and RealAudio, RTMP and Flash: no address in the directory uses them.
  - MPEG-DASH: no address in the directory uses it. The BBC still has DASH beside HLS, in HE-AAC as fragmented
    MP4; it would come with the MP4 demultiplexer if ever wanted.
  - HTTP/2 and HTTP/3: every server answered HTTP/1.
  - IPv6: the firmware's lwIP has none.

### The engine

- **Two rings.**
  - The stream ring holds undecoded bytes: 256 KB for a plain stream (16 s at 128 kbit/s), 768 KB for HLS (two of
    the BBC's 268 KB segments and a margin).
  - The sound ring holds decoded 16-bit stereo at the output's rate: 2 s, 353 KB. It covers the main loop's
    pauses: a TLS handshake, a card write, a screen redraw.
- **`fill`** copies 1024 frames from the sound ring, or a faded silence when it is empty, and nothing else. On the
  PicoMite it and its indexes go in the SRAM part.
- **The resampler is always in the path,** for two reasons:
  - 20% of MP3 streams and most HE-AAC are not at 44.1 kHz, and the output's rate is fixed.
  - A live station's clock and the machine's are never the same. A G3's output runs 400 parts in a million fast,
    which empties a 2 s ring in under two hours. The ratio is the source's rate over the rate `audio_start`
    returned, trimmed by up to 0.2% to hold the sound ring half full. A file needs no trimming.
  - A polyphase filter of 16 taps is 1.4 million multiply-adds a second for stereo at 44.1 kHz: a few MHz of
    either processor.
- **Starting and recovering:** play starts with 2 s in the stream ring. An empty sound ring fades to silence and
  buffers again. No data for 10 s reconnects, with a growing delay.
- **Volume** is the app's own gain on the samples, on top of PLAY VOLUME's level, which the firmware applies.
- **Extras that cost little once the engine exists:** recording a station to the card as it arrives (the undecoded
  bytes are a valid MP3 or AAC file), a sleep timer, and a level meter.

### Podcasts

- **Subscribing:** by search, by a feed address typed in, or from a list on the card (`podcasts.txt`, or an OPML
  file exported from another player).
- **Reading a feed:** fetched with gzip and parsed as it arrives by a small streaming XML reader, never held
  whole. Feeds list the newest episode first, so the app keeps the first 100 items (title, date, length, the
  enclosure's address, type and size, the GUID) and then stops the transfer. For the median feed that is about a
  fifth of its 1.9 MB. A refresh sends `If-Modified-Since`.
- **Playing while downloading** is the normal way to play an episode:
  - The episode is written to the card (`podcasts/<name>/<episode>.mp3`), and the player reads the same file
    behind the write position. Play starts after a few seconds.
  - The download runs at the network's or the card's speed, 8 to 20 times faster than playing, so the whole
    episode is on the card within minutes.
  - A download that stops is resumed with a byte range (93 of 100 servers allow it). A server that does not is
    started again.
- **Streaming without saving** is the alternative for a full card: the plain-stream path, with the transfer
  paused while the stream ring is full.
- **Seeking:** anywhere in what is on the card, by the file's bit rate or its Xing table, then to the next frame
  header. Keys skip 30 s forward and 10 s back.
- **Resuming:** the position of each episode is saved every few seconds and when the app ends, with a played mark.
- **The ID3 tag** at the start (up to 581 KB with cover art) is skipped. Showing the art is optional later: the
  CMM2 has a picture service, the PicoMite does not.
- **Left for later:** M4A episodes (none in the top 100; they need the MP4 demultiplexer), chapters (1 feed in
  100), faster playback, and deleting played episodes by rule.

### Finding stations and podcasts

- **Stations: the radio-browser directory.** Free, no key, JSON over HTTPS:
  `/json/stations/search?name=...&countrycode=GB&hidebroken=true&limit=50`, and lists by country, tag and
  popularity. The app uses each entry's `url_resolved`, sends the descriptive User-Agent the service asks for, and
  reports a play to `/json/url/<uuid>` as it asks. A reply of 50 stations is about 65 KB, parsed with cJSON.
- **Favourites** are a text file on the card (`stations.txt`: a name and an address on each line), so they work
  with the directory down and can be edited on a PC. The number keys are presets.
- **Podcasts: Apple's search** (`https://itunes.apple.com/search?media=podcast&term=...`), which needs no key and
  returns each podcast's feed address, at about 20 calls a minute. fyyd.de's search also answers without a key.
  The Podcast Index needs a key and a signed header, so it would be for a user who enters their own key.
- **Any address can be typed in** or passed on the command line.

### The screen, the keys, and BASIC

- **One interface for four screens:** 320x320 on the PicoCalc, 640x480 on a PC3, 800x600 and up on a CMM2. It is
  drawn in character cells with the Spleen fonts that apps/vt100 already converts, so a screen is 40 by 20 cells
  on a PicoCalc and 100 by 37 on a CMM2, and the layout follows the cell count.
- **Screens:** favourites, search (text entry), podcasts and their episodes, now playing (station, title, format,
  bit rate, both rings' levels, time), settings.
- **Keys** throughout; the mouse where there is one. The same keys work from the serial console, with a
  status line there.
- **From BASIC:** `RUN "radio.app", "http://..."` plays an address at once, and `RUN "radio.app", "-t 30 Radio 4"`
  plays a favourite for 30 minutes and returns to the BASIC program. That is enough for an alarm clock or a
  menu program in BASIC.
- **Text:** titles are UTF-8, or Latin-1 from older stations. Characters the fonts lack show as a placeholder;
  which scripts Spleen covers beyond Latin is to be checked when the screens are built.

### Files on the card

```
radio/radio.app          cacert.pem          settings.txt
radio/stations.txt       podcasts.txt
radio/podcasts/<name>/   index.txt  state.txt  <episode>.mp3 ...
radio/recordings/
```

On the PicoMite this belongs on the SD card (B:): A: is too small for episodes and slow to write.

### Memory

Estimates, from curl.app's measured sizes and the decoders' published ones:

| What | Size |
|---|---|
| Code: libcurl, mbedTLS, zlib, the C library | 650 KB |
| Code: the decoders (MP3, Helix AAC, Tremor, libopus, FLAC) | 300 KB |
| Code: the app, its demultiplexers, cJSON, the XML reader, the fonts | 150 KB |
| The CA bundle, parsed | 300 KB |
| Three TLS connections and libcurl's handles | 200 KB |
| The stream ring (HLS) | 768 KB |
| The sound ring | 353 KB |
| The decoder in use (the largest: libopus with its work block) | 170 KB |
| Station and episode lists, JSON and XML work space, file buffers | 300 KB |
| **In all** | **About 3.2 MB** |

- **CMM2 G2 and G3:** 8 MB. Ample.
- **CMM2 G1:** about 4.2 MB at the prompt. It fits with 1 MB to spare, less if a BASIC program that runs it holds
  much memory. The app sizes its rings from `heap_size`.
- **PicoMite:** 5.5 MB of PSRAM heap. It fits; curl.app alone uses 1.3 MB there.
- **The PicoComputer 3's fast memory** is the tight one, about 90 KB:

  | What | Size |
  |---|---|
  | The stack (curl.app asks 64 KB; libcurl without curl's tool should need less: to be measured) | 32 KB |
  | The sound's buffers | 8 KB |
  | The SRAM part: `fill`, the resampler, dr_mp3's work space, and the hottest decoder loops | Up to 48 KB |

  - Only one decoder runs at a time, but the SRAM part is fixed when the app is built. It holds what profiling
    shows is hottest across MP3 and AAC, about 10 KB and 25 KB of loops.
  - At 720x576 a PC3 has 55.5 KB, which is not enough: the radio wants 640x480.
- **The PicoCalc** has about 200 KB, and a G2 or G3 has 512 KB of AXI RAM: no constraint.

### Speed

Published measurements on a Pico 2 (BackgroundAudio, the code in flash) as a share of each machine's clock. The
CMM2 columns are upper bounds: its M7 does more per MHz, and its SDRAM code was measured as fast as flash.

| Playing | Needs | PC3, 315 MHz | PicoCalc, 436 MHz | G1, 400 MHz | G2 and G3, 480 MHz |
|---|---|---|---|---|---|
| MP3, 44.1 kHz stereo | 23 MHz | 7% | 5% | Under 6% | Under 5% |
| AAC-LC | 24 MHz | 8% | 5% | Under 6% | Under 5% |
| HE-AAC | 66 MHz | 21% | 15% | Under 17% | Under 14% |
| Opus (an estimate) | About 38 MHz | 12% | 9% | Under 10% | Under 8% |

- **To add:** the resampler (1 to 2%), and the network with TLS. A 128 kbit/s station is 5% of the 300 KB/s a PC3
  was measured at over HTTPS, and a 320 kbit/s one 13%; on a G3 they are 1.5% and 3.5% of 1.14 MB/s.
- **The PSRAM's cost** is the PicoMite's unknown. With nothing in fast memory the C64 app had 37% of its time to
  spare against 63% with its hot code in SRAM, and the Spectrum 1% against 24%: between a quarter and a half
  slower. If HE-AAC lost half its speed with nothing in SRAM it would take 42% of a PC3. With its loops in the
  SRAM part it should be near the 21%.
- **FLAC stations** send about 125 KB/s: within a PC3's reach over HTTP, close to its limit over HTTPS, easy on a
  CMM2.
- **A TLS handshake** stops the main loop for its sums: 0.13 to 0.24 s on a G3, perhaps a second on a PC3. The 2 s
  sound ring is sized to cover it, and it happens once a station.

### One source, two builds

The services have the same names on both machines, and apps/curl/port already exists on both. What differs, and
goes behind `#ifdef`:

- The service version checks (the CMM2's table is version 23, the PicoMite's version 1).
- The screen: MODE numbers and depths differ. The app asks for the mode it wants on each, and draws through one
  small layer. The PicoCalc's panel is one RGB332 byte a pixel; the others have 8-bit modes with a palette.
- `poll()` pumps the network on the PicoMite and not on the CMM2. The socket layer hides it.
- Where hot code goes: `--sram` on the PicoMite; `--axi` and `--itcm` on a G2 or G3, which a G1 build cannot use,
  so the CMM2 has a `--g2` build and a plain one, as other apps do.
- mbedTLS's random numbers (each tree's `cmm2_tls.c`).
- The stack's default, and `alloc` returning zeroed memory on the PicoMite only.

### Firmware changes: none needed, three worth considering

1. **A program's sound to a Bluetooth speaker.** Both firmwares already send PLAY's sound over A2DP at 44.1 kHz
   and leave the program's stream out. A radio is the program where a Bluetooth speaker matters most. On the PC3
   Wi-Fi and Bluetooth share one radio, and Wi-Fi fell to 40 KB/s with Bluetooth on: to be measured before
   promising it.
2. **The card's free space.** `statvfs` fails on both SDKs (ENOSYS), so a program cannot ask how much room is
   left before a 50 MB download. Without it the app finds out when a write comes back short, and says so.
3. **`PLAY STREAM`'s ring,** if the mismatch above is confirmed: a fix for BASIC's own route, not for this app.

## The limitations

- **Sound goes to the wired outputs only:** PWM, an SPI DAC or I2S on the PicoMite, the DACs and a G3's HDMI on
  the CMM2. Not a VS1053, not Bluetooth, and the PicoMite's HDMI carries no sound.
- **It plays only while it runs.** There is no radio behind a BASIC program or the editor.
- **Stations it cannot play:**
  - those behind a sign-in, a token made by a web page's JavaScript, or rights management (Spotify, Apple Music,
    BBC Sounds' on-demand programmes);
  - those blocked by country: the BBC closed BBC Sounds outside the UK in July 2025, and which of its live
    stations still answer abroad is disputed;
  - television channels listed as radio (5% of HLS);
  - AC-3, xHE-AAC and Windows Media streams.
- **HE-AAC v2 stations in mono,** with Helix.
- **IPv4 only,** and no network that needs a sign-in page.
- **Podcasts:** MP3 at first; no video; no feeds behind a sign-in other than a password in the address; nothing
  is downloaded while the app is not running; no syncing with other players.
- **A broken or hostile stream** meets decoders written in C with no memory protection: a fault restarts the
  machine, as with any program.
- **Live radio cannot be paused** for longer than the rings hold, or rewound.

## Steps, if Peter goes ahead

1. **Time the decoders** (`codecbench.app`, both machines): decode MP3, AAC-LC, HE-AAC and HE-AAC v2 files from
   the card to nothing, with dr_mp3, Helix and libfaad3, and print each one's share of real time and its stack.
   On a PC3 at 315 MHz: with nothing in SRAM, then with the SRAM part. On a PicoCalc, a G1 and a G3 as well.
   - **It settles:** the AAC decoder, what goes in the SRAM part, and whether the PC3 is in.
   - **Pass:** HE-AAC under 50% of a PC3 with an SRAM part of 48 KB or less.
2. **A station from the command line:** `RUN "radio.app", "http://..."`. libcurl, the two rings, the resampler
   and its trim, ICY titles, MP3 and AAC, status on the console.
   - **Tests:** twelve hours on one station with no underrun, on each board; HTTPS; a 48 kHz and an HE-AAC
     station; the Wi-Fi switched off and on again; the stack's high-water mark.
   - This is the first proof of sound and network together.
3. **HLS:** master and media playlists, MPEG-TS and packed audio. **Test:** the BBC's stations at each bit rate,
   and twenty HLS stations from the directory.
4. **The screens:** favourites, the directory search, now playing, settings, on all four screen sizes.
5. **Podcasts:** search, subscribe, the feed reader, play while downloading, resume, seek. **Test:** the UK's
   top 20, an episode of over 100 MB, a download interrupted and resumed.
6. **The rest, as wanted:** Ogg Vorbis, Opus and FLAC; MP4 for M4A episodes and fragmented HLS; recording; the
   sleep timer; the chapter in the App User Guide.

Steps 1 and 2 are small, and decide whether the rest is worth doing.

## Decisions for Peter

- **Go or not,** and whether step 1 comes first as a go/no-go for the PC3.
- **The AAC decoder:** Helix (small, measured on the RP2350, mono for HE-AAC v2) or libfaad3 (stereo for all,
  new, larger), after step 1. Recommended: Helix unless libfaad3 times well on the PC3.
- **libcurl or a small client of our own.** Recommended: libcurl, which is ported, tested and does everything the
  samples ask for, at a cost of 600 KB of code that neither machine is short of.
- **The interface:** full screens from the start, or the command-line player first (step 2) and the screens after.
- **Bluetooth speakers:** whether to take the program's stream into each firmware's A2DP path.
- **Where the source lives:** one copy that both trees' `make.py` build (the PicoMite's `apps/radio`, say, with
  the CMM2's make.py reading it), or a copy in each as curl has.
- **The name,** and whether it goes in the programs zip of V8.

## Risks

- **The PSRAM's cost on the PC3** for HE-AAC: step 1 measures it before anything is built on it.
- **Sound and network together** are untried in a program on either machine. On the CMM2 the radio is polled over
  SPI in the main loop while `fill` runs from PendSV; on the PicoMite `fill` runs from an interrupt while the
  CYW43 driver works. Step 2 is where a clash would show.
- **The stack on the PC3:** if libcurl and mbedTLS need curl.app's 64 KB, the SRAM part shrinks to 18 KB, or the
  stack goes to the PSRAM with the decoders' work space moved off it.
- **Wi-Fi as it really is:** curl's speed varied from 0.4 to 1.14 MB/s on the G3 from one day to another. The
  rings and the reconnect logic are what make a radio listenable, and need the long tests.
- **HLS servers that close each connection** cost a handshake a segment: 1.7 s of a 6 s segment on a PC3. TLS
  session resumption shortens it; if it is not enough, the PC3 plays those stations from a lower variant.
- **Podcast files that change between requests** (advertisements inserted for each download) make a resumed
  download join badly. The player finds the next frame header, so it is a click, not a failure.
- **The directory is run by volunteers.** Favourites and typed addresses do not depend on it.
- **Helix is unmaintained** (2005), though widely used. libfaad3 is weeks old. Either way the AAC decoder is the
  part most likely to need fixes for odd streams.
- **AAC and patents:** the decoders are free software, but AAC's patent pool asks licences of those who sell
  products that decode it. MP3's patents have expired. This is for Peter to weigh, not a technical matter.

## What has been built and measured (6 and 7 December 2026)

Peter said "Yes, build it" on 6 Dec, gave a PicoComputer 3 and a Colour Maximite 2 G2 to test on, and then "carry on
developing the app. Make necessary decisions as I can't be available for some hours". This section records what was
done. The decisions made without him are listed at its end, for his review.

### In brief

- **The CMM2 is proven.** Every decoder is timed on a G2, and `radio.app` plays plain and HLS stations there over
  HTTP and HTTPS, with titles, for minutes at a time. Its menus, the directory's search, favourites and podcasts
  (search, follow, an episode played as it downloads, moving, pausing, taking up again) all work there.
- **The PicoComputer 3 is proven too.** `radio.app` plays plain and HLS stations there over HTTP and HTTPS
  (certificates checked), at 19 to 43% of the processor, and its menus, searches, favourites and podcasts work.
- **The PSRAM's cost is in the decoder's data, not its code.** Helix decoding HE-AAC takes 70% of real time with
  everything in PSRAM, 59% with its hot code in SRAM, and 23% with its 79 KB of state in SRAM. The PicoMite build
  keeps one 52 KB block of SRAM for whichever decoder is open, which holds the part of Helix's state that the
  station needs most (32% for HE-AAC, 11% for AAC-LC).
- **A fault was found in the PicoMite's SDIO card driver:** a read of whole sectors straight into PSRAM fails with
  an I/O error. It caused the first run's short reads. The apps work round it; the firmware wants the fix.
- **Steps 1 to 3 and most of step 5 are written and run on both machines;** step 4 has text menus in place of
  screens.

### Step 1: the decoders timed (`apps/codecbench`)

`codecbench.app` decodes a station's own frames from memory to nothing and prints each decoder's share of real time,
its slowest frame, its stack and its heap. The clips are 30 s recorded from four stations on 6 Dec. The same source
builds for the PicoMite, the CMM2 and a PC.

On the Colour Maximite 2 G2 (480 MHz, the program in its SDRAM, nothing in AXI RAM or ITCM):

| Clip | Decoder | Share of real time | As MHz | Slowest frame | Stack | Heap |
|---|---|---|---|---|---|---|
| MP3, 128 kbit/s, 44.1 kHz stereo | dr_mp3 | 4.7% | 22.5 | 7% of its own length | 2.7 KB | 22 KB |
| AAC-LC, 320 kbit/s, 44.1 kHz stereo | Helix | 5.4% | 26 | 9% | 1.7 KB | 78 KB |
| | libfaad3 | 7.1% | 34 | 10% | 2.4 KB | 40 KB |
| HE-AAC, 64 kbit/s, stereo | Helix | 13.6% | 65 | 16% | 1.9 KB | 78 KB |
| | libfaad3 | 13.5% | 65 | 17% | 8.1 KB | 89 KB |
| HE-AAC v2, 32 kbit/s | Helix (mono) | 7.1% | 34 | 9% | 1.8 KB | 78 KB |
| | libfaad3 (stereo) | 21.1% | 101 | 24% | 9.1 KB | 111 KB |

- **These match the published Pico 2 figures** the study relied on (23, 24 and 66 MHz) almost exactly, so the CMM2's
  M7, running from SDRAM, does no more per MHz than the RP2350 from flash. It has four times the headroom it needs.
- **Helix is exact:** its output's CRC is the same on the CMM2 and on a PC, for all three AAC clips.
- **The two AAC decoders agree:** their loudness, block by block, differs by 0.0% on AAC-LC and HE-AAC, and by 0.3%
  on HE-AAC v2 (where one is mono and the other stereo).
- **libfaad3 is as fast as Helix on HE-AAC** and a third slower on AAC-LC. Its parametric stereo costs half as much
  again as the rest of HE-AAC.
- **The CMM2's dr_mp3 (0.7.4) keeps its work space in its state;** the PicoMite's (0.6.40) puts 16 KB on the stack
  (18 KB measured on a PC).
- **Putting the hot code in AXI RAM (`axi=`) hung the G2.** build.py's `--axi` does not suit these sources as they
  stand (a decoder's table of functions went with its code). It is not needed, and was not pursued.

On the PicoComputer 3 (315 MHz, 640x480, the card on SDIO), the first run, on 6 Dec, went wrong:

- `fread()` of two files gave 0 and 3072 bytes, with no error shown. The cause is the card driver's (see "A fault
  in the PicoMite's SDIO driver" below).
- Helix decoded the three frames it had been given. libfaad3 then never came back, and the board was deaf to
  Ctrl-C (a program hears it only when it polls). The debug probe got no answer from the chip, and the board stayed
  so until Peter cycled its power on 7 Dec.
- **Changed after it:** libfaad3 is built without C11 atomics (its once-only set-up waits in a loop on one); the
  PicoMite's watchdog is set while a decoder runs; and file transfers go by way of a buffer in SRAM. libfaad3 has
  run to the end every time since. Which of the first two cured it was not separated.

On 7 Dec, the same board, each clip's first 10 s (30 s where marked), as a share of real time:

| Clip | Decoder | All in PSRAM (stack in SRAM) | Hot code in SRAM too | State in SRAM |
|---|---|---|---|---|
| MP3, 128 kbit/s | dr_mp3 | 10.5% | | 7.7% |
| AAC-LC, 320 kbit/s | Helix | 30.1% (30 s) | 28.2% | 11.4% |
| | libfaad3 | 35.0% | | |
| HE-AAC, 64 kbit/s | Helix | 69.6% (30 s) | 58.8% | 22.8% |
| | libfaad3 | 64.5% | | |
| HE-AAC v2, 32 kbit/s | Helix (mono) | 33.3% (30 s) | 30.2% | 11.7% |
| | libfaad3 (stereo) | 92.0% | | |

- **"State in SRAM"** is `arena=80000`: Helix's three blocks (79 KB with SBR) in the program's SRAM part, with only
  `sbrqmf.c` (2 KB of code) there beside them. The code is still in PSRAM.
- **The data is what costs.** The PSRAM's cache is 16 KB, shared by code and data. Moving 29 KB of hot code to SRAM
  (`sram=mp3,aac-lc,aac-sbr`) gained a sixth at best; moving the state gained a factor of 2.6.
- **With its state in SRAM Helix on the RP2350 at 315 MHz does per MHz what the Pico 2 figures promise:** 36, 72
  and 37 MHz for the three AAC clips, against the CMM2's 26, 65 and 34.
- **HE-AAC's slowest frame** takes 76% of its own length from PSRAM and 25% from SRAM.
- **dr_mp3's 16 KB of work space is on the stack.** With the stack in SRAM and its 7 KB state in PSRAM it takes
  10.5%. When the SRAM heap has no room for the stack, the loader puts it in PSRAM, and MP3 then takes 27.6%. With
  the state at the foot of the 80 KB block and the frame decoded on a stack in the rest of it (`stack_call` in
  `arena.c`), 7.7%. The output's CRC is the same all three ways.
- **libfaad3 from PSRAM is no use for HE-AAC v2 on a PC3:** 92%, and its slowest frame takes as long as it plays
  for. It was not tried with its state in SRAM (111 KB, more than the SRAM heap has).
- **The SRAM heap gave a program 86 KB in one block and refused 96 KB** on this board at 640x480.
- **80 KB proved too much to take** (see radio.app on the PC3, below), so Helix's state was split. Its base part
  (29 KB) is all that AAC-LC uses; SBR's part is 51 KB. With one part in SRAM and the other in PSRAM:

  | In SRAM | AAC-LC | HE-AAC | HE-AAC v2 (mono) |
  |---|---|---|---|
  | Both parts (80 KB) | 11.4% | 22.8% | 11.7% |
  | SBR's part only (52 KB) | 29.9% | 32.2% | 15.8% |
  | The base only (30 KB) | 11.4% | 55.6% | 26.9% |
  | Neither | 30.1% | 69.6% | 33.3% |

  `dec_helix.c` therefore starts with the base in a 52 KB block and, at the first frame that has SBR in it, lays
  the state out again with SBR's part there instead and decodes that frame again: 11.4%, 32.4% and 15.9%, with the
  same CRCs as before.

### Steps 2 and 3: `radio.app` (`apps/radio`)

One set of sources, built for the PicoMite, the CMM2 and (files only) a PC:

| File | Holds |
|---|---|
| `radio.c` | main, the menus, the keys, what is printed |
| `player.c` | the stream ring, finding the frames, the decoder, the resampler and its trim, the sound ring, `fill` |
| `source.c` | libcurl, ICY titles, `.m3u` and `.pls` playlists, HLS (playlists, MPEG-TS, packed audio), rejoining |
| `episode.c` | an episode downloaded to the card and played as it arrives; a page read whole |
| `library.c` | the directory's search, Apple's podcast search, the feed reader, the lists on the card |
| `ca.c` | the CA bundle parsed once (the CMM2 browser's) |

As built for the CMM2 it is 726 KB (libcurl, mbedTLS and zlib are most of it) and uses 1.4 to 1.7 MB of heap while
playing.

- **The player is checked on a PC against the decoders' own output:** at 44.1 kHz what reaches the sound ring is the
  decoder's samples exactly; a 48 kHz station comes out at 44.1 kHz with the right length, level and spectrum.
- **On the CMM2 G2, through its sound output** (44,101 Hz):

  | Station | What it is | Result |
  |---|---|---|
  | A plain HTTP station | AAC-LC, 320 kbit/s, ICY titles | Plays; 8% of the processor |
  | A plain HTTPS station | MP3, 128 kbit/s, ICY titles, certificate checked | Plays, 4 minutes; 7% |
  | A plain HTTP station | HE-AAC v2, 32 kbit/s, 48 kHz | Plays in mono (Helix), resampled; 9.5% |
  | BBC Radio 4, HLS | AAC-LC, 320 kbit/s, MPEG-TS over HTTP | Plays; 8.9%; no error, no underrun |
  | The directory's 24 most clicked HLS stations, 25 s each | AAC-LC and HE-AAC, 48 to 330 kbit/s, HTTP and HTTPS | 19 played, with no decoder error. Of the other five: two failed only because the board's SD card stopped answering part-way through the run (both play on the PC build); one station's own segments were missing (404); one is a television channel, whose video cannot be fetched in time; one was not tried again |

- **The main loop's longest gap while playing was 15 to 28 ms,** against a sound ring of 3 s: sound and network run
  together on the CMM2 without trouble. This was the study's second risk.
- **HE-AAC v2 is commoner than the study's figure suggested among the popular HLS stations:** several of the most
  clicked (RTL, Radio Italia, NHK World) send it at 48 to 64 kbit/s, and play in mono with Helix.

**On the PicoComputer 3** (7 Dec; files from the card, through its I2S sound output; no network):

| File | Processor while playing | Longest gap in the main loop |
|---|---|---|
| MP3, 44.1 kHz stereo | 15% | 47 ms |
| AAC-LC, 320 kbit/s | 20% | 41 ms |
| HE-AAC, 64 kbit/s, stereo | 32% | 56 ms |
| HE-AAC v2, 32 kbit/s, 48 kHz (mono, resampled) | 21% | 53 ms |

- **No underrun and no decoder error** in any of them. The figure is the decoder and the resampler together.
- **The PicoMite build's SRAM part was 85.5 KB at first** (the decoders' 80 KB, a 2 KB buffer for file transfers,
  3.4 KB of code), and that was too much: the firmware's sound service needs 8 KB of the same heap, and a dozen
  BASIC variables left at the prompt were enough for "The sound could not start". It is now **59.5 KB:** the
  decoders' 52 KB block, a 4 KB buffer for file transfers, and 3.4 KB of code (`fill`, the resampler, Helix's QMF,
  the stack switch). With a 200-element array and other variables at the prompt it starts and plays.
- **The 64 KB stack is in PSRAM either way** (the SRAM heap has no room for it beside the block).
- **TLS works with the stack in PSRAM** (below): an HTTPS station opens in 2 to 3 s with the 200 KB CA bundle
  checked.
- **The menus work there:** an address played from the menu, kept as a favourite, played again by its number,
  dropped; volume, mute, pause and "what is playing".

**On the PicoComputer 3, over its Wi-Fi** (7 Dec, once Peter had set `OPTION WIFI`):

| Station or test | What it is | Result |
|---|---|---|
| Radio Paradise, plain HTTP | AAC-LC, 320 kbit/s, ICY titles | Plays; 19% of the processor; longest gap 38 ms |
| Two plain HTTPS stations | MP3 at 320 kbit/s (48 kHz) and at 128 kbit/s | Both play |
| A plain HTTPS station, certificate checked | HE-AAC, 64 kbit/s, stereo | Plays; 43% (33% with all of Helix's state in SRAM); longest gap 63 ms |
| BBC Radio 4, HLS | AAC-LC, 320 kbit/s, 48 kHz, MPEG-TS | Plays; 23%; longest gap 53 ms |
| The directory's 8 most clicked HLS stations, 25 s each | AAC-LC and HE-AAC, 60 to 320 kbit/s, HTTP and HTTPS | 8 of 8 played |
| The menus: search, play, `F`, play the favourite | | Works |
| Podcasts: search, follow, the feed, an episode played as it downloads; on 30 s, pause; run again | MP3, 40 and 50 MB | Works; goes on from where it stopped |

- **No underrun and no decoder error in any of these.**
- **An episode downloads at about 150 KB/s** while it plays, and the card's writes hold the main loop for up to
  0.7 to 0.9 s at a time, which the 3 s sound ring covers. The writes go through a buffer in SRAM (4 KB; 2 KB when measured); written straight
  from PSRAM it was 185 KB/s and 0.3 s, but the picture was lost (below).
- **The PC3's HDMI picture was lost during these tests, and the cause was found** (next section but one): the card
  driver's DMA working straight on PSRAM. The app now keeps every card transfer in SRAM.

### The PC build, with the network

`make.py host` builds the same sources for Linux (WSL here), with no sound: the stream is taken at the rate sound
would take it. It uses the system's libcurl in place of apps/curl's, so it tests everything but the socket layer,
mbedTLS and the sound service.

| Test | Result |
|---|---|
| The directory's 40 most clicked plain stations, 12 s each | 37 played, with no decoder error and no underrun: MP3 at 44.1, 48, 32, 24 and 22.05 kHz, AAC-LC and HE-AAC. Two servers refused the request (401, 403); one sent too slowly to count |
| A `.pls` playlist (SomaFM) | Followed; station name, genre and titles shown |
| HE-AAC v2 over HLS, built with `aac=faad` | Plays in stereo with libfaad3 |
| An HLS station with several rates, `-bw 100000` | The variant within the limit is taken |
| The menus: a search of the directory, a station played from the results | Works |
| Podcasts: Apple's search, following one, its feed's newest 20 episodes, an episode played as it downloads (53 MB), stopped, started again | Works: the second run went on from where the first stopped (0:28), and the file was renamed whole |

- **A server that refuses (a 4xx answer) now ends the attempt at once** with the answer's number; it was tried
  eight times before.
- **An HLS station whose segments are all missing** now fails after four of them, with a message.

### A finding on the CMM2: Bluetooth's reconnection stops the Wi-Fi

The test board has `OPTION AUDIO BLUETOOTH` set and no speaker in range. About every 60 s its Wi-Fi delivered nothing
for 5 to 40 s, then the backlog all at once. It happens with the program's sound on or off.

- **Cause, from the source:** `Src/net/bt/picomite/BTAudio.c` tries the remembered speaker again at intervals that
  grow to `BTA_RECONNECT_MAX_RETRY_MS`, 60 s, and paging a speaker that is not there takes the shared radio.
- **It is the board's setting, not the app,** and the option was left as it was. But any network program on a CMM2
  or PicoMite set up for a Bluetooth speaker that is switched off will see it. It may be worth making the firmware
  give up, or page less often, while a program has sockets open.
- **The radio rides out the shorter stalls** from its rings, and goes quiet and buffers again on the longer ones.
  The station's server kept the backlog each time, so nothing was lost and the connection was never dropped.

### The CMM2's SD card: its carrier, not the app

During the 22nd station of the HLS run on 6 Dec the board began to answer RUN with "A hard error occurred in the low
level disk I/O layer", and after a reset "SD Card not found". On 7 Dec, after its power was cycled, the card was
seen but would not start; reseated, it read but was "write protected"; reseated again, it worked.

- **Peter's finding:** the micro SD carrier in use has a write-protect switch so loose that it moves as the carrier
  is pushed in. A carrier that poor explains the write protection, and probably the first failure too.
- radio.app as it was built on 6 Dec wrote nothing to the card, and nothing since has pointed at the app.

### A fault in the PicoMite's SDIO driver: reads into PSRAM

On the PicoComputer 3 (`OPTION SDCARD SDIO GP42, GP41, GP37`, V8.00.00RC1), a program's `read()` of whole sectors
into a buffer in PSRAM fails. `apps/codecbench/sdpsram.c` shows it in a few seconds:

| Transfer | Pieces of | Result |
|---|---|---|
| Read into SRAM | 100, 512, 4096 bytes | Right |
| Read into PSRAM | 100, 512 bytes | Right (FatFs copies these from its own sector buffer) |
| Read into PSRAM | 4096, 32768 bytes | "I/O error", at once or part-way through the file |
| Write from SRAM or PSRAM | 512 to 32768 bytes | Right |

- **No wrong byte was ever returned:** the driver's CRC check catches it, and the read fails.
- **Likely cause, from the source and not yet proved:** `sdio_rx` in `misc/SDIO.c` has the DMA fill the caller's
  buffer directly from the PIO's FIFO. A write to PSRAM that misses the cache takes far longer than the 44 ns
  between bytes at 45 MHz, so bytes are lost and the block's CRC fails.
- **A fix for the firmware:** in `sdio_disk_read`, when the buffer is in PSRAM, receive into a buffer in SRAM and
  copy. Writes are not affected.
- **Who it touches:** any loadable program that reads a file into its heap, its `.bss` or a stack in PSRAM, on a
  board with the card on SDIO. BASIC's own file commands read through buffers in SRAM and are not affected.
  `curl.app` and the others in `apps/` have not been checked.
- **Writes store the right bytes:** 12 MB written from PSRAM in pieces of 512 to 32768 bytes read back right
  (`sdpsram.app` with a size of 4096 KB). But see the next section.
- **The work-round here:** `apps/codecbench/bounce.c` passes any transfer whose buffer is in PSRAM through a
  buffer in SRAM: reads in both apps (`--wrap=_read`), writes too in radio.app (`--wrap=_write`). It can go when
  the driver is fixed.

### The PC3's HDMI picture lost: the card driver's DMA on PSRAM

Peter saw the PC3's monitor report no signal three times during the 7 Dec tests, while the music played on. Once it
came back by itself; twice it stayed out with the board idle at its prompt, until a live `RESOLUTION` switch and
back rebuilt the scan-out.

- **Found without the monitor:** the two scan-out DMA channels' addresses, sampled from BASIC with PEEK, tell the
  states apart. Healthy, a frame takes 13.33 ms (75 Hz) and both channels carry blanking lines (ch1 in 230 of 6000
  samples). Lost, the "frame" takes 5.02 ms, ch1 almost never carries a blanking line (1 to 5 of 6000), and its
  read address runs past the end of its line buffer. Peter's reports agreed with it each time.
- **In the lost state nothing is switched off:** HSTX is enabled, GP12 to GP19 are on its function, the command
  lists in memory are unchanged, and both channels still run. The handler in `graphics/HDMI.c` has lost step with
  the channels (it toggles a flag to know which finished, and never looks), so each channel starts on stale
  addresses; HSTX then reads pixels as commands and empties its FIFO faster than the handler can follow, so it
  never recovers. Forcing extra interrupts and clearing the screen did not bring it back.
- **The trigger, tested both ways with a podcast episode downloading for 40 s:**

  | Card writes | Picture afterwards |
  |---|---|
  | Straight from PSRAM (the driver's DMA reads PSRAM) | Lost, 3 times in 3 |
  | By way of a 2 KB buffer in SRAM | Kept, 3 times in 3 (and once more with 4 KB) |

- **The control, with the card moved to SPI** (Peter's suggestion: HDMI and SDIO are the only users of the DMA
  here; `OPTION SDCARD GP33, GP30, GP31, GP28`, whose driver uses none): the same build writing straight from
  PSRAM kept the picture 3 times in 3, and `sdpsram.app` passed every line, the whole-sector reads into PSRAM
  included (4 MB each). So both faults are the SDIO driver's DMA on a PSRAM address, and nothing else.
- **SDIO does not need slowing or gating in general.** At full speed with its buffers in SRAM it ran beside HDMI
  through every upload, program load and download here. The case is the buffer's address.
- **BASIC may meet it too,** from the source and untested: `GetMemory` gives PSRAM when the SRAM heap is full, and
  the file buffers (`SDbuffer`) and COPY's 32 KB buffer in `misc/FileIO.c` come from it.
- **Not triggers:** stations over HTTP and HTTPS, playing files, the 95 s XMODEM uploads, and `sdpsram.app` (whose
  40 MB of transfers on PSRAM made the monitor lose sync for a while as Peter watched, but left the scan-out
  healthy afterwards).
- **Why, as far as it is understood:** a DMA transfer that waits on the PSRAM holds up the DMA's other channels,
  the two that feed HSTX among them, and HSTX's FIFO is 8 words deep. Peter's reading is that the bus activity
  delays the line interrupt. Either way one late reload is enough.
- **The firmware's fix (commit a23b7fb, 7 Dec, at Peter's instruction):** `read_once` and `write_once` in
  `misc/SDIO.c` pass any block that is not in SRAM through the driver's own 512-byte block, one block at a time
  inside the same CMD18 or CMD25. No RAM is added; buffers in SRAM go as before. On the PC3 with it, the card on
  SDIO: `sdpsram.app` passes every line at 4 MB, and three episodes written straight from PSRAM kept the picture.
  Only the PC3 build was built and run; the other variants with the driver have not been built with it.
- **The mechanism, shown directly:** holding the HDMI DMA's interrupt off for one BASIC statement
  (`POKE WORD &H50000404,0:POKE WORD &H50000404,3`) loses the picture for good on the unchanged handler. One late
  line interrupt is enough, as Peter said.
- **A safer handler, at Peter's instruction** (another cause could be a program's own DMA to a PIO), in
  `graphics/HDMI.c` and `PicoMite.c` (commit df55ef9, 7 Dec), tested on the PC3; the HDMIBTH build compiles with it:
  - The handler reads the DMA's status as it starts (one load more ahead of the reload, which is otherwise as it
    was; it stays in RAM) and, after the reload, takes "both finished, or not the one expected" as step lost.
  - The scan-out loop then returns, as for a live `RESOLUTION` switch, and `HDMICore` rebuilds the scan-out at the
    same resolution, about 30 ms, with the program's screen mode kept. `hdmi_resyncs` counts them.
  - It is held off while `clk_sys` moves (`HDMIHoldResync`, from `CPUSpeedRuntime` to the end of `restartHDMI`),
    and a rebuild already under way is waited for. Two faults came from getting that wrong on the way: the first
    version's rebuild cancelled a real switch's request, and the second touched HSTX while core0 had its clock
    stopped (a bus fault at `RESOLUTION 1024x600`).
  - **Tested:** at 640x480 (252, 315 and 378 MHz), 720x400, 1024x600, 1280x720 and 1024x768 the frame rate
    measured from `v_scanline` is right (60 to 75 Hz), no resync happens by itself in 10 s or on a switch, and the
    induced slip recovers each time; then 28 switches round those modes, 14 of them straight after an induced
    slip, all right. 720x576 and the 800- and 848-wide modes need a larger frame buffer than this board booted
    with and were not tried. A station and two episodes played afterwards with no resync.

- **The radio's files are small beside this:** any program on a board with HDMI and the card on SDIO that writes
  a file from its heap can lose the picture. `curl.app -o` is the obvious one to try.


### Steps 4 and 5: menus and podcasts

Written, and built for both machines; see `apps/radio/radio_guide.md`. They were first tested on the PC build
(above). On 7 Dec, on the CMM2 G2 over its Wi-Fi, driven from a script at the serial console
(`apps/radio/tools/session.py`):

| Test on the CMM2 | Result |
|---|---|
| Search the directory for "radio paradise", play the first of 20 found | Plays (AAC-LC 320 kbit/s, titles shown) |
| `F` while it plays, back to the menu, play it by its number | Kept in `stations.txt`, plays again |
| Podcasts: search "in our time", follow the first, list its episodes | 20 episodes, with dates, lengths and sizes |
| Play the newest (50 MB) as it downloads; `I`, `.` (on 30 s), pause, stop | Works; a quarter of it was on the card after a minute |
| Run again and play the same episode | Goes on from where it stopped (1:36), the download taken up at 32% |
| The HE-AAC v2 clip with `radiof.app` (libfaad3) | Plays; 23% of the processor |

The menus were also driven on the PicoComputer 3, with files (above).

- **Menus at the console, as text,** in place of the study's screens: the favourites, the directory's search,
  podcasts followed, Apple's podcast search, a feed's newest 20 episodes. They work on the screen's console and
  over the serial console alike.
- **An episode** is downloaded to `pod/` beside the app and played as it arrives; a download that was cut short
  is taken up again; where it was stopped is remembered; `,` and `.` move 30 s.

### Sound outputs, and services

The app plays through each firmware's sound service for programs (`audio_start`), so it has the outputs that service
has. From the sources (`io/Audio.c` and `misc/Loader.c` here; `Src/Loader.c` on the CMM2):

| Machine | Plays through | Does not |
|---|---|---|
| PicoMite | `OPTION AUDIO`'s PWM, SPI DAC or I2S output (I2S tested, on the PC3) | A VS1053, or `OPTION AUDIO BLUETOOTH`: `audio_start` refuses both |
| CMM2 | The DACs (tested, on a G2); a G3's HDMI as well, from the source, untried | Bluetooth: the stream goes to the DACs' DMA and never to Bluetooth's ring, so with `OPTION AUDIO BLUETOOTH` set it plays from the analogue output |

- **No service was added to either firmware,** and neither was changed for the app (the SDIO driver's fix above
  is a fault put right, not something the app needs): the PicoMite build uses API 1 and
  the CMM2 build API 21 as they stand, with the network through `apps/curl`'s socket port.
- **Bluetooth sound would be a firmware change:** the program's stream fed to Bluetooth's ring (`BtPut` on the
  CMM2; `AppSoundStart` allowed with Bluetooth on the PicoMite). The app would need nothing but a deeper ring.
- **Two things that would help, neither needed:** a block of the SRAM heap asked for while running (the PicoMite
  build takes its 52 KB whether or not a station needs it, and cannot take 80 KB when the heap happens to have it), and the SDIO driver's fix above.

### Bluetooth sound: what it would take (a review, 7 December; nothing built)

Peter asked for two things: Bluetooth sound for loadable programs in general, and whether this app could use it at
all, given that the WiFi and Bluetooth share one CYW43439.

**For programs in general it is a small firmware change on each machine, with no change to the services table.**
Both firmwares already play every PLAY source to a speaker; a program's stream is the one source left out.

| Machine | Why a program's stream is not heard | The change |
|---|---|---|
| PicoMite (the builds with the Bluetooth host: PicoMiteBTH, HDMIBTH, PC3) | `AppSoundStart` (`io/Audio.c`) refuses when `OPTION AUDIO BLUETOOTH` is set, and `bt_audio_playing` (`misc/SDCard.c`) does not list `P_APP` | Allow it, and list `P_APP`. The speaker's encoder already takes its samples through `advance_swing_buffer`, which is what pends the program's refill. The swing buffers want to be 2048 frames with Bluetooth, as MOD's are (the encoder takes up to 1024 at once), and need not be in SRAM then. A few tens of lines |
| CMM2 | The stream goes to the DACs by DMA with no audio interrupt, and only that interrupt feeds Bluetooth's ring (`BtPut`). `BTMite_cmm2.c` says so: "A loadable program's stream ... is not heard" | In `ld_make_dma` (`Src/Loader.c`), put each half-buffer's 1024 frames in the ring as well, and list `P_STREAM` in `bt_audio_playing`. The ring holds 4096 and plays 1536 behind, which takes a 1024-frame burst. About a dozen lines |

- **What a program sees:** nothing new. `audio_start` returns a rate as now, and the firmware resamples to the
  speaker's 44.1 kHz. The sound is 150 to 250 ms late (the speaker's own buffering), which is nothing to a radio
  and noticeable in a game.
- **Cost:** the SBC encoder and resampler took 12 to 14% of an RP2350 at 200 MHz (`docs/Bluetooth_Audio_Plan.md`),
  on top of the program.
- **A G3's HDMI needs nothing more:** a program's stream already reaches it (`ld_astart` gives it `hdmistream`, and
  `HdmiAudio.c` takes that at the DACs' position). Not tried with radio.app: the test board is a G2.

**For this app the radio is the problem, and it was measured before** (`docs/PC3_All_In_Build_Design_Review.md`,
11 October 2026, a PC3 and Peter's speaker, a tone playing, a TFTP transfer for the WiFi):

| The chip's `btc_mode` | The speaker's sound | WiFi during it (TFTP) |
|---|---|---|
| 1, the default: time division | Broken: 8 to 19% of the samples dropped | 21 KB/s |
| 3, Bluetooth pre-empts: what the firmware sets while a stream runs | Clean | None: no reply |
| 4, partial | Clean | 2 KB/s |
| 5, hybrid | Clean | 6 KB/s |

- **As the firmware stands, a live station cannot play to a speaker** (and did not, when tried: below)**.** `BTAudio.c` sets mode 3 for as long as the
  speaker's stream runs, and the WiFi then gets nothing. The app's rings hold a few seconds; after that it is
  silence, and because a program's stream never ends (it sends silence), the mode would not go back.
- **A station needs 4 KB/s (HE-AAC v2 at 32 kbit/s) to 40 KB/s (AAC at 320); the usual MP3 at 128 kbit/s needs 16.**
  Mode 5's 6 KB/s would carry only the low-rate HE-AAC stations. But TFTP waits for each packet's answer, so its
  figure is set by delay as much as by air time, and a TCP stream may do better. That has not been measured, and it
  decides the matter.
- **What could make room:** mode 5 (or 4) while a program has a socket open; a lower SBC bitpool, which takes less
  air (the encoder already steps it down to half under load); the WiFi's power save, which lets the access point
  hold frames while Bluetooth has the air (not tried: it has given trouble before); and in the app, the lowest
  rate a station offers (`-bw`).
- **Podcasts can work whatever the radio does,** if the episode is downloaded first and then played: while the
  speaker is silent the chip is in mode 1 and the WiFi has the air (an episode came at 150 to 250 KB/s in these
  tests). The app plays an episode as it arrives now, so it would need a "fetch, then play" way of working when
  the sound goes to a speaker.
- **A speaker that is remembered but switched off** already costs the WiFi 5 to 40 s in every minute (above), with
  the sound on the DACs. That wants a rule of its own: no paging while a program has a socket open.
- **The test that would settle it** was run the same day: next.

### Bluetooth sound tried: a program's sound works, a live station does not (7 December)

On a Colour Maximite 2 G3 with the WiFi module, Peter's speaker connected, `OPTION RADIO BOTH` and
`OPTION AUDIO BLUETOOTH 60`. The G3 was first brought from 8.00.00b2 to the tree's 8.00.00b7 (its options saved to
the card and loaded back, as a flash resets them).

**HDMI sound on the G3 works with the firmware as it is:** radio.app played a file and a station through the
monitor (Peter, by ear), at the rate `audio_start` gave it, 44,117 Hz.

**With the firmware as it is** (a program's stream not sent to the speaker), the WiFi's rate measured by radio.app
fetching a 50 MB file with no sound:

| The speaker | WiFi, each second | Average |
|---|---|---|
| Connected, silent | 0 to 50 KB/s for 14 s, then 190 to 440 | 140 KB/s over 30 s |
| A tone playing to it (PLAY TONE, started at the prompt) | 99, 125, 85, then 15 to 80, then nothing for the last 8 s | 25 KB/s over 25 s; the speaker dropped 0.4% of its samples |

**Then a test build** (four files of the CMM2's tree, 20 lines, not committed and since taken off the board):

- `ld_make_dma` (`Src/Loader.c`) puts the stream's frames in Bluetooth's ring, and `bt_audio_playing` lists
  `P_STREAM`, as the review above proposed.
- `LoaderNetPoll` (`Src/net/LoaderNet.c`) calls `bt_audio_service`. The review missed this: `BtPoll` is not called
  while a loadable program runs (main.c), so nothing started the speaker's stream again once it had paused, or set
  the chip's mode. Without it the first station was silent while the app played happily to the DACs.
- `btc_mode` while the speaker streams taken from a variable that BASIC can POKE (`WEB IOVAR` is not in the CMM2's
  build of WiFi.c).

| Test, with the test build | Result |
|---|---|
| An MP3 file from the card through radio.app | Heard from the speaker (Peter). The ring ran empty 28 times in 20 s and 0.9% of the samples were dropped: a stream's frames come 1024 at a time, and the ring's 1536 behind is not enough |
| A 128 kbit/s MP3 station over HTTPS, the firmware's mode 3 while the speaker streams | Silent. The WiFi brought 43 KB in 60 s where the station sends 960, so the app never had enough to start. The stream never stops (a program's is silence when it has nothing), so the mode never goes back |
| The same station, mode 5 | A short burst of sound, then buffering, over and over (Peter, by ear). No figures: the run was stopped |

- **A program's sound to a speaker works,** and is worth having for programs that do not use the network: Peter
  would look at it again later. It needs the three things above done properly (the ring deeper for a stream; the
  stream's service called while a program runs), and the same on the PicoMite.
- **A live station to a speaker does not work, and no setting tried makes it:** with the air given to Bluetooth
  the WiFi gets nothing, and shared, it does not get a steady 16 KB/s. It is the device's limit, one radio, as
  Peter suspected. Modes 4 and 1, a lower SBC bitpool and a low-rate station were not tried.
- **Podcasts fetched first and then played** remain possible, since nothing needs the WiFi while they play.
- **To try when the new G3 arrives (Peter's idea):** two CYW43s on different pins, one for the WiFi and one for
  Bluetooth, each with the air to itself. The driver and BTstack's transport each assume one chip today.

### The screens, the volume kept, and the best rate a station has (7 December)

Peter: "carry on with the menu screens, add memory of volume into the station config file ... Important is things
like BBC RADIO 3 in full stereo at as high a bandwidth as possible."

- **Step 4, the screens** (`ui.c`, `screen.c`): one screen, with the title, Stations and Podcasts, the list, what is
  playing (state, name, title or place, format, the sound in hand, the volume), a line for notices and typing, and
  the keys. It is drawn on the frame buffer the loader gives (the PicoMite has no drawing services for a program),
  in Spleen's 8x16 characters: 80 x 30 cells on the PC3 (MODE 3, 16 colours), 100 x 37 on the CMM2 (MODE 1).
  - **What plays goes on while the lists are looked through:** one loop pumps the source and the player, takes the
    keys and draws what has changed; a search or a feed is read by `source_fetch`, whose idle hook pumps the sound
    while it waits.
  - **Keys** come from the machine's keyboard as MMBasic's codes and from the serial console as escape sequences,
    which the program reads itself. What the text menus printed still goes to the serial console only.
  - **Tested** on the PC3 and the G3 from a script (`tools/session.py`), each screen saved to a file by the program
    (Ctrl-P) and fetched back to look at: the favourites, a search of the directory, BBC Radio 3 played and kept,
    the volume changed, the podcasts, a podcast's episodes read while the station played. Nobody has yet used it
    from a keyboard on the machine.
  - `-text` keeps the questions-and-answers menus, which is also what a PC build has.
- **One screen for every machine, 320 pixels wide** (Peter, later the same day: "If you ran the PC3 and CMM2 in
  320x240 modes then the same screens could be used for all versions. It would also in future allow a dedicated
  player with a ILI9341 screen"). The grid is now 6x12 cells in Spleen's 6x12, 53 across: 20 rows on 320x240 (the
  PC3's MODE 2 in 16 colours; the CMM2's MODE 7) and 26 on the PicoMitePicoCalc's 320x320 buffered panel (the
  loader's MODE 5, sent to the glass from the poll service), where the list is simply longer. The 640x480 and
  800x600 layouts described above were replaced by it.
  - **The PicoMitePicoCalc** (RP2350B at 436 MHz, WiFi, PWM sound, the card on SPI): its firmware was built from
    the tree and put on by `UPDATE FIRMWARE` and the UF2 copied to the drive that appears (RC1 to RC2; its options
    and the BASIC program in its memory were kept, the program saved to the card first). radio.app then ran as
    built for the PC3, with no change for the machine: the directory searched, BBC Radio 3 at 320 kbit/s with no
    underrun, favourites kept, a podcast followed and its episodes read while the station played.
  - **The PC3** in MODE 2: the same, a station playing through a search and a podcast's feed.
  - **The CMM2 (a G3) in MODE 7:** the same again.
  - `docs/radio_screens` has the screens of all three, saved by the program (Ctrl-P) and doubled in size:
    the favourites with a station playing, a search's results, a podcast's episodes.
- **The volume** is the first line of `stations.txt` (`volume=NN`), read at the start and written when it has
  changed. It is 50 the first time, not 100.
- **The best rate.** The BBC's HLS has a master playlist with 48 and 96 kbit/s HE-AAC and 128 and 320 kbit/s
  AAC-LC, all 48 kHz stereo; there is nothing higher in HLS. The directory's entries each name one of those rates.
  - A media playlist of that kind (a Unified Streaming origin: `.../name.isml/name-audio=96000.norewind.m3u8`) is
    now opened from its master (`.../name.isml/.m3u8`), so the highest rate within `-bw` plays whichever entry was
    chosen. If the master is not there, the address as given is used.
  - **A link too slow for the rate** shows as the sound running dry: twice in 90 s, and the next rate down is
    taken from the master, and so on down. Seen working on the PC3 while its WiFi was poor: 320, then 128, then 96.
  - **BBC Radio 3 on the PC3:** AAC-LC, 48 kHz stereo, 322 kbit/s, a minute with no underrun, 24% of the
    processor, opened from the directory's 96 kbit/s entry.
- **The PC3's own Bluetooth cost it its WiFi** (Peter's question, and right). With `OPTION RADIO` at its default
  the WiFi brought 20 to 40 KB/s at best and often nothing for seconds, once a Bluetooth speaker was switched on
  in the room; with `OPTION RADIO WEB` it was steady again (100 KB/s into the decoder, which is the decoder's
  limit). It had been fast that morning with Bluetooth on, so what the chip's Bluetooth half was doing is not known.
- **The directory's HLS entries** are now listed as "HLS" with the rate their address names, in place of "UNKNOWN".

**How many stations play?** The PC build, 8 s each, 7 December (the same decoders and source code as the boards;
the home network was congested for part of the run, which is most of the "slow" ones):

| | The 200 most clicked | 200 at random |
|---|---|---|
| Played | 172 (86%) | 173 (87%) |
| Recognised and playing, but under 5 s of sound in the 8 s | 9 (4.5%) | 13 (6.5%) |
| The server refused, or the address has gone (401, 403, 404) | 8 (4%) | 5 (2.5%) |
| No connection or no answer in 8 s | 8 (4%) | 7 (3.5%) |
| Ogg, Opus or FLAC: not played | 2 (1%) | 1 (0.5%) |
| Connected, nothing recognised | 1 | 0 |

So about nine stations in ten play. Of the rest, most are the station's own doing (gone, refusing, or slow to
answer); the formats the app does not play are about one in a hundred of what the directory lists as working.

### The guides and the announcement (7 December)

- **The PicoMite App User Guide** (`docs/PicoMite_App_User_Guide.md`, and its PDF) has a chapter, Internet Radio,
  and the program's lines in its Introduction, its PicoCalc chapter and its licences.
- **The Colour Maximite 2 App User Guide** (the CMM2 tree's `docs/apps/text/16_radio.md`, and its Word document
  and PDF) has the same chapter for that machine.
- **The announcement for the Back Shed forum** is `docs/Internet_Radio_Forum_Announcement.txt`, in the forum's
  markup, with the pictures of `docs/radio_screens` named where they go.
- **Not done:** the radio folder (radio.app, cacert.pem and the licences' texts) is not yet in either machine's
  programs zip.

### Going back: a concert from its start (7 December)

Peter: "The use case is to start a radio 3 concert from the beginning when I can only start listening half way
through ... it is 19:30 and I want to start playback from 19:00." He proposed recording a two-hour loop to the card.

- **For the BBC no recording is needed.** The playlist the app already reads for a BBC station
  (`.../bbc_radio_three-audio=320000.m3u8`, the one its master lists) names every segment the BBC still keeps:
  3,375 of them, 6.4 s each, 5.9 hours, at the full 320 kbit/s, each with its time of day. The app had only ever
  begun three segments from the end. So half past seven can go back to seven whether or not the radio was on.
- **What was added** (`source.c`): `hls_seek` moves the next segment to fetch back or on within what the playlist
  lists, and drops what was waiting to be played; `source_behind` gives how far behind the live end the sound is and
  how much is kept; `-back MINUTES` begins a station behind. In the screens `B` asks for minutes or a time of day,
  `,` and `.` move 30 s, `[` and `]` five minutes, `L` goes to the live end, and the line under the station's name
  says how far behind it is. The playlist is read again only when the next segment is not in it, so a station
  played behind costs no more than one played live.
- **The app knows from the playlist alone:** how much a station keeps is the sum of its segments' lengths. Nothing
  is listed by hand.
- **Who keeps what** (`tools/hlswindow.py`, the directory's 76 most clicked HLS stations that answered): 10 keep an
  hour or more, all of them the BBC's (its radio stations 5.9 to 6.0 hours); 9 keep one to ten minutes; 57 keep
  under a minute. A plain stream keeps nothing.
- **Tested** on the PC build: Radio 3 from the live end, from 30 minutes back ("30:17 behind the live end (it keeps
  6:00:00)") and from 5 hours back, with no decoder error; a station that keeps nothing, and a plain stream, play
  as before.
- **And on the three machines:** Radio 3 begun 30 minutes back on the PC3, 60 on the PicoCalc and 120 on the G3,
  each with no underrun. From the PC3's screen: `B` and 30 ("0:29:51 behind live (of 6:00 kept)"), `B` and a time
  of day 45 minutes before the board's clock (0:45:53), `]` (0:41:02) and `L`. `docs/radio_screens` has the first.
- **Half an hour without a break,** the same day, before this was added: Radio 3 at 320 kbit/s on the PC3 (24% of
  the processor), an MP3 station at 128 on the PicoCalc and an HE-AAC station over HTTPS on the G3, each 1800 s with
  no underrun, no decoder error, one connection and no drop.
- **A fault of the same morning's found by it.** That long playlist is 217 KB, and at the live end it is read again
  every six seconds: 34 KB/s on top of Radio 3's 40, since the BBC's stations were first opened from their master.
  Playlists are now asked for compressed (it is 9.5 KB so), and the buffer for one is 768 KB, not 256.
- **A loop on the card, for the stations that keep nothing, was not built.** It is practical: the stream as it
  arrives written round a file of a set size, an index of time against place kept in memory, and the player
  reading from the file behind the writer, as an episode is already played while it downloads. Two hours is 58 MB
  at 64 kbit/s, 115 MB at 128 and 288 MB at 320; a card takes that many times faster than it arrives. It can only
  go back to when the station was tuned in, where the BBC's goes back six hours regardless.

### Decisions made in Peter's absence

Each can be undone; none changed the firmware or a board's options.

| Decision | Why | To review |
|---|---|---|
| The source lives once, in the PicoMite's tree (`apps/radio`, `apps/codecbench`); the CMM2's is built from it with `make.py cmm2` and the CMM2 tree's SDK and apps/curl | One copy cannot drift | Whether the CMM2's tree should have its own make.py that reads it |
| Helix is the default AAC decoder on both; `aac=faad` builds with libfaad3 | Helix is proven on the RP2350 and exact; libfaad3 has not run on a PicoMite | libfaad3 for the CMM2, where it costs 21% at worst and plays HE-AAC v2 in stereo. Its LGPL then covers the whole program |
| libcurl as curl.app builds it | As the study recommended | |
| Text menus first, screens later | They could be tested over the serial console with nobody at the board | The screens (step 4) |
| With no `cacert.pem` found, certificates are not checked, and it says so | A radio that will not play is worse than one that trusts a stream's server | Whether to refuse instead |
| The User-Agent is `radio.app/0.1` | Nothing that names Peter or the project is sent | The directory asks for a descriptive one; and its "click" count is not yet reported back |
| Playing starts with 1.5 s decoded and 4 s in hand; the clock trim is slow (a minute's smoothing, 500 parts in a million at most) and off for HLS and files | The first, faster trim chased the network's bursts | |
| An HLS station offering several rates is played at the highest up to 400 kbit/s (`-bw`) | The BBC's 320 kbit/s plays on a G2 | A lower default for the PicoComputer 3 |
| (7 Dec) On the PicoMite, radio.app leaves out apps/curl's stdio wrappers (16 KB file buffers, Ctrl-C while printing) and its card writes go 2 KB at a time (`writes=direct` builds it the other way) | `bounce.c` must wrap `_write`, and the linker takes one wrapper; writes from PSRAM lost the HDMI picture | Nothing once the driver is fixed |
| (7 Dec) On the PicoMite, 52 KB of the SRAM heap is the decoders' (60 KB with the rest of the SRAM part) and the 64 KB stack goes to PSRAM | The decoder's state in SRAM is worth a factor of 2 or more; 80 KB left the sound service no room | 80 KB (`arena=80000`) on a board whose heap has room: HE-AAC at 23% for 32% |

### What is left

- **The PicoCalc,** and a PC3 at other resolutions (the SRAM heap is smaller at some).
- **Bluetooth sound** (below): for programs without the network, a firmware change on each machine; not for a
  live station, on one radio.
- **The app now needs V8.00.00RC2 or later on a board with the card on SDIO:** its work-round (`bounce.c`) was
  taken out on 7 Dec, at Peter's instruction, once the driver was fixed. A program cannot ask the firmware its
  version (the services table is at version 1 either side), so it does not check. The other variants with the
  SDIO driver want building with the fix.
- **A G1 and a G3** have not been tried.
- **Long runs:** twelve hours on one station; the Wi-Fi switched off and on.
- **Listening:** every test so far was by the numbers (frames decoded, samples compared, underruns counted). Nobody
  has heard it.
- **Podcasts' wider test:** the UK's top 20, an episode over 100 MB.
- **Step 6** (Ogg, FLAC, MP4, recording, the sleep timer, the guide's chapter); the screens used from a keyboard
  on the machine, and a mouse.

Left on the CMM2's card by the tests, in `A:/radio`: `stations.txt` (one favourite), `podcasts.txt` (one podcast)
and `pod/794a8bbd.mp3.part` (17 MB of an episode, with its `.pos`).

## Sources

- The radio-browser directory's full list of working stations (`/json/stations?hidebroken=true`), and probes of
  600 plain streams, 300 HLS stations and 500 HTTPS hosts chosen at random from it; Apple's UK top 100 podcasts
  chart and each one's feed and newest episode. All on 6 Dec 2026, from the PC.
- BackgroundAudio's timings on the RP2040 and RP2350 (github.com/earlephilhower/BackgroundAudio); RealNetworks'
  Helix AAC figures; libfaad3's documentation (github.com/FreewareAdvancedAudio/faac, docs/libfaad.md); esphome's
  micro-opus and micro-vorbis benchmarks; the Opus list's Cortex-M4 timings (Feb 2018); RFC 8216.
- This tree: loader/pmimg.h, misc/Loader.c, misc/LoaderNet.c, io/Audio.c, net/MMTCPclient.c, configuration.h,
  apps/curl, apps/spectrum/make.py, apps/c64/make.py, docs/PicoMite_App_User_Guide.md,
  docs/PC3_All_In_Build_Design_Review.md.
- The CMM2's tree: Inc/cmm2img.h, Src/Loader.c, Src/net/LoaderNet.c, docs/Web_Plan.md, docs/Web_Browser_Study.md,
  docs/G3_HDMI_Audio_Plan.md, docs/loadable/text.
