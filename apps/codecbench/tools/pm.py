"""pm.py: the PicoMite's console from the PC, for sending and running the benchmark (pyserial; the port in PM_PORT,
default COM59, 115200).

    python pm.py cmd "PRINT MM.VER" [...]          commands at the prompt, their output printed
    python pm.py put LOCAL B:/name [...]           files to the card, by XMODEM, each cut back to its exact length
    python pm.py run TIMEOUT 'RUN "x.app", "..."'  one command that may take a while
    python pm.py get B:/name LOCAL [...]           files from the card, by XMODEM

XMODEM pads a file to 128 bytes, and RUN refuses a padded .app, so put sends to a temporary name and has BASIC copy
the exact length."""
import os, re, sys, time
import serial

PORT = os.environ.get('PM_PORT', 'COM59')
ANSI = re.compile(r'\x1b\[[0-9;?]*[A-Za-z]|\x1b[=>]|\r')


def crc16(buf):
    c = 0
    for b in buf:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


class PM:
    def __init__(self):
        self.s = serial.Serial(PORT, 115200, timeout=0.05, write_timeout=5)

    def read(self):
        return self.s.read(4096).decode('latin-1')

    def prompt(self, timeout):
        buf, t0 = '', time.time()
        while time.time() - t0 < timeout:
            t = self.read()
            if t:
                buf += t
                if ANSI.sub('', buf).endswith('> '):
                    time.sleep(0.1)
                    t = self.read()
                    if not t:
                        return ANSI.sub('', buf)
                    buf += t
        raise TimeoutError('no prompt after %d s:\n%s' % (timeout, ANSI.sub('', buf)[-1500:]))

    def line(self, text):
        for ch in text + '\r':
            self.s.write(ch.encode('latin-1'))
            time.sleep(0.002)

    def attention(self):
        self.s.write(b'\x03')
        time.sleep(0.3)
        self.s.reset_input_buffer()
        self.s.write(b'\r')
        return self.prompt(5)

    def cmd(self, text, timeout=15):
        self.s.reset_input_buffer()
        self.line(text)
        out = self.prompt(timeout)
        return '\n'.join(l for l in out.split('\n') if l.strip() not in ('', '>', text.strip()))

    def xsend(self, dev, data):
        SOH, EOT, ACK, NAK, CAN = 1, 4, 6, 0x15, 0x18
        self.s.reset_input_buffer()
        self.line('XMODEM R "%s"' % dev)
        t0, crc = time.time(), None
        while time.time() - t0 < 5:                                 # past the echo of the command
            b = self.s.read(1)
            if not b or b == b'\n':
                break
        while time.time() - t0 < 30 and crc is None:
            b = self.s.read(1)
            if b and b[0] in (ord('C'), NAK):
                crc = b[0] == ord('C')
        if crc is None:
            raise TimeoutError('the board never asked for the file')
        blk = 1
        for pos in range(0, len(data), 128):
            chunk = data[pos:pos + 128].ljust(128, b'\x1a')
            pkt = bytes([SOH, blk & 0xFF, ~blk & 0xFF]) + chunk
            pkt += bytes([crc16(chunk) >> 8, crc16(chunk) & 0xFF]) if crc else bytes([sum(chunk) & 0xFF])
            for _ in range(10):
                self.s.write(pkt)
                self.s.timeout = 5
                r = self.s.read(1)
                self.s.timeout = 0.05
                if r and r[0] == ACK:
                    break
                if r and r[0] == CAN:
                    raise IOError('the board cancelled the transfer')
            else:
                raise IOError('block %d was never acknowledged' % blk)
            blk += 1
        for _ in range(5):
            self.s.write(bytes([EOT]))
            self.s.timeout = 3
            r = self.s.read(1)
            self.s.timeout = 0.05
            if r and r[0] == ACK:
                break
        return self.prompt(30)

    def xrecv(self, dev):
        """a file from the card by XMODEM (CRC): its bytes, padded to 128 as XMODEM leaves them"""
        SOH, STX, EOT, ACK, NAK, CAN = 1, 2, 4, 6, 0x15, 0x18
        self.s.reset_input_buffer()
        self.line('XMODEM S "%s"' % dev)
        time.sleep(0.6)
        self.s.reset_input_buffer()
        data, blk, tries = b'', 1, 0
        self.s.timeout = 3
        self.s.write(b'C')
        try:
            while True:
                h = self.s.read(1)
                if not h:
                    tries += 1
                    if tries > 10:
                        raise IOError('the board sent nothing')
                    self.s.write(b'C' if blk == 1 else bytes([NAK]))
                    continue
                if h[0] == EOT:
                    self.s.write(bytes([ACK]))
                    break
                if h[0] == CAN:
                    raise IOError('the board cancelled the transfer')
                if h[0] not in (SOH, STX):
                    continue
                n = 128 if h[0] == SOH else 1024
                pkt = self.s.read(2 + n + 2)
                if len(pkt) == 2 + n + 2 and pkt[0] == (blk & 0xFF) and crc16(pkt[2:2 + n]) == (pkt[-2] << 8 | pkt[-1]):
                    data += pkt[2:2 + n]
                    blk += 1
                    tries = 0
                    self.s.write(bytes([ACK]))
                elif len(pkt) == 2 + n + 2 and pkt[0] == ((blk - 1) & 0xFF):
                    self.s.write(bytes([ACK]))                     # (a block sent again: had already)
                else:
                    self.s.reset_input_buffer()
                    self.s.write(bytes([NAK]))
        finally:
            self.s.timeout = 0.05
        self.prompt(20)
        return data

    def put(self, local, dev):
        data = open(local, 'rb').read()
        t0 = time.time()
        tmp = dev.rsplit('/', 1)[0] + '/xm.tmp' if '/' in dev else 'xm.tmp'
        self.xsend(tmp, data)
        self.cmd('OPEN "%s" FOR INPUT AS #1:OPEN "%s" FOR OUTPUT AS #2' % (tmp, dev))
        self.cmd('n%%=%d:DO WHILE n%%>0:k%%=MIN(n%%,255):PRINT #2,INPUT$(k%%,#1);:n%%=n%%-k%%:LOOP:CLOSE #1,#2' % len(data), 300)
        out = self.cmd('KILL "%s":PRINT MM.INFO(FILESIZE "%s")' % (tmp, dev))
        ok = out.strip().endswith(str(len(data)))
        print('%s -> %s: %d bytes in %.0f s%s' % (os.path.basename(local), dev, len(data), time.time() - t0,
                                                 '' if ok else ' FAILED: ' + out), flush=True)
        return ok


def main():
    pm = PM()
    pm.attention()
    what = sys.argv[1]
    if what == 'cmd':
        for c in sys.argv[2:]:
            print(pm.cmd(c))
    elif what == 'put':
        for i in range(2, len(sys.argv), 2):
            if not pm.put(sys.argv[i], sys.argv[i + 1]):
                sys.exit(1)
    elif what == 'run':
        print(pm.cmd(sys.argv[3], float(sys.argv[2])))
    elif what == 'get':                                             # get B:/name LOCAL [...]
        for i in range(2, len(sys.argv), 2):
            n = int(pm.cmd('PRINT MM.INFO(FILESIZE "%s")' % sys.argv[i]).strip().split()[-1])
            t0 = time.time()
            data = pm.xrecv(sys.argv[i])[:n]
            open(sys.argv[i + 1], 'wb').write(data)
            print('%s -> %s: %d bytes in %.0f s' % (sys.argv[i], sys.argv[i + 1], len(data), time.time() - t0), flush=True)


if __name__ == '__main__':
    main()
