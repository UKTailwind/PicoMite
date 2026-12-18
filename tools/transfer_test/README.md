# transfer_test: TFTP server tests and ZMODEM tools

Test scripts for a PicoMite's file transfers, kept from the `ymodem-uart`
branch when YMODEM was removed (18 December 2026). They run on the PC, with
the repository's `.venv-1` Python (`pyserial`), and talk to a board over its
serial console and, for TFTP, its WiFi.

| Script | What it does |
|---|---|
| `tftp_err_test.py PORT HOST` | The board's TFTP server: failed opens answer the client with a TFTP error, leave `MM.ERRNO` alone and never stop a running program (issues #170, #171). Its puts to B: need an SD card. |
| `tftp_drive_test.py PORT HOST` | The board's TFTP server: a name `"X:/name"` reaches drive X whatever the console did last (no-argument commands, errors, EDIT, XMODEM). Needs an SD card on B:. |
| `tftp_bench.py HOST [--sizes ...] [--reps N] [--dirs A:,B:] [--out FILE]` | TFTP throughput: writes and reads back seeded random data, timing every block. |
| `zl.py BAUD LOCAL DEVPATH [SZOPTS...]` | Sends LOCAL with real lrzsz `sz` (in WSL) to the board's `ZMODEM RECEIVE "DEVPATH"`, then checks it over TFTP. Uses `bridge.py`, `wsl_listen.py` and `zcheck.py`. |
| `bridge.py COMPORT BAUD "COMMAND" TCPPORT [LOG]` | Types the command at the board's prompt, then relays the serial port to a TCP listener, logging every byte. `DROP_EVERY` / `FLIP_EVERY` inject faults. |
| `wsl_listen.py PORT CMD...` | Runs inside WSL: runs CMD (lrzsz) on a pseudo-terminal relayed to one TCP connection. |
| `zcheck.py LOCAL DEVPATH` | Fetches DEVPATH from the board over TFTP and compares it with LOCAL. |
| `zdecode.py BRIDGELOG [--all]` | Turns a `bridge.py` log of a ZMODEM session into a timeline of headers and data. |

The TFTP tests and `bridge.py` use `Bas/elite_tools/pc3.py` for the console.
`zl.py` and `zcheck.py` still name the board they were written for (COM16,
192.168.1.199), and `zl.py` expects lrzsz built in WSL under
`$HOME/ytools/root/usr/bin`: change those for another board or PC.
