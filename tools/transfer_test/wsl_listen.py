"""Run inside WSL: wsl_listen.py PORT CMD... - accept one TCP connection and run CMD
on a raw pseudo-terminal relayed to the socket, so lrzsz sees a terminal device
(as on a real serial port) rather than a pipe: with a pipe, sz ignores the
receiver's buffer length and cannot see the receiver's replies while it streams.
Set WSL_PIPE=1 for the old behaviour (CMD's stdin/stdout on the socket)."""
import os
import pty
import select
import socket
import subprocess
import sys
import time
import tty

port = int(sys.argv[1])
cmd = sys.argv[2:]
ls = socket.socket()
ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
ls.bind(("0.0.0.0", port))
ls.listen(1)
print("listening", port, flush=True)
conn, addr = ls.accept()
conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
t0 = time.time()
if os.environ.get("WSL_PIPE"):
    p = subprocess.run(cmd, stdin=conn.fileno(), stdout=conn.fileno())
    print("exit %d after %.2fs (pipe)" % (p.returncode, time.time() - t0), flush=True)
    sys.exit(0)
master, slave = pty.openpty()
tty.setraw(slave)
p = subprocess.Popen(cmd, stdin=slave, stdout=slave, close_fds=True)
os.close(slave)
conn.setblocking(False)
while True:
    r, _, _ = select.select([master, conn], [], [], 0.2)
    if master in r:
        try:
            d = os.read(master, 65536)
        except OSError:
            d = b""
        if d:
            conn.setblocking(True)
            conn.sendall(d)
            conn.setblocking(False)
    if conn in r:
        d = conn.recv(65536)
        if not d:
            break
        os.write(master, d)
    if p.poll() is not None and master not in r:
        break
print("exit %s after %.2fs (pty)" % (p.wait(), time.time() - t0), flush=True)
conn.close()
