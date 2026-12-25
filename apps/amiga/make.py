"""make.py: builds apps/amiga/out/amiga.app, a player for Amiga 500 disks (.ipf, .adf) on the PicoMite (the PC3, with its PSRAM).
The machine is pico-amiga's (drewpo28's line-based core for the RP2350, Musashi's 68000), fetched the first time into
apps/amiga/pico-amiga (git ignores it) at the commit below, with patches/*.patch applied in order: 0001 to 0007 are the Colour
Maximite 2's (its apps/amiga), 0008 skips the loops a game waits in, 0009 puts what
the 68000 needs most in the SRAM. src/lean.c takes the place of its denise.c, the picture straight
into MODE 5; src/amiga_pc3.c is the platform on the loader's services; src/ipf.c is the CMM2's.

GPL-3.0, as pico-amiga is (Musashi under its own licence): its source must go with any copy given out (pico-amiga's, at that commit,
and this directory). No Kickstart and no disk is built in: the user's own.

    python apps/amiga/make.py [sram=NAME,...] [-Dflags]
then put out/amiga.app in a folder with a Kickstart 1.3 (amiga-os-130.rom, Amiga Forever's name for it) and the disks: README.md
"""
import glob, hashlib, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'pico-amiga')
URL = 'https://github.com/drewpo28/pico-amiga.git'
COMMIT = '46f86e988abd8fd96e20f278b25e99a2984b00bb'   # as the CMM2's
CORE = os.path.join(SRC, 'src', 'amiga')
MUSASHI = os.path.join(SRC, 'external', 'musashi')
FILES = {n: os.path.join(CORE, n + '.c') for n in ('amiga', 'blitter', 'cia', 'copper', 'custom', 'fb', 'floppy', 'mem', 'paula', 'rtc', 'state')}
FILES.update(m68kcpu=os.path.join(MUSASHI, 'm68kcpu.c'), m68kops=os.path.join(MUSASHI, 'gen', 'm68kops.c'),
             softfloat=os.path.join(MUSASHI, 'softfloat', 'softfloat.c'))
SRAM = ['amiga', 'copper', 'blitter', 'mem']    # their code in the SRAM whole (src/fast.h marks more; lean.c marks its own)
DEFINES = ['M68K_NO_BUS_ERROR_TRAP', 'AMIGA_FAST_FETCH', 'AMIGA_BLIT_STORE', 'AMIGA_BLIT_FAST', 'AMIGA_FAST_MEM', 'AMIGA_NO_ADDR_MASK',
           'AMIGA_REV16', 'AMIGA_SINGLE_CORE', 'AMIGA_NTSC_OPTION', 'SLICE_CC=32',   # the CMM2's (its make.py says what each is)
           'AMIGA_PROF_CYCCNT=0xE0001004u', 'AMIGA_SKIP_WAITS', 'AMIGA_OP_CACHE', 'AMIGA_OWN_HOT_LIST', 'LEAN_SRAM']


