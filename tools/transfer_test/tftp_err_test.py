"""tftp_err_test.py PORT HOST - failed TFTP opens must answer the client with a
TFTP error, leave MM.ERRNO alone, and never stop a running program."""
import os
import re
import socket
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, r"D:\Dropbox\PicoMite\PicoMite\Bas\elite_tools")
import pc3  # noqa: E402
import tftp_bench as tb  # noqa: E402

port, host = sys.argv[1], sys.argv[2]
fails = []


def check(label, got, want):
    ok = got == want
    print("%-52s %-28s %s" % (label, got, "OK" if ok else "FAIL (want %s)" % want))
    if not ok:
        fails.append(label)


def tftp_try(op, name, data=b"e" * 300):
    """'error: <msg>' if the board answered with a TFTP error, 'timeout' if it
    never answered, 'ok' if the transfer worked."""
    try:
        if op == "get":
            tb.get(host, name, 1.0)
        else:
            tb.put(host, name, data, 1.0)
        return "ok"
    except tb.Busy as e:
        return "busy"
    except RuntimeError as e:
        m = str(e)
        if m.startswith("board error:"):
            return "error"
        return "timeout"


b = pc3.PC3(port)
b.attention()
# MM.ERRNO is only cleared by RUN: start from a clean, known state
b.upload("PRINT \"ready\"\n")
b.run(10)
for op, name in (("get", "A:/tdnosuch.bin"), ("get", "B:/tdnosuch.bin"),
                 ("put", "A:/tdnodir/x.bin"), ("put", "B:/tdnodir/x.bin"), ("put", "Z:/x.bin")):
    got = tftp_try(op, name)
    time.sleep(0.3)
    con = pc3.ANSI.sub("", b.drain(0.4)).strip().replace("\n", " | ")
    check("%s %s -> client sees" % (op, name), got, "error")
    print("      board console: %s" % (con[:110] or "(nothing)"))
out = b.cmd("PRINT MM.ERRNO; \"|\"; MM.ERRMSG$")
check("MM.ERRNO after the failures", out.strip().splitlines()[-1].replace(" ", ""), "0|")

check("normal put A:/tdok.bin after the failures", tftp_try("put", "A:/tdok.bin"), "ok")
check("normal put B:/tdok.bin after the failures", tftp_try("put", "B:/tdok.bin"), "ok")
time.sleep(0.3)
b.drain(0.3)

# a running program must not be stopped by someone else's failed transfer
prog = 'FOR i = 1 TO 60\n  PAUSE 100\nNEXT\nPRINT "DONE"; MM.ERRNO\n'
b.upload(prog)
b.drain(0.1)
b.send_line("RUN")
time.sleep(0.8)
results = []
for op, name in (("get", "A:/tdnosuch.bin"), ("get", "B:/tdnosuch.bin"), ("put", "B:/tdnodir/x.bin"),
                 ("put", "A:/tdrun.bin")):
    results.append(tftp_try(op, name))
    time.sleep(0.3)
out = b.wait_prompt(20)
clean = " | ".join(l.strip() for l in out.splitlines() if l.strip())
m = re.search(r"DONE\s*(-?\d+)", out)
check("program ran to the end during failed transfers", "DONE %s" % m.group(1) if m else "stopped", "DONE 0")
print("      program output: %s" % clean[:200])
check("transfers during the program", ",".join(results), "error,error,error,ok")

print("RESULT:", "ALL OK" if not fails else "FAILED: %s" % fails)
for d in ("A:", "B:"):
    for n in ("tdok.bin", "tdrun.bin"):
        if (" " + n) in b.cmd('FILES "%s/%s"' % (d, n), timeout=20):
            b.cmd('KILL "%s/%s"' % (d, n))
b.close()
