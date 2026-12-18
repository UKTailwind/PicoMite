"""zdecode.py BRIDGELOG [--all] - decode a bridge.py log of a ZMODEM session into a
timeline: sender (P>) headers, data subpackets (offsets, terminators) and the board's
(B>) headers."""
import sys

NAMES = {0: "ZRQINIT", 1: "ZRINIT", 2: "ZSINIT", 3: "ZACK", 4: "ZFILE", 5: "ZSKIP", 6: "ZNAK", 7: "ZABORT",
         8: "ZFIN", 9: "ZRPOS", 10: "ZDATA", 11: "ZEOF", 12: "ZFERR"}
TERM = {0x68: "ZCRCE", 0x69: "ZCRCG", 0x6a: "ZCRCQ", 0x6b: "ZCRCW"}
ZDLE, ZPAD = 0x18, 0x2A


class Side:
    def __init__(self, who, out):
        self.who, self.out = who, out
        self.st = "pad"
        self.buf = []
        self.q = False
        self.pos = None   # sender data offset
        self.run = None   # [first_t, start_off, n, bytes, last_t]

    def emit(self, t, msg):
        self.flush_run()
        self.out.append((t, self.who, msg))

    def flush_run(self):
        if self.run:
            t, a, n, nb, lt = self.run
            self.out.append((t, self.who, "  %d subpackets ZCRCG  %d..%d" % (n, a, a + nb)))
            self.run = None

    def header(self, t, kind, raw):
        typ = raw[0]
        p = raw[1] | raw[2] << 8 | raw[3] << 16 | raw[4] << 24
        name = NAMES.get(typ, str(typ))
        self.emit(t, "%-7s %s  pos/flags %d" % (name, kind, p))
        if typ in (4, 10, 2):  # ZFILE, ZDATA, ZSINIT: data subpackets follow
            self.st = "data"
            self.dlen = 0
            self.crcn = 4 if kind == "bin32" else 2
            if typ == 10:
                self.pos = p
            else:
                self.pos = None
        else:
            self.st = "pad"

    def feed(self, t, c):
        st = self.st
        if st == "pad":
            if c == ZPAD:
                self.st = "dle"
        elif st == "dle":
            if c == ZDLE:
                self.st = "frm"
            elif c != ZPAD:
                self.st = "pad"
        elif st == "frm":
            self.buf = []
            self.q = False
            if c == 0x42:
                self.st, self.need, self.kind = "hex", 14, "hex"
            elif c == 0x41:
                self.st, self.need, self.kind = "bin", 7, "bin16"
            elif c == 0x43:
                self.st, self.need, self.kind = "bin", 9, "bin32"
            else:
                self.st = "pad"
        elif st == "hex":
            self.buf.append(c)
            if len(self.buf) == 14:
                try:
                    raw = bytes.fromhex(bytes(self.buf).decode())
                    self.header(t, "hex", raw)
                except ValueError:
                    self.emit(t, "bad hex header")
                    self.st = "pad"
        elif st == "bin":
            if c == ZDLE and not self.q:
                self.q = True
                return
            if self.q:
                c ^= 0x40
                self.q = False
            self.buf.append(c)
            if len(self.buf) == self.need:
                self.header(t, self.kind, bytes(self.buf))
        elif st == "data":
            if c == ZDLE and not self.q:
                self.q = True
                return
            if self.q:
                self.q = False
                if c in TERM:
                    self.term, self.st, self.crcleft = TERM[c], "crc", self.crcn
                    return
                c ^= 0x40
            self.dlen += 1
        elif st == "crc":
            if c == ZDLE and not self.q:
                self.q = True
                return
            self.q = False
            self.crcleft -= 1
            if self.crcleft == 0:
                start = self.pos
                if self.pos is not None:
                    self.pos += self.dlen
                if self.term == "ZCRCG" and start is not None:
                    if self.run is None:
                        self.run = [t, start, 0, 0, t]
                    self.run[2] += 1
                    self.run[3] += self.dlen
                    self.run[4] = t
                else:
                    self.emit(t, "  subpacket %d bytes %s%s" % (self.dlen, self.term,
                                                                "  @%d..%d" % (start, self.pos) if start is not None else ""))
                self.dlen = 0
                self.st = "data" if self.term in ("ZCRCG", "ZCRCQ") else "pad"


out = []
sides = {"P>": Side("sz   ", out), "B>": Side("board", out)}
for line in open(sys.argv[1]):
    parts = line.split()
    if len(parts) < 3:
        continue
    t, d = float(parts[0]), parts[1]
    for c in bytes.fromhex(parts[2]):
        sides[d].feed(t, c)
for s in sides.values():
    s.flush_run()
out.sort(key=lambda x: x[0])
lim = None if "--all" in sys.argv else 120
for t, w, m in out[:lim]:
    print("%8.3f %s %s" % (t, w, m))
print("events:", len(out))
