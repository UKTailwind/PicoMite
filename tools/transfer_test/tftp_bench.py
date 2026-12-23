"""tftp_bench.py HOST [--sizes ...] [--reps N] [--dirs A:,B:] [--out FILE]

TFTP throughput benchmark for a WEB-build PicoMite. For each destination,
size and repetition: write seeded random data (WRQ), read it back (RRQ),
compare byte for byte. Times every block: for a write, DATA sent -> its ACK;
for a read, ACK sent -> next DATA. Duplicate ACKs are ignored (no resend, so
no Sorcerer's Apprentice); a block is resent only after RTO without its ACK.
"""
import argparse
import json
import random
import re
import socket
import statistics
import struct
import subprocess
import time

RRQ, WRQ, DATA, ACK, ERROR = 1, 2, 3, 4, 5
BLOCK = 512


class Busy(Exception):
    pass


def unpack(pkt):
    op = struct.unpack("!H", pkt[:2])[0]
    if op == ERROR:
        msg = pkt[4:].split(b"\0")[0].decode("latin-1")
        if "one connection" in msg:
            raise Busy(msg)
        raise RuntimeError("board error: %s" % msg)
    return op, struct.unpack("!H", pkt[2:4])[0], pkt[4:]


def request(sock, host, op, name, rto):
    """Send RRQ/WRQ; the reply comes from the port every later packet goes to."""
    for _ in range(5):
        sock.sendto(struct.pack("!H", op) + name.encode() + b"\0octet\0", (host, 69))
        try:
            return sock.recvfrom(2048)
        except socket.timeout:
            continue
    raise RuntimeError("no answer to the request")


def put(host, name, data, rto):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(rto)
    st = {"rtt": [], "retx": 0, "dup": 0}
    try:
        t0 = time.perf_counter()
        pkt, peer = request(s, host, WRQ, name, rto)
        op, n, _ = unpack(pkt)
        if op != ACK or n != 0:
            raise RuntimeError("expected ACK 0")
        st["setup"] = time.perf_counter() - t0
        blk, off = 0, 0
        while True:
            blk += 1
            chunk = data[off:off + BLOCK]
            out = struct.pack("!HH", DATA, blk & 0xFFFF) + chunk
            tries = 0
            ts = time.perf_counter()
            s.sendto(out, peer)
            while True:
                try:
                    r, _ = s.recvfrom(2048)
                except socket.timeout:
                    tries += 1
                    st["retx"] += 1
                    if tries > 20:
                        raise RuntimeError("no ACK for block %d" % blk)
                    ts = time.perf_counter()
                    s.sendto(out, peer)
                    continue
                op, n, _ = unpack(r)
                if op == ACK and n == blk & 0xFFFF:
                    st["rtt"].append(time.perf_counter() - ts)
                    break
                st["dup"] += 1
            off += len(chunk)
            if len(chunk) < BLOCK:
                break
        st["elapsed"] = time.perf_counter() - t0
        return st
    finally:
        s.close()


def get(host, name, rto):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(rto)
    st = {"rtt": [], "retx": 0, "dup": 0}
    out = bytearray()
    try:
        t0 = time.perf_counter()
        ts = t0
        pkt, peer = request(s, host, RRQ, name, rto)
        want = 1
        while True:
            op, n, body = unpack(pkt)
            if op != DATA:
                raise RuntimeError("expected DATA")
            if n == want & 0xFFFF:
                st["rtt"].append(time.perf_counter() - ts)
                out += body
                want += 1
            else:
                st["dup"] += 1
            ts = time.perf_counter()
            s.sendto(struct.pack("!HH", ACK, n), peer)
            if n == (want - 1) & 0xFFFF and len(body) < BLOCK:
                break
            tries = 0
            while True:
                try:
                    pkt, peer = s.recvfrom(2048)
                    break
                except socket.timeout:
                    tries += 1
                    st["retx"] += 1
                    if tries > 20:
                        raise RuntimeError("board stopped after block %d" % (want - 1))
                    ts = time.perf_counter()
                    s.sendto(struct.pack("!HH", ACK, (want - 1) & 0xFFFF), peer)
        st["elapsed"] = time.perf_counter() - t0
        return st, bytes(out)
    finally:
        s.close()


def retry_busy(fn, *a):
    for wait in (0.05, 0.1, 0.2, 0.4, 0.8, 1.6, 3.0, 5.0, 5.0):
        try:
            return fn(*a)
        except Busy:
            time.sleep(wait)
    raise RuntimeError("board stayed busy")


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p))]


def summary(st, size):
    r = [x * 1000 for x in st["rtt"]]
    return {"kbs": size / st["elapsed"] / 1024, "elapsed": st["elapsed"], "blocks": len(r),
            "med": statistics.median(r), "p95": pct(r, .95), "p99": pct(r, .99), "max": max(r),
            "over20": sum(1 for x in r if x > 20), "retx": st["retx"], "dup": st["dup"]}


def ping(host, n=30):
    o = subprocess.run(["ping", "-n", str(n), host], capture_output=True, text=True).stdout
    times = [int(x) for x in re.findall(r"time[=<](\d+)ms", o)]
    lost = re.search(r"Lost = (\d+)", o)
    return {"n": len(times), "min": min(times) if times else None, "med": statistics.median(times) if times else None,
            "max": max(times) if times else None, "lost": int(lost.group(1)) if lost else None}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("host")
    ap.add_argument("--sizes", default="65536,524288,2097152")
    ap.add_argument("--reps", type=int, default=3)
    ap.add_argument("--dirs", default="A:,B:")
    ap.add_argument("--rto", type=float, default=1.0)
    ap.add_argument("--out")
    a = ap.parse_args()
    results = {"ping_before": ping(a.host), "runs": []}
    print("ping before:", results["ping_before"])
    hdr = "%-3s %8s %3s %-4s %7s %7s %6s %6s %6s %7s %5s %4s %4s %s"
    print(hdr % ("dst", "size", "rep", "dir", "KB/s", "secs", "med", "p95", "p99", "max ms", ">20ms", "retx", "dup", "check"))
    for d in a.dirs.split(","):
        for size in [int(x) for x in a.sizes.split(",")]:
            reps = a.reps if size <= 524288 else max(1, a.reps - 1)
            for rep in range(reps):
                data = random.Random(size * 31 + rep).randbytes(size)
                name = "%s/tb_%d_%d.bin" % (d, size // 1024, rep)
                pst = retry_busy(put, a.host, name, data, a.rto)
                time.sleep(0.3)
                gst, back = retry_busy(get, a.host, name, a.rto)
                ok = back == data
                for kind, st in (("put", pst), ("get", gst)):
                    sm = summary(st, size)
                    sm.update(dst=d, size=size, rep=rep, dir=kind, ok=ok)
                    results["runs"].append(sm)
                    print(hdr % (d, size, rep, kind, "%.1f" % sm["kbs"], "%.2f" % sm["elapsed"], "%.1f" % sm["med"],
                                 "%.1f" % sm["p95"], "%.1f" % sm["p99"], "%.0f" % sm["max"], sm["over20"],
                                 sm["retx"], sm["dup"], "OK" if ok else "MISMATCH"))
                time.sleep(0.3)
    results["ping_after"] = ping(a.host)
    print("ping after:", results["ping_after"])
    if a.out:
        json.dump(results, open(a.out, "w"), indent=1)


if __name__ == "__main__":
    main()
