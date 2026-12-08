"""make.py: builds apps/trs80/out/trs80.app, the TRS-80 Model I, III, 4 and 4P for the PicoMite (the PC3, and the PicoMiteHDMIUSB with its PSRAM, on
HDMI at OPTION RESOLUTION 640x480), from the Colour Maximite 2's port: sdltrs (Mark Grebe's and Jens Guenther's SDL port of Tim Mann's xtrs), fetched
the first time into apps/trs80/sdltrs (git ignores it) at the commit below, patches/*.patch applied to it in order. All of it is built as it is, its
screen code, menus and keyboard tables included, but for its debugger (debug.c, dis.c) and its X clipboard (PasteManager.c): sdl_pico.c is the part
of SDL 1.2 it uses, on the loader's services, uart_pico.c its serial port, and sdl/ that part's headers (Peter, 11 Nov 2026 on the CMM2; 8 Dec 2026
here). patches/0001 and sdl/ are the CMM2's; sdl_pico.c and uart_pico.c are the CMM2's sdl_cmm2.c and uart_cmm2.c with the PicoMite's display (MODE 3,
16 colours at 4 bits a pixel) and serial ports (COM3 to COM6 its USB serial devices).

The program is BSD 2-Clause licensed, as sdltrs is (its LICENSE; xtrs's own permissive licence is its xtrs.LICENSE): the notices go with any copy.
No Tandy ROM is built in or given out with it. sdltrs's own stand-ins are: for the Model 4P, Peter Cervasio's free boot ROM, which starts a
Model 4 disk; for the Models I, III and 4, a screen that says no ROM is installed. The user's own ROM files are used when they are in the folder it
is started in: level2.rom (Model I), model3.rom (Models III and 4), model4p.rom.

    python apps/trs80/make.py
then put out/trs80.app in B:/trs80, with the ROMs and the disk and cassette images (.dsk, .dmk, .jv1, .jv3, .cas, .cmd), and at the prompt:
    DRIVE "B:" : CHDIR "/trs80"
    RUN "trs80.app"                             or RUN "trs80.app", "-stats" for the time to spare every 5 s
"""
import glob, hashlib, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'sdltrs')
URL = 'https://gitlab.com/jengun/sdltrs.git'
COMMIT = '6053aec7c8e3af70d16dcc796cfac2ee4d32ef70'      # branch sdl2, 10 Nov 2026: as the CMM2's
# src/*.c that are not built: files other files include (the fonts, the CRC), the debugger (ZBX), the X clipboard, and the serial port on a
# Unix tty (uart_pico.c is that file on the PicoMite's serial ports)
NOT_BUILT = {'trs_chars.c', 'crc.c', 'debug.c', 'dis.c', 'PasteManager.c', 'trs_uart.c'}
# the stack, from the SRAM heap (stack=BYTES: the CMM2's 64 KB was a template)
STACK_DEFAULT = 0x6000


def fetch():
    """sdltrs at COMMIT: that commit alone (a whole history does not unpack well in a Dropbox folder)"""
    if not os.path.isdir(SRC):
        subprocess.run(['git', 'init', '-q', SRC], check=True)
        subprocess.run(['git', '-C', SRC, 'fetch', '-q', '--depth', '1', URL, COMMIT], check=True)
        subprocess.run(['git', '-C', SRC, 'checkout', '-q', 'FETCH_HEAD'], check=True)
    head = subprocess.run(['git', '-C', SRC, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if head != COMMIT:                          # (first: in a folder with a broken .git, git -C falls through to the firmware's repository)
        sys.exit('%s is at %s, not %s' % (SRC, head, COMMIT))


def patch():
    """the patches applied to the commit's files, once: again (from the commit) only when they change"""
    patches = sorted(glob.glob(os.path.join(HERE, 'patches', '*.patch')))
    want = hashlib.sha1(b''.join(open(p, 'rb').read() for p in patches)).hexdigest()
    stamp = os.path.join(SRC, '.cmm2-patches')
    if os.path.exists(stamp) and open(stamp).read().strip() == want:
        return
    subprocess.run(['git', '-C', SRC, 'checkout', '-q', '--', '.'], check=True)
    for p in patches:
        subprocess.run(['git', '-C', SRC, 'apply', p], check=True)
    open(stamp, 'w').write(want + '\n')


def sources():
    out = [f for f in glob.glob(os.path.join(SRC, 'src', '*.c')) if os.path.basename(f) not in NOT_BUILT]
    out += [os.path.join(HERE, f) for f in ('sdl_pico.c', 'uart_pico.c')]
    return sorted(f.replace('\\', '/') for f in out)


def main():
    fetch()
    patch()
    os.makedirs(os.path.join(HERE, 'out'), exist_ok=True)
    listfile = os.path.join(HERE, 'out', 'sources.txt')
    open(listfile, 'w').write('\n'.join(sources()) + '\n')
    stack = STACK_DEFAULT
    for a in sys.argv[1:]:
        if a.startswith('stack='):
            stack = int(a[6:], 0)
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(HERE, 'out', 'trs80.app'),
           '--sources', listfile, '--api', '1', '--psram', '--stack', hex(stack), '--heap', str(3 << 20)]
    print('stack %d' % stack, flush=True)
    for d in (os.path.join(HERE, 'sdl'), os.path.join(SRC, 'src')):
        cmd += ['-I', d]
    # NOX: sdltrs's build for SDL 1.2 without X (no clipboard)
    # (sys/types.h first: newlib's dirent.h needs its ssize_t; by sdl/types_first.h, which leaves the SDK's fwdouble.S alone)
    cmd += ['--cflag=-DNOX', '--cflag=-O2', '--cflag=-fno-strict-aliasing', '--cflag=-Wno-unused-parameter',
            '--cflag=-include', '--cflag=types_first.h']
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
