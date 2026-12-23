# TFTP client for the WiFi builds: design

Status: implemented 18 December 2026 (net/MMtftpclient.c), as agreed (decisions
at the end), with an ASCII option added after it (decision 7). What was built
differs from the plan in two small points, marked
*As built*; the tests run are in *Testing*.

## The request

A user has asked for a TFTP client on the WiFi builds: the board fetching a
file from a TFTP server, or sending one to it. Today the board can only be the
server: a PC puts files on it and gets files from it (net/MMtftp.c, on unless
`OPTION TFTP OFF`).

## The rule: the server is not touched

The TFTP server is reliable and stays exactly as it is. The client is a
separate piece of code, and none of the server's files or settings change:

- third_party_mod/tftp.c (lwIP's TFTP, which the server runs on): unchanged.
- net/MMtftp.c (the server's callbacks, guard and path checks): unchanged.
- The `TFTP_*` settings in net/lwipopts.h and lwIP's defaults: unchanged.
- How the server starts (`cmd_tftp_server_init` at WiFi connect) and
  `OPTION TFTP`: unchanged.

The client has its own UDP socket on a port of its own, its own state and its
own retry timing. It shares nothing with the server except the network stack
and the file system. The two can even run at the same time.

Before release, a diff of those files against the release shows no change,
and the server's own tests run unchanged.

## In short

- Two new commands, `WEB TFTP GET` and `WEB TFTP PUT`. Each waits until the
  transfer has finished or failed, and a failure is an ordinary MMBasic error
  that `ON ERROR SKIP` can trap.
- A new file, net/MMtftpclient.c, holds the client. It is a small lockstep
  client written for MMBasic, not the client half of lwIP's tftp.c. That
  half has never been used, has faults, and shares its state with the server
  (see *Why not lwIP's client*).
- All file reading and writing happens in the command itself, in the
  foreground. The network callback only hands over the packet. Nothing in the
  client does file I/O inside lwIP, unlike the server.
- **Flash.** WebMiteRP2040 had 72 bytes left on 9 December and
  WebMiteRP2350USB had 196 bytes on 17 December. Every build the client does
  not fit has its `FLASH_TARGET_OFFSET` moved up 16 KB (see *Flash*).

## Builds

`WEB_VARIANTS` in CMakeLists.txt:

| Build | `COMPILE` | Flash left with the client (18 December 2026) |
|---|---|---|
| WebMiteRP2040 | WEB | 6.6 KB |
| WebMiteRP2350 | WEBRP2350 | 7.8 KB (10.3 KB before) |
| WebMiteRP2350USB | WEBUSBRP2350 | 13.7 KB, after its offset moved from 1680 to 1696 KB (1956 bytes short at 1680) |
| PicoMiteHDMIWEB | HDMIWEB | 10.9 KB |
| PicoMitePC3 | PC3 | 6.5 KB |
| PicoMitePicoCalc | PICOCALC | 25.4 KB |

## The commands

```
WEB TFTP GET server$, remote$ [, local$] [, ASCII]
WEB TFTP PUT server$, local$ [, remote$] [, ASCII]
```

- `server$` is an IP address or a host name. A name is looked up by DNS, as
  `WEB OPEN TCP CLIENT` does, waiting up to 5 seconds. The server's port is
  always 69: there is no way to give another.
- `remote$` is the file's name as the server knows it, sent unchanged (up to
  255 characters). Many servers take a path relative to their own root
  directory.
- `local$` is a file on A:, B: or C:, named as `OPEN` takes it. If it is
  left out, the last part of the other name is used, in the current
  directory: `WEB TFTP GET "10.0.0.5", "cfg/net.txt"` writes `net.txt`.
- The source comes first and the destination second, as in `COPY`.
- Transfers are binary ("octet" mode) unless `ASCII` is given: every byte
  goes as it is. `ASCII` asks for netascii, in which a line ends CR LF on
  the wire and a CR on its own is CR NUL; the server converts to and from
  its own line ends, so a text file on a Linux server (LF) arrives with the
  CR LF of the PicoMite's own files, and goes back with LF. The client
  itself only drops the NUL after a CR on a GET, and on a PUT sends a CR on
  its own as CR NUL and an LF on its own as CR LF. The total in the status
  line counts the file's bytes, not the wire's.
- There is no timeout argument. A transfer ends by itself when the server
  stops answering (see *Timing*).
- `OPTION TFTP OFF` turns off the server only. The client works either way.

Examples:

```
WEB TFTP GET "192.168.1.10", "settings.txt", "A:/settings.txt"
WEB TFTP PUT "192.168.1.10", "B:/logs/today.csv", "picomite/today.csv"

ON ERROR SKIP
WEB TFTP GET "fileserver.lan", "update.bas", ASCII
IF MM.ERRNO THEN PRINT "Fetch failed: "; MM.ERRMSG$
```

### What the program sees

- On success, the command prints one status line, such as `TFTP get
  complete, 12345 bytes`, unless status messages are turned off
  (`optionsuppressstatus`, the same switch as the other WEB commands).
- On failure it raises an error. The messages are:

| Cause | Message |
|---|---|
| WiFi not connected | `WIFI not connected` (the existing check in `cmd_web`) |
| Name not found | the TCP client's DNS messages, from the same code |
| Local file cannot be opened | the usual file error, raised before anything is sent |
| The server refused or failed | `TFTP server error: ` + the server's own text, such as `File not found` |
| The server stopped answering | `TFTP timeout` |
| A local read or write failed (drive full) | the file error; the server is told with an error packet first |

- Ctrl-C during a transfer sends the server an error packet so that it stops
  too, closes the local file, deletes the partial download if it was a GET,
  and then breaks as usual.
- **A GET never damages the file it replaces.** It downloads to a temporary
  file beside the destination, named `local$` with `.part` added
  (`settings.txt.part`), and only when the whole file has arrived does that
  replace `local$`. A GET that fails, times out or is stopped deletes the
  `.part` file and leaves any existing `local$` exactly as it was.
  - The drive needs room for both the old file and the new one until the
    rename.
  - If `local$` with `.part` added is too long for a path, the command says
    so before anything is sent.
  - A `.part` file left by a power cut is overwritten by the next GET of the
    same file.
  - On A: (littlefs) the rename replaces the old file in one step. On B: and
    C: (FAT) the old file is deleted first, then the new one renamed: a power
    cut between the two leaves only the `.part` file.
- Files over 32 MB need the block number to wrap past 65535 (512 × 65535
  bytes). The client wraps it at 0, as most servers do. It needs a test.

## Why not lwIP's client

third_party_mod/tftp.c has a client half (`tftp_init_client`, `tftp_get`,
`tftp_put`) that nothing calls. Using it would break the rule above:

- It shares the server's single static `tftp_state` and its socket on port
  69. The server would have to start in a different mode, and the two could
  never run at once.
- Reading it shows faults that would need changing in the file the server
  runs on:
  - A PUT never starts: `blknum` is 1, but the first reply is ACK 0.
  - No timer is armed in client mode, so nothing is ever sent again.
  - A lost request is never resent.
  - Replies are accepted from any host and port.
  - Success and a timeout both end in the same `close` callback, so the client
    cannot tell them apart.
- Its timing (`TFTP_TIMEOUT_MSECS`, 10 s per retry, 5 retries) is shared with
  the server, and is too slow for a client: about a minute to give up.

lwIP's client functions stay unused, and the linker keeps leaving them out.

## How the client works (net/MMtftpclient.c)

The protocol is RFC 1350's lockstep: one packet out, wait for its answer,
then the next. The command runs the whole transfer itself:

1. Parse the arguments with `getcsargs`. One `WEB TFTP` branch goes into
   `cmd_web` (net/WiFi.c), after the `WIFI not connected` check. This is a new
   branch alongside the others, and the server is not involved.
2. Clean up anything left by a transfer that an error ended (see *Clean-up*).
3. Look up the server. Make `tcp_dns_lookup` (net/MMTCPclient.c) shared
   instead of adding a sixth copy of the DNS wait. Its status line names
   the caller ("tcp address ...") and becomes a parameter, as does its
   "dns request failed" error (`tftp dns request failed` here; the TCP and
   TLS clients' text is as it was).
4. Open the local file in the foreground, where errors are ordinary. GET
   creates `local$` + `.part` for writing, after checking that the name fits.
   PUT opens `local$` for reading. The file number is a free one and is not
   visible to the program.
5. Make the client's own pcb: `udp_new_ip_type`, then `udp_bind` to port 0
   so that lwIP picks a free port. RFC 1350 asks the client to use a port of
   its own, and the server's port 69 is not touched. Its receive callback is
   the client's.
6. Send the request (RRQ for GET, WRQ for PUT, "octet") to the server's port 69.
7. The loop, until the transfer ends:
   - Wait for a packet: `cyw43_arch_poll()`, `NetYield()`, and check Ctrl-C.
   - **Receive callback:** keep the first pbuf that arrives and drop any
     more until the loop has taken it. It does nothing else: no file I/O and
     no `error()`.
   - The first reply fixes the server's transfer port. A packet from any
     other address or port gets an error packet back and is dropped, and the
     transfer carries on (RFC 1350, "unknown transfer ID").
   - **GET:** DATA with the expected block number is written to the file
     here, in the foreground. Then the ACK is sent. A block shorter than 512
     bytes ends the transfer. A repeat of the previous block is ACKed again
     and not written.
   - **PUT:** ACK of the expected block: read the next 512 bytes and send
     them. After the short last block's ACK, the transfer ends. A duplicate
     ACK is ignored, not answered with a resend, which avoids RFC 1350's
     "Sorcerer's Apprentice" doubling.
   - **ERROR from the server:** the transfer ends, and the server's text is
     kept for the message.
   - **Nothing within the retry time:** send the last packet again (request,
     DATA or ACK). After the last retry, end with `TFTP timeout`.
8. Remove the pcb, free any pbuf still held, and close the file.
9. GET: on success, replace `local$` with the `.part` file (on FAT, delete
   `local$` if it exists, then rename). On failure, delete the `.part` file.
10. Raise the error, or print the status line.

**Errors inside the loop.** File reads and writes run with
`OptionFileErrorAbort` off and `FSerror` checked, as the server's guard does,
so that a full drive is noticed in time to send the server an error packet,
remove the pcb and close the file before `error()` is raised. Ctrl-C is the
same: `MMAbort` is checked in the loop, cleanup runs, then `CheckAbort()`.

## Timing

These constants live in net/MMtftpclient.c and affect only the client:

- Resend after 2 s without an answer.
- Give up after 5 resends, about 12 s of silence.

For comparison, the server's own timing is lwIP's and stays as it is.

Speed is set by the round trip, one 512-byte block per round trip, like the
server. A later version could ask for larger blocks (RFC 2348 `blksize`)
from servers that offer them. The client is our own code, so that would not
touch the server either. It is not part of this proposal.

## Clean-up after an error, RUN or NEW

- `do_end` (core/Commands.c, around line 3741) already calls
  `close_tcpclient()` on the WiFi builds. A new `tftp_client_stop()` goes
  beside it: it removes the client's pcb, frees a held pbuf and closes the
  file, if any are left.
- `WEB TFTP` calls it at the start as well, for a transfer left behind by an
  error that ended the last one.
- *As built:* it does not delete a GET's `.part` file. Every way out of the
  transfer that the command itself takes (a server error, a timeout, a full
  drive, Ctrl-C) deletes it first; only an error raised from elsewhere
  between the file's opening and the transfer's end could leave one, and the
  next GET of that file replaces it.
- The client has no lwIP timer (its waiting is in the command's own loop), so
  nothing is left to fire after a transfer ends.

## Threads

The transfer runs inside `cmd_web`'s `ThreadNetEnter`, and other threads run
in its `NetYield()`. Only one client transfer runs at a time. *As built:*
there is no `TFTP busy`: `ThreadNetEnter` lets one thread at a time into the
WEB commands, so a second thread's `WEB TFTP` waits for the first to end.

## Flash

net/MMtftpclient.c, the `cmd_web` branch, the shared DNS lookup and the
`do_end` hook are all new code. Measured on the WebMiteRP2350, they take
2.1 KB of flash and 20 bytes of RAM, and the ASCII option 416 bytes more; the
command itself, without ASCII, is 1496 bytes (1616 on
the RP2040). net/MMtftpclient.c is in the `-Os` list in CMakeLists.txt with
MMtftp.c, since none of it is speed-critical.

Decision: every WiFi build gets the client, and every build it does not fit
has its `FLASH_TARGET_OFFSET` moved up one 16 KB step, and no more.

- **WebMiteRP2350USB** was the only one it did not fit: 1956 bytes over at
  1680 KB, so 1696 KB now. **WebMiteRP2040** had room after all: the 72 bytes
  of 9 December were out of date, and it has 7.1 KB left (see *Builds*).
- **What it costs users of a moved build.** A: is 16 KB smaller, and the
  upgrade finds it unformatted. Saved programs, any library and the options
  are lost, so users should back up first. The release notes must say so,
  naming each moved build.
- All 20 builds' margins are checked before the change is committed, as
  for any shared change.

## Testing

Against a PC server (Windows Tftpd64, or tftpd-hpa on Linux), and against a
second PicoMite's own server:

- GET and PUT to and from A:, B: and C:, with sizes 0, 511, 512, 513 bytes,
  1 MB and over 32 MB (block-number wrap). Read each file back and compare.
- Remote file missing; the server refusing a write; the server not running
  (timeout); a host name that does not resolve.
- The local drive filling during a GET: the server must be told, the
  `.part` file deleted and the existing file left as it was.
- A GET over an existing file on A: and on B:, succeeding (the file
  replaced) and failing (the old file untouched, no `.part` left), and a
  `local$` too long for `.part` to be added.
- Ctrl-C mid-transfer in both directions, then the next `WEB TFTP` works.
- Packet loss, using a lossy UDP relay on the PC: dropped requests, DATA and
  ACKs in both directions.
- A PC putting a file onto the board's server while the board's client is
  getting another, to show that the two run side by side.
- `OPTION TFTP OFF`: the client still works.
- `ON ERROR SKIP` with `MM.ERRNO` and `MM.ERRMSG$`; a GET from a second thread;
  RUN, NEW and an error while a transfer is open.
- **The server.** Its files are unchanged (diff), and its existing tests pass
  as before (tools/transfer_test/tftp_err_test.py, tftp_drive_test.py).

### Results (18 December 2026)

On a WebMiteRP2350 (an RP2350B with 16 MB of flash, no SD card), against an
RFC 1350 server in Python on a PC that can drop, repeat and misdirect
packets:

- Sizes 0, 511, 512, 513 and 1536 bytes, 100 KB and 1 MB: each GET to A:,
  then PUT back, came back identical. 1 MB took 17 s to A: (its erases) and
  3 s from it.
- With 5% of the packets lost each way, 10% of DATA and ACKs repeated, and a
  packet from a third port in each transfer (answered "Unknown transfer
  ID"): 513 bytes, 1536 bytes and 100 KB both ways, identical.
- Errors: a missing file, a refused write, a missing local file, a name that
  does not resolve, and a path with no room for `.part` each gave their
  message. A failed GET left the file it would have replaced as it was, and
  a good one replaced it. No `.part` file was ever left.
- A server that does not answer: `TFTP timeout` after 12.1 s, GET and PUT.
- Ctrl-C in a 1 MB GET and PUT, at the prompt and in a running program: the
  prompt 0.1 s later, the server told ("Cancelled"), no `.part`, and the
  next transfer fine.
- In a program: `ON ERROR SKIP` with `MM.ERRNO` and `MM.ERRMSG$`; five GET
  and PUT pairs in a loop; a transfer while the program has a file open.
  `MEMORY` the same before and after 40 transfers.
- The board's server and the client at once: a PC put and fetched 64 KB on
  the board's server during the client's 100 KB GET; both files right.
- `OPTION TFTP OFF`: the client works and port 69 does not answer; with it
  ON again the server put and fetched 200 KB correctly.
- The server's own test (tftp_err_test.py) passes, apart from its put to
  B:, which needs an SD card.

ASCII, with a Python server that converts as tftpd-hpa does, each file
checked against what the netascii rules give: a Unix text file of 150 lines
(4240 bytes on the server, 4390 on the board); a CR LF and a CR NUL split
across two blocks, both ways; a CR at the end of a file; files that come to
exactly 512 bytes on the wire; a CR at the edge of the client's 128-byte
read; 6000 random bytes of CR, LF, NUL and letters, both ways; empty files.
All 16 right, and again with 5% of the packets lost and 10% repeated. A
BASIC program saved on Linux, fetched with ASCII, RUNs; PUT back with ASCII,
the server has its LF file again.

Seen once in the lossy run: the server reported a GET as timed out after
the client had the whole file. The client's ACK of the last block was lost,
and it had already finished, so the server's resend of that block was not
answered. RFC 1350 lets the side that sends the last ACK end at once; a
wait for a resend ("dallying") would add to every GET, so the client does
not wait. The file is complete either way.

Not tried: files over 32 MB (block-number wrap: the drive is too small), B:
and C:, and the other five WiFi builds on a board (they were built, and fit).

## Documentation

- The WEB commands in the user manual, and the help file.
- The `OPTION TFTP` text: one line saying it turns off the server, not
  the client.
- The release notes, including any `FLASH_TARGET_OFFSET` move.

## Decisions (Peter, 18 December 2026)

1. The commands are `WEB TFTP GET server$, remote$ [, local$]` and
   `WEB TFTP PUT server$, local$ [, remote$]`. They go under WEB like the other
   network commands, not as a new top-level keyword.
2. A GET downloads to a `.part` file and renames it at the end, so a failed
   GET leaves the existing file untouched.
3. Every build the client does not fit has its `FLASH_TARGET_OFFSET` moved up
   16 KB. Every WiFi build gets the client.
4. Port 69 only.
5. Resend after 2 s, give up after 5 resends.
6. The TFTP server is not changed in any way.
7. (Added after the first build.) An optional `ASCII` at the end of either
   command asks for netascii; without it a transfer is binary, the default.
