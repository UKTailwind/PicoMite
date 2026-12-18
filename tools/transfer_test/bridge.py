"""bridge.py COMPORT BAUD "BOARD COMMAND" TCPPORT [LOG] - type the command at the
board's prompt, then relay the serial port to a TCP listener (WSL running lrzsz)
until the far end closes, the line is idle for 15 s, or BRIDGE_LIMIT seconds pass.
LOG gets every byte both ways, written as it happens: "time dir hexbytes".
Fault injection on the PC->board direction: DROP_EVERY=N / FLIP_EVERY=N (env)."""
import os
import socket
import sys
import threading
import time

sys.path.insert(0, r"D:\Dropbox\PicoMite\PicoMite\Bas\elite_tools")
import pc3  # noqa: E402

port, baud, command, tcp = sys.argv[1], int(sys.argv[2]), sys.argv[3], int(sys.argv[4])
logf = open(sys.argv[5], "w") if len(sys.argv) > 5 else None
LIMIT = float(os.environ.get("BRIDGE_LIMIT", "60"))
DROP_EVERY = int(os.environ.get("DROP_EVERY", "0"))
FLIP_EVERY = int(os.environ.get("FLIP_EVERY", "0"))
lock = threading.Lock()
last = [time.perf_counter()]


def log(direction, data):
    last[0] = time.perf_counter()
    if logf:
        with lock:
            logf.write("%.4f %s %s\n" % (last[0] - t0, direction, data.hex()))
            logf.flush()


pc3.BAUD = baud
b = pc3.PC3(port)
b.attention()
b.drain(0.1)
b.send_line(command)
t = time.time()
while time.time() - t < 3:          # step over the echo (it may hold a C)
    if b.s.read(1) == b"\n":
        break
sk = socket.create_connection(("127.0.0.1", tcp))
sk.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
t0 = time.perf_counter()
done = threading.Event()


def ser_to_tcp():
    while not done.is_set():
        d = b.s.read(b.s.in_waiting or 1)
        if d:
            log("B>", d)
            try:
                sk.sendall(d)
            except OSError:
                break


th = threading.Thread(target=ser_to_tcp, daemon=True)
th.start()
sent = 0
faults = []
sk.settimeout(0.5)
why = "far end closed"
while True:
    now = time.perf_counter()
    if now - t0 > LIMIT:
        why = "%.0f s limit" % LIMIT
        break
    if now - last[0] > 15:
        why = "15 s of silence"
        break
    try:
        d = sk.recv(65536)
    except socket.timeout:
        continue
    if not d:
        break
    if DROP_EVERY or FLIP_EVERY:
        out = bytearray()
        for x in d:
            sent += 1
            if DROP_EVERY and sent % DROP_EVERY == 0:
                faults.append(("drop", sent))
                continue
            if FLIP_EVERY and sent % FLIP_EVERY == 0:
                faults.append(("flip", sent))
                x ^= 0x04
            out.append(x)
        d = bytes(out)
    log("P>", d)
    b.s.write(d)
el = time.perf_counter() - t0
done.set()
th.join(1)
print("relay closed after %.2fs (%s)" % (el, why))
if faults:
    print("faults injected: %d (%s)" % (len(faults), ", ".join("%s@%d" % f for f in faults[:8])))
sk.close()
try:
    out = b.wait_prompt(15)
    print("console after transfer: %r" % out.strip()[-200:])
except TimeoutError as e:
    print("no prompt:", str(e)[-200:])
b.close()
if logf:
    logf.close()
