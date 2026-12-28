"""make.py: builds apps/zx81/out/zx81.app, a Sinclair ZX81 (and a ZX80) for the Colour Maximite 2 and the PicoMite, from picozx81 (Ian Jordan's ZX81
and ZX80 for the Raspberry Pi Pico, from sz81 and z81), fetched the first time into apps/zx81/picozx81 (git ignores it) at the commit below, with
patches/*.patch applied in order. Its machine (z80.c, zx8x.c, sound.c, loadp.c), its settings and snapshots (emuapi.cpp), its keys (hid_usb.c,
emukeyboard.cpp) and its menus (menu.cpp) are built as they are; zx81_app.c is the rest on the loader's services (the picture, the sound, the keyboard,
the gamepad, the serial console and main), ff_zx.c FatFs on them, ini.c the reader of config.ini, and stub/ the few headers of the Pico SDK's, TinyUSB's
and inih's those files take. patches/0001 reads the ROMs from files, and makes F8 the way back to MMBasic. This folder is the same in the CMM2's
repository and the PicoMite's: the display alone differs, by PICOMITE (Peter, 28 Dec 2026).

The program is GPL-2.0 or later, as picozx81 is: its source must go with any copy given out (picozx81's at that commit, and this folder). The ROMs are
not in the program, as no permission to give them out was found: make.py writes them, from picozx81's source, to out/: zx81.rom, and zx80.rom and
zx81x2.rom (the "Big Bang" ROM) for those machines.

    python apps/zx81/make.py
then put out/zx81.app, zx81.rom (and the others) and config.ini in a folder of their own (A:/zx81) with programs (.p .81 .p81 .o .80 .s), and at the
prompt:
    RUN "A:/zx81/zx81.app"                      or RUN "A:/zx81/zx81.app", "game.p" (README.md has the other words)
"""
import glob, hashlib, os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'picozx81')
URL = 'https://github.com/ikjordan/picozx81.git'
COMMIT = 'acb143e1f29fda7d560b88571b4294d53bca72c5'   # 25 Aug 2025: V2.0.1 and what came after it
CMM2 = os.path.exists(os.path.join(REPO, 'Inc', 'cmm2img.h'))     # (else the PicoMite's repository)

MACHINE = ['z80.c', 'zx8x.c', 'sound.c', 'loadp.c', 'hid_usb.c', 'emukeyboard.cpp', 'emuapi.cpp', 'emuvideo.cpp', 'menu.cpp']
OWN = ['zx81_app.c', 'ff_zx.c', 'ini.c']
STACK = 0x10000 if CMM2 else 0x3000              # (the PicoMite's is in its SRAM)
# picozx81's build's: Chroma, LOAD and SAVE by the ROM; I2S: sound.c's samples are 16 bits about 0
DEFINES = ['CMM2_APP', 'SUPPORT_CHROMA', 'LOAD_AND_SAVE', 'I2S', 'STACK_BYTES=%d' % STACK]
# the ROMs, from picozx81's headers: the header, the file, its size
ROMS = [('zx81rom.h', 'zx81.rom', 8192), ('zx80rom.h', 'zx80.rom', 4096), ('zx81x2rom.h', 'zx81x2.rom', 8192)]


def git(*a, **k):
    return subprocess.run(['git', '-C', SRC, '-c', 'core.autocrlf=false', *a], check=True, **k)


def fetch():
    """picozx81 at COMMIT: that commit alone, without its submodules (PicoDVI and inih: not used)"""
    if not os.path.isdir(SRC):
        subprocess.run(['git', 'init', '-q', SRC], check=True)
        git('fetch', '-q', '--depth', '1', URL, COMMIT)
        git('checkout', '-q', 'FETCH_HEAD')
    head = subprocess.run(['git', '-C', SRC, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if head != COMMIT:                          # (first: in a folder with a broken .git, git -C falls through to the firmware's repository)
        sys.exit('%s is at %s, not %s' % (SRC, head, COMMIT))


def patch():
    """the patches applied to the commit's files, once: again (from the commit) only when they change. Two of its files have CR LF line ends: all are
    made LF first, and the patches too, which git may have checked out with either"""
    patches = [open(p, 'rb').read().replace(b'\r\n', b'\n') for p in sorted(glob.glob(os.path.join(HERE, 'patches', '*.patch')))]
    want = hashlib.sha1(b''.join(patches)).hexdigest()
    stamp = os.path.join(SRC, '.app-patches')
    if os.path.exists(stamp) and open(stamp).read().strip() == want:
        return
    git('checkout', '-q', '--', '.')
    for f in glob.glob(os.path.join(SRC, 'src', '*.c*')):
        d = open(f, 'rb').read()
        if b'\r\n' in d:
            open(f, 'wb').write(d.replace(b'\r\n', b'\n'))
    for p in patches:
        git('apply', '-', input=p)
    open(stamp, 'w').write(want + '\n')


def roms(out):
    """the ROMs, from picozx81's headers"""
    for header, name, size in ROMS:
        text = open(os.path.join(SRC, 'src', header)).read()
        data = bytes(int(v, 16) for v in re.findall(r'0x([0-9a-fA-F]{1,2})\b', text[text.index('{'):]))
        if len(data) != size:
            sys.exit('%s: %d bytes, not %d' % (header, len(data), size))
        open(os.path.join(out, name), 'wb').write(data)


def main():
    fetch()
    patch()
    out = os.path.join(HERE, 'out')
    os.makedirs(out, exist_ok=True)
    roms(out)
    shutil.copyfile(os.path.join(HERE, 'config.ini'), os.path.join(out, 'config.ini'))
    if '--fetch' in sys.argv[1:]:               # (host/run.sh: the source and the ROMs only)
        return
    src = os.path.join(SRC, 'src')
    listfile = os.path.join(out, 'sources.txt')
    srcs = [os.path.join(src, f) for f in MACHINE] + [os.path.join(HERE, f) for f in OWN]
    open(listfile, 'w').write('\n'.join(s.replace('\\', '/') for s in srcs) + '\n')
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(out, 'zx81.app'),
           '--sources', listfile, '--stack', hex(STACK), '--heap', str(256 << 10)]
    if CMM2:                                    # --vram: a G1 runs it too, MODE 7's page in its internal RAM
        cmd += ['--api', '13', '--vram']
    else:                                       # (the Z80 and the display it makes, in the SRAM)
        cmd += ['--api', '1', '--psram', '--cflag=-DPICOMITE', '--sram', os.path.join(src, 'z80.c')]
    for d in (os.path.join(HERE, 'stub'), HERE, src, os.path.join(SRC, 'display'), os.path.join(SRC, 'usb')):
        cmd += ['-I', d]
    cmd += ['--cflag=-D' + d for d in DEFINES]
    cmd += ['--cflag=-fwrapv', '--cflag=-fno-strict-aliasing', '--cflag=-Wno-format', '--cflag=-Wno-misleading-indentation']
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
