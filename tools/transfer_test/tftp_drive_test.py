"""tftp_drive_test.py PORT HOST - does a TFTP "X:/name" reach drive X whatever
the console last did? Exercises the states that left cmdline NULL or empty."""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, r"D:\Dropbox\PicoMite\PicoMite\Bas\elite_tools")
import pc3  # noqa: E402
import tftp_bench as tb  # noqa: E402

port, host = sys.argv[1], sys.argv[2]
b = pc3.PC3(port)
b.attention()
fails = []


def located(name):
    """FILES output lists the file name only when it exists."""
    a = b.cmd('FILES "A:/td*"', timeout=20)
    bb = b.cmd('FILES "B:/td*"', timeout=20)
    return ("A:" if (" " + name) in a else "") + ("B:" if (" " + name) in bb else "")


def check(label, got, want):
    ok = got == want
    print("%-58s %-8s %s" % (label, got or "nowhere", "OK" if ok else "FAIL (want %s)" % want))
    if not ok:
        fails.append(label)


def put(path, data=b"x" * 1024):
    tb.retry_busy(tb.put, host, path, data, 1.0)
    time.sleep(0.4)
    b.drain(0.3)


def get(path):
    st, data = tb.retry_busy(tb.get, host, path, 1.0)
    time.sleep(0.4)
    b.drain(0.3)
    return data


def error_state():
    b.drain(0.05)
    b.send_line("PRINT 1 +")          # syntax error -> error handler sets cmdline = NULL
    b.wait_prompt(10)


def xmodem_state():
    b.xmodem_send("B:/tdx.bin", b"y" * 256)   # cmd_xmodem ends with cmdline = NULL


b.cmd('DRIVE "A:"')
for n in ["td%d.bin" % i for i in range(1, 9)] + ["tdsame.bin", "tdx.bin"]:
    for d in ("A:", "B:"):
        if (" " + n) in b.cmd('FILES "%s/%s"' % (d, n), timeout=20):
            b.cmd('KILL "%s/%s"' % (d, n), timeout=20)
if " td5.bin" in b.cmd('FILES "B:/tdsub/*"', timeout=20):
    b.cmd('KILL "B:/tdsub/td5.bin"')
if " tdsub" not in b.cmd('FILES "B:/td*"', timeout=20):
    b.cmd('DRIVE "B:" : MKDIR "tdsub" : DRIVE "A:"')
assert located("td1.bin") == "" and located("tdsame.bin") == "", "leftover test files"

b.cmd("PRINT 1")
put("B:/td1.bin")
check("after PRINT 1: put B:/td1.bin", located("td1.bin"), "B:")

xmodem_state()
put("B:/td2.bin")
check("after XMODEM R: put B:/td2.bin", located("td2.bin"), "B:")

error_state()
put("B:/td3.bin")
check("after an error: put B:/td3.bin", located("td3.bin"), "B:")

b.cmd("CLS")
put("B:/td4.bin")
check("after CLS (no arguments): put B:/td4.bin", located("td4.bin"), "B:")

error_state()
put("B:/tdsub/td5.bin")
sub = b.cmd('FILES "B:/tdsub/*"', timeout=20)
check("after an error: put B:/tdsub/td5.bin", "B:" if " td5.bin" in sub else "", "B:")

# same name on both drives, different contents; read each back from an error state
b.cmd("PRINT 1")
put("A:/tdsame.bin", b"A" * 700)
put("B:/tdsame.bin", b"B" * 700)
error_state()
check("after an error: get B:/tdsame.bin", "B:" if get("B:/tdsame.bin") == b"B" * 700 else "?", "B:")
xmodem_state()
check("after XMODEM R: get A:/tdsame.bin", "A:" if get("A:/tdsame.bin") == b"A" * 700 else "?", "A:")

# no prefix follows the current drive; a transfer must not change it
b.cmd('DRIVE "B:"')
error_state()
put("td6.bin")
check("DRIVE B:, after an error: put td6.bin (no prefix)", located("td6.bin"), "B:")
put("A:/td7.bin")
check("DRIVE B:: put A:/td7.bin", located("td7.bin"), "A:")
cwd = b.cmd("PRINT CWD$").strip().splitlines()[-1]
check("current drive after the A: transfer", cwd[:2], "B:")
b.cmd('DRIVE "A:"')

# an unknown drive is refused by the server, and the board stays usable
try:
    put("Z:/td8.bin")
    got = "accepted"
except Exception as e:
    got = "refused"
check("put Z:/td8.bin", got, "refused")
check("console still answers", "yes" if "42" in b.cmd("PRINT 6*7") else "no", "yes")

print("RESULT:", "ALL OK" if not fails else "FAILED: %s" % fails)
b.close()
