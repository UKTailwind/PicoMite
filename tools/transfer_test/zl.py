"""zl.py BAUD LOCAL DEVPATH [SZOPTS...] - send LOCAL with real lrzsz sz (in WSL) through
bridge.py to the board's ZMODEM RECEIVE "DEVPATH", then verify over TFTP.
Every process is bounded and cleaned up, and the board is left at its prompt.
Fault injection: set DROP_EVERY / FLIP_EVERY in the environment (bridge.py reads them)."""
import os
import subprocess
import sys
import time

import serial

SP = os.path.dirname(os.path.abspath(__file__))
WSP = "/mnt/c" + SP[2:].replace("\\", "/")
PY = r"D:\Dropbox\PicoMite\PicoMite\.venv-1\Scripts\python.exe"

baud, local, dev = sys.argv[1], sys.argv[2], sys.argv[3]
szopts = " ".join(sys.argv[4:])
wlocal = "/mnt/c" + os.path.abspath(local)[2:].replace("\\", "/")
err = os.path.join(SP, "sz_err.txt")
log = os.path.join(SP, "bridge_zl.log")

lst = subprocess.Popen(["wsl.exe", "-e", "bash", "-c",
                        "python3 %s/wsl_listen.py 7000 $HOME/ytools/root/usr/bin/sz %s %s 2> %s/sz_err.txt"
                        % (WSP, szopts, wlocal, WSP)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
time.sleep(4)
t0 = time.time()
try:
    br = subprocess.run([PY, "-I", os.path.join(SP, "bridge.py"), "COM16", baud,
                         'ZMODEM RECEIVE "%s"' % dev if dev != "-" else "ZMODEM RECEIVE", "7000", log],
                        capture_output=True, text=True, errors="replace", timeout=90)
    for line in br.stdout.splitlines():
        if any(k in line for k in ("relay", "giving", "faults", "console")):
            print("bridge:", line[:200])
except subprocess.TimeoutExpired:
    print("bridge: TIMED OUT")
print("elapsed %.1fs" % (time.time() - t0))
try:
    out, _ = lst.communicate(timeout=10)
    print("wsl:", out.decode(errors="replace").strip().splitlines()[-1:])
except subprocess.TimeoutExpired:
    lst.kill()
    print("wsl: listener killed")
try:
    txt = open(err, "rb").read().decode(errors="replace").replace("\r", "\n")
    keep = [l for l in txt.splitlines() if any(k in l for k in ("BPS", "rror", "ancel", "Retry", "complete", "TIMEOUT", "skip"))]
    print("sz:", " | ".join(keep[-6:]))
except OSError:
    pass
# leave the board at its prompt even if the session stalled
s = serial.Serial("COM16", int(baud), timeout=0.3, write_timeout=2)
s.write(b"\x18" * 8)
time.sleep(0.4)
s.write(b"\x03\r")
time.sleep(0.5)
s.read(65536)
s.write(b"PRINT MM.ERRMSG$\r")
time.sleep(0.6)
print("board MM.ERRMSG$:", repr(s.read(4096).decode(errors="replace").strip().splitlines()[-2:]))
s.close()
if dev != "-":
    subprocess.run([PY, "-I", os.path.join(SP, "zcheck.py"), local, dev], timeout=120)
