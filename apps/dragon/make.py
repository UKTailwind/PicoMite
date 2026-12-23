"""make.py: builds apps/dragon/out/dragon.app, the Dragon 32 and Dragon 64 for the PicoMite (the PC3, the PicoMiteHDMIUSB with its PSRAM),
from XRoar, Ciaran Anscomb's Dragon and Tandy CoCo emulator: its release tarball is fetched the first time into apps/dragon/dl (its SHA-256
checked) and unpacked into apps/dragon/xroar-1.13.1 (git ignores both), patches/*.patch applied to it in order. Its emulation is built as it
is, Dragon machines and cartridges only (config.h); dragon_pico.c is its user interface on the loader's services, as its null and SDL ones
are on a PC: the screen, the sound, the keyboard, and main (Peter, 14 Dec 2026).

The program is GPL-3.0-or-later, as XRoar is: its source must go with any copy given out (XRoar's tarball, and this directory). No Dragon ROM
comes with it: put d32.rom (Dragon 32), d64rom1.rom and d64rom2.rom (Dragon 64) and ddos10.rom (DragonDOS) in its folder.

    python apps/dragon/make.py [sram=cpu,sam,...] [stack=BYTES]
then put out/dragon.app (and out/blank.vdk, a blank disk) in B:/dragon with the ROMs, and at the prompt:
    DRIVE "B:" : CHDIR "/dragon"
    RUN "dragon.app"                            or RUN "dragon.app", "-stats" for the frames a second every 5 s
"""
import glob, hashlib, os, subprocess, sys, tarfile, tempfile, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
VERSION = '1.13.1'                              # 15 Nov 2026
URL = 'https://www.6809.org.uk/xroar/dl/xroar-%s.tar.gz' % VERSION
SHA256 = '75251696df8053d2fd6c02c30fc6f02506f074dbf9cc2fc6eaf2183a3739be7c'
SRC = os.path.join(HERE, 'xroar-' + VERSION)
TGZ = os.path.join(HERE, 'dl', os.path.basename(URL))

# src/Makefile.am's xroar_SOURCES with MACHINE_ARCH_DRAGON, CART_ARCH_DRAGON and the parts they need (MC6809, MC6821, MC6847, MC6883),
# less main_unix.c (dragon_pico.c has main)
COMMON = ['ao', 'auto_kbd', 'ay891x', 'becker', 'blockdev', 'breakpoint', 'cart', 'clock', 'colourspace', 'crc16', 'crc32', 'debug', 'dkbd',
          'events', 'filter', 'fs', 'hexs19', 'hkbd', 'hkbd_joystick', 'joystick', 'keyboard', 'logging', 'machine', 'mc10_cart', 'messenger',
          'module', 'mos6551', 'ntsc', 'null/ui_null', 'part', 'path', 'printer', 'ram', 'rom', 'rombank', 'romlist', 'screenshot',
          'serialise', 'snapshot', 'sndfile_compat', 'sound', 'symtab', 'tape', 'tape_cas', 'tape_sndfile', 'trap', 'ui', 'vdg_pal',
          'vdg_palette', 'vdisk', 'vdrive', 'vo', 'vo_render', 'xconfig', 'xroar']
DRAGON = ['dragon/coco', 'dragon/immunity', 'dragon/deluxecoco', 'dragon/dragon', 'dragon/dragon32', 'dragon/dragon64', 'dragon/dragonpro',
          'mc6809/hd6309', 'mc6809/mc6809', 'mc6821', 'mc6847/font-6847', 'mc6847/font-6847t1', 'mc6847/mc6847', 'mc6883', 'samx8',
          'deltados', 'dragondos', 'gmc', 'ide', 'idecart', 'mooh', 'mpi', 'nx32', 'orch90', 'rsdos', 'sn76489', 'spi65', 'spi_sdcard',
          'wd279x', 'bsdos/bsdos']
PORTALIB = ['c-ctype', 'c-strcasecmp', 'c-strncasecmp', 'delegate', 'intfuncs', 'pl-estrcpy', 'sds', 'sdsx', 'slist', 'strnlen', 'strsep',
            'xmalloc']

# the SRAM part (build.py --sram: the code the PSRAM's 16 KB XIP cache cannot hold), by sram=cpu,sam,...: each XRoar file named whole
SRAM_FILES = {'cpu': 'src/mc6809/mc6809.c', 'machine': 'src/dragon/dragon.c', 'sam': 'src/mc6883.c', 'pia': 'src/mc6821.c',
              'vdg': 'src/mc6847/mc6847.c', 'events': 'src/events.c', 'ram': 'src/ram.c', 'sound': 'src/sound.c', 'rombank': 'src/rombank.c', 'd64': 'src/dragon/dragon64.c', 'ddos': 'src/dragondos.c'}
SRAM_DEFAULT = ['cpu', 'machine', 'sam', 'pia', 'vdg', 'events', 'ram', 'rombank', 'sound', 'd64', 'ddos']   # (43 KB)
STACK_DEFAULT = 0x2000   # (1.5 KB used)


