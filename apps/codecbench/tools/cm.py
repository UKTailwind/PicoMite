"""cm.py: the CMM2's console from the PC, for sending and running the benchmark (pyserial; the port in CM_PORT,
default COM61, at CM_BAUD, default 460800; the CMM2 tree's tools/zmodem_pc.py in CMM2_TREE).

    python cm.py cmd "PRINT MM.VER" [...]           commands at the prompt
    python cm.py put DIR LOCAL [LOCAL ...]          files to A:/DIR by ZMODEM
    python cm.py run TIMEOUT 'RUN "x.app", ...'     one command that may take a while"""
import os, re, subprocess, sys, time
import serial

PORT, BAUD = os.environ.get('CM_PORT', 'COM61'), int(os.environ.get('CM_BAUD', '460800'))
ANSI = re.compile(r'\x1b\[[0-9;?]*[A-Za-z]|\x1b[=>]|\r')


class CM:
    def __init__(self):
        self.s = serial.Serial(PORT, BAUD, timeout=0.05, write_timeout=5)

    def prompt(self, timeout):
        buf, t0 = '', time.time()
        while time.time() - t0 < timeout:
            t = self.s.read(4096).decode('latin-1')
            if t:
                buf += t
                if ANSI.sub('', buf).endswith('> '):
                    time.sleep(0.15)
                    t = self.s.read(4096).decode('latin-1')
                    if not t:
                        return ANSI.sub('', buf)
                    buf += t
        raise TimeoutError('no prompt after %d s:\n%s' % (timeout, ANSI.sub('', buf)[-3000:]))

    def attention(self):
        self.s.write(b'\x03')
        time.sleep(0.3)
        self.s.reset_input_buffer()
        self.s.write(b'\r')
        return self.prompt(5)

    def cmd(self, text, timeout=15):
        self.s.reset_input_buffer()
        self.s.write(text.encode('latin-1') + b'\r')
        out = self.prompt(timeout)
        return '\n'.join(l for l in out.split('\n') if l.strip() not in ('', '>', text.strip()))


def main():
    cm = CM()
    cm.attention()
    what = sys.argv[1]
    if what == 'cmd':
        for c in sys.argv[2:]:
            print(cm.cmd(c))
    elif what == 'run':
        print(cm.cmd(sys.argv[3], float(sys.argv[2])))
    elif what == 'put':
        cm.s.write(('ZMODEM RECEIVE "%s/*"\r' % sys.argv[2]).encode())
        time.sleep(0.5)
        cm.s.close()
        z = os.path.join(os.environ['CMM2_TREE'], 'tools', 'zmodem_pc.py')
        sys.exit(subprocess.run([sys.executable, z, 'send', PORT, str(BAUD)] + sys.argv[3:]).returncode)


if __name__ == '__main__':
    main()