def fetch():
    if not os.path.isdir(SRC):                  # (that commit alone: the whole history will not unpack in a Dropbox folder)
        subprocess.run(['git', 'init', '-q', SRC], check=True)
        subprocess.run(['git', '-C', SRC, 'fetch', '-q', '--depth', '1', URL, COMMIT], check=True)
        subprocess.run(['git', '-C', SRC, 'checkout', '-q', 'FETCH_HEAD'], check=True)
    head = subprocess.run(['git', '-C', SRC, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if head != COMMIT:                          # (first: in a folder with a broken .git, git -C falls through to this repository)
        sys.exit('%s is at %s, not %s' % (SRC, head, COMMIT))


def patch():
    """the patches applied to the commit's files, once: again (from the commit) only when they change"""
    patches = sorted(glob.glob(os.path.join(HERE, 'patches', '*.patch')))
    want = hashlib.sha1(b''.join(open(p, 'rb').read() for p in patches)).hexdigest()
    stamp = os.path.join(SRC, '.pc3-patches')
    if os.path.exists(stamp) and open(stamp).read().strip() == want:
        return
    subprocess.run(['git', '-C', SRC, 'checkout', '-q', '--', '.'], check=True)
    for p in patches:
        subprocess.run(['git', '-C', SRC, 'apply', '--whitespace=nowarn', p], check=True)
    open(stamp, 'w').write(want + '\n')


def menu_font():
    """out/uifont.h: pico-amiga's menu font (src/pico/ui/UiFont.cpp's 6 x 10, 0x20-0x87), its table alone, for the disk list"""
    src = open(os.path.join(SRC, 'src', 'pico', 'ui', 'UiFont.cpp'), encoding='utf-8', errors='replace').read()
    body = src[src.index('ui_font6x10[UI_FONT_COUNT * UI_FONT_H] = {'):]
    body = re.sub(r'//[^\n]*', '', body[body.index('{') + 1:body.index('};')])
    data = [int(v, 16) for v in re.findall(r'0x[0-9A-Fa-f]{2}', body)]
    if len(data) != (0x87 - 0x20 + 1) * 10:
        sys.exit('UiFont.cpp: %d bytes of font, not %d' % (len(data), (0x87 - 0x20 + 1) * 10))
    out = "/* made by make.py from pico-amiga's src/pico/ui/UiFont.cpp: 6 x 10, 0x20-0x87, a byte a row (bit 5 the leftmost pixel) */\n"
    out += 'static const unsigned char ui_font6x10[%d] = {\n' % len(data)
    out += ''.join('    ' + ','.join('0x%02X' % v for v in data[i:i + 20]) + ',\n' for i in range(0, len(data), 20)) + '};\n'
    f = os.path.join(HERE, 'out', 'uifont.h')
    if not os.path.exists(f) or open(f).read() != out:
        open(f, 'w', newline='\n').write(out)


def hot_handlers():
    """out/hot68k.h: src/hot68k.txt's handlers declared in the SRAM part, before gen/m68kops.c defines them"""
    names = [l.strip() for l in open(os.path.join(HERE, 'src', 'hot68k.txt')) if l.strip() and l[0] != '#']
    out = '/* made by make.py from src/hot68k.txt */\n' + ''.join('static void %s(void) AMIGA_HOT;\n' % n for n in names)
    f = os.path.join(HERE, 'out', 'hot68k.h')
    if not os.path.exists(f) or open(f).read() != out:
        open(f, 'w', newline='\n').write(out)


def main():
    fetch()
    patch()
    os.makedirs(os.path.join(HERE, 'out'), exist_ok=True)
    menu_font()
    hot_handlers()
    sram, stack, flags, name, program = SRAM, 16384, [], 'amiga.app', os.path.join(HERE, 'src', 'amiga_pc3.c')
    for a in sys.argv[1:]:
        if a.startswith('sram='): sram = [x for x in a[5:].split(',') if x]
        elif a.startswith('stack='): stack = int(a[6:], 0)
        elif a.startswith('out='): name = a[4:]
        elif a.startswith('main='): program = a[5:]      # (another program with the same core: a timing test)
        else: flags.append(a)
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(HERE, 'out', name)]
    cmd += [program] + [os.path.join(HERE, 'src', f) for f in ('lean.c', 'ipf.c')] + list(FILES.values())
    cmd += ['--api', '1', '--psram', '--stack', str(stack), '--heap', str(1280 << 10)]   # (a disk, about 1.1 MB)
    for n in sram:
        cmd += ['--sram', FILES[n]]
    for d in (CORE, MUSASHI, os.path.join(MUSASHI, 'gen'), os.path.join(HERE, 'src'), os.path.join(HERE, 'out')):
        cmd += ['-I', d]
    cmd += ['--cflag=-D' + d for d in DEFINES] + ['--cflag=-w', '--cflag=-include', '--cflag=' + os.path.join(HERE, 'src', 'fast.h')] + ['--cflag=' + f for f in flags]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