def fetch():
    """the tarball, checked, unpacked again whenever the patches change (over what is there, so that every file is as released: deleting
    the tree in a Dropbox folder fails while Dropbox is still looking at its files), and the patches applied"""
    if not os.path.exists(TGZ):
        os.makedirs(os.path.dirname(TGZ), exist_ok=True)
        print('fetching', URL, flush=True)
        urllib.request.urlretrieve(URL, TGZ + '.part')
        os.replace(TGZ + '.part', TGZ)
    got = hashlib.sha256(open(TGZ, 'rb').read()).hexdigest()
    if got != SHA256:
        sys.exit('%s has SHA-256 %s, not %s' % (TGZ, got, SHA256))
    patches = sorted(glob.glob(os.path.join(HERE, 'patches', '*.patch')))
    want = hashlib.sha1(b''.join(open(p, 'rb').read() for p in patches)).hexdigest()
    stamp = os.path.join(SRC, '.pm-patches')
    if os.path.exists(stamp) and open(stamp).read().strip() == want:
        return
    with tarfile.open(TGZ) as t:
        t.extractall(HERE, filter='data')
    # git apply on these files, which are inside the firmware's tree: with a git directory of its own, made in the temporary folder, so that
    # it neither takes the firmware's repository nor writes a .git into the Dropbox folder
    with tempfile.TemporaryDirectory() as gd:
        subprocess.run(['git', 'init', '-q', gd], check=True)
        env = dict(os.environ, GIT_DIR=os.path.join(gd, '.git'), GIT_WORK_TREE=SRC)
        for p in patches:
            subprocess.run(['git', 'apply', p], cwd=SRC, env=env, check=True)
    open(stamp, 'w').write(want + '\n')


def write_if_changed(path, text):
    if not os.path.exists(path) or open(path).read() != text:
        open(path, 'w').write(text)


def blank_disk(path):
    """blank.vdk, to go with the program: a single-sided 40-track disk of 18 sectors of 256 bytes, all zero, for DragonDOS's DSKINIT to
    format (XRoar's VDK header: 'dk', its length, version 1.0 and the oldest version that reads it, 'X' for XRoar, 40 tracks, 1 side)"""
    data = bytes([0x64, 0x6B, 12, 0, 0x10, 0x10, 0x58, 0, 40, 1, 0, 0]) + bytes(40 * 18 * 256)
    write_if_changed_bytes(path, data)


def write_if_changed_bytes(path, data):
    if not os.path.exists(path) or open(path, 'rb').read() != data:
        open(path, 'wb').write(data)


def main():
    fetch()
    out = os.path.join(HERE, 'out')
    os.makedirs(out, exist_ok=True)
    blank_disk(os.path.join(out, 'blank.vdk'))
    srcs = [os.path.join(SRC, 'src', f + '.c') for f in COMMON + DRAGON] + [os.path.join(SRC, 'portalib', f + '.c') for f in PORTALIB]
    srcs += [os.path.join(HERE, 'dragon_pico.c'), os.path.join(HERE, 'pico_libc.c')]
    parts, stack = SRAM_DEFAULT, STACK_DEFAULT
    for a in sys.argv[1:]:
        if a.startswith('sram='):
            parts = [p for p in a[5:].split(',') if p]
        elif a.startswith('stack='):
            stack = int(a[6:], 0)
    if 'psram-os' in sys.argv[1:]:
        # (an experiment, Peter's: the code left in the PSRAM optimised for size, so that it takes less of the 16 KB XIP cache, which the
        # ROM and RAM share, while the SRAM part stays at -O2: each such source compiled through a wrapper that sets -Os first)
        hot = set(os.path.normcase(os.path.join(SRC, SRAM_FILES[p])) for p in parts)
        wrap = os.path.join(out, 'os')
        os.makedirs(wrap, exist_ok=True)
        for i, f in enumerate(srcs):
            if os.path.normcase(f) in hot:
                continue
            w = os.path.join(wrap, '%03d_%s' % (i, os.path.basename(f)))
            write_if_changed(w, '#pragma GCC optimize ("Os")\n#include "%s"\n' % f.replace('\\', '/'))
            srcs[i] = w
    listfile = os.path.join(out, 'sources.txt')
    open(listfile, 'w').write('\n'.join(s.replace('\\', '/') for s in srcs) + '\n')
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(out, 'dragon.app'),
           '--sources', listfile, '--api', '1', '--psram', '--stack', hex(stack), '--heap', str(2 << 20)]
    for p in parts:
        cmd += ['--sram', os.path.join(SRC, SRAM_FILES[p])]
    for d in (HERE, SRC, os.path.join(SRC, 'src'), os.path.join(SRC, 'portalib')):
        cmd += ['-I', d]
    cmd += ['--cflag=-DHAVE_CONFIG_H', '--cflag=-DROMPATH="."', '--cflag=-DCONFPATH="."', '--cflag=-Wno-unused-parameter',
            '--cflag=-DPICOMITE_FAST_CYCLE', '--cflag=-DPICOMITE_FAST_VDG',   # (patches/0003, 0004)
            '--cflag=-DPICOMITE_FRAMESKIP']   # (patches/0004: dragon_pico.c skips drawing a frame when behind)
    cmd += ['--cflag=-include', '--cflag=types_first.h']   # (newlib's dirent.h needs ssize_t first: the TRS-80's header)
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]   # (as -Os for everything)
    print('the SRAM part: %s; stack %d' % (', '.join(parts) or 'none', stack), flush=True)
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
