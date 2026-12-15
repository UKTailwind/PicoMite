"""make.py: builds apps/electron/out/electron.app, the Acorn Electron for the PicoMite (the PC3, the PicoMiteHDMIUSB with its PSRAM...), from
esp32electron, Robert Lucencic's Electron for the ESP32-S3 and ESP32-P4, and the 6502 of its esp32emu, each fetched the first time into
apps/electron (git ignores them) at the commits below, patches/*.patch applied to the source each is named for. Its Electron (components/electron:
the ULA's registers and timing, the cassette, the Plus 1's cartridges, the Plus 3's and the ACP DFS's discs) is built as it is, but for its
video.c; electron_pico.c is the rest on the loader's services: the picture, the sound, the keyboard, the menu and main (Peter, 15 Dec 2026).
Gzipped UEF tapes are unpacked by miniz (apps/zip's copy, which its make.py fetches).

esp32electron and esp32emu are MIT (Robert Lucencic), miniz is MIT, and so is this directory's code. No Electron ROM comes with it: put
os_basic.ic2 (or os and basic.rom), and adfs.rom, dfs.rom and plus1.rom for the discs and the Plus 1, in its folder.

    python apps/electron/make.py [sram=cpu,bus,ram,...] [stack=BYTES]
then put out/electron.app in B:/electron with the ROMs, and at the prompt:
    RUN "B:/electron/electron.app"              or RUN "B:/electron/electron.app", "-stats" for the fields a second every 5 s
"""
import glob, hashlib, importlib.util, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
ELK = os.path.join(HERE, 'esp32electron')
EMU = os.path.join(HERE, 'esp32emu')
SOURCES = [(ELK, 'https://github.com/rlucencic/esp32electron.git', '57163e8ead0901cee8b3cb92526756ab38286fcf'),   # 2 Dec 2026
           (EMU, 'https://github.com/rlucencic/esp32emu.git', '935d5563ca59289a10d4e0ff135993ed6cfe2a8f')]        # 14 Dec 2026
MINIZ = os.path.join(REPO, 'apps', 'zip', 'miniz')

CORE = ['elk', 'ula', 'sound', 'keyboard', 'tape', 'uef', 'plus1', 'plus3']       # (video.c is electron_pico.c's)

# the SRAM part (build.py --sram: the code and data the PSRAM's 16 KB XIP cache cannot hold), by sram=cpu,bus,...: cpu the 6502, bus the
# memory map and the ULA, ram the Electron's 32 KB, video the picture's code
SRAM_FILES = {'cpu': os.path.join(EMU, 'components', 'm6502', 'm6502.c'), 'bus': os.path.join(ELK, 'components', 'electron', 'elk.c'),
              'ula': os.path.join(ELK, 'components', 'electron', 'ula.c')}
SRAM_DEFAULT = ['cpu', 'bus', 'ula', 'video']
STACK_DEFAULT = 0x1800


def fetch():
    """each source at its commit: that commit alone"""
    for d, url, commit in SOURCES:
        if not os.path.isdir(d):
            subprocess.run(['git', 'init', '-q', d], check=True)
            subprocess.run(['git', '-C', d, 'fetch', '-q', '--depth', '1', url, commit], check=True)
            subprocess.run(['git', '-C', d, 'checkout', '-q', 'FETCH_HEAD'], check=True)
        head = subprocess.run(['git', '-C', d, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
        if head != commit:                      # (first: in a folder with a broken .git, git -C falls through to the firmware's repository)
            sys.exit('%s is at %s, not %s' % (d, head, commit))
    if not os.path.exists(os.path.join(MINIZ, 'miniz.c')):
        spec = importlib.util.spec_from_file_location('zip_make', os.path.join(REPO, 'apps', 'zip', 'make.py'))
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        m.fetch()


def patch():
    """the patches applied to each source's files, once: again (from the commit) only when they change"""
    for d, _, _ in SOURCES:
        patches = sorted(glob.glob(os.path.join(HERE, 'patches', os.path.basename(d) + '-*.patch')))
        want = hashlib.sha1(b''.join(open(p, 'rb').read() for p in patches)).hexdigest()
        stamp = os.path.join(d, '.pm-patches')
        if os.path.exists(stamp) and open(stamp).read().strip() == want:
            continue
        subprocess.run(['git', '-C', d, 'checkout', '-q', '--', '.'], check=True)
        for p in patches:
            subprocess.run(['git', '-C', d, 'apply', p], check=True)
        open(stamp, 'w').write(want + '\n')


def main():
    fetch()
    patch()
    out = os.path.join(HERE, 'out')
    os.makedirs(out, exist_ok=True)
    parts, stack = SRAM_DEFAULT, STACK_DEFAULT
    for a in sys.argv[1:]:
        if a.startswith('sram='):
            parts = [p for p in a[5:].split(',') if p]
        elif a.startswith('stack='):
            stack = int(a[6:], 0)
    core = os.path.join(ELK, 'components', 'electron')
    srcs = [os.path.join(core, f + '.c') for f in CORE] + [SRAM_FILES['cpu'], os.path.join(MINIZ, 'miniz.c'), os.path.join(HERE, 'electron_pico.c')]
    listfile = os.path.join(out, 'sources.txt')
    open(listfile, 'w').write('\n'.join(s.replace('\\', '/') for s in srcs) + '\n')
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(out, 'electron.app'),
           '--sources', listfile, '--api', '1', '--psram', '--stack', hex(stack), '--heap', str(1 << 20)]
    for p in parts:
        if p in SRAM_FILES:
            cmd += ['--sram', SRAM_FILES[p]]
        else:
            cmd += ['--cflag=-DELK_SRAM_' + p.upper()]
    for d in (HERE, core, os.path.join(core, 'include'), os.path.join(EMU, 'components', 'm6502', 'include'),
              os.path.join(EMU, 'components', 'emudbg', 'include'), MINIZ):
        cmd += ['-I', d]
    # PICOMITE and M6502_COMPACT: the patches'; M6502_SLOW_PAGES: the 6502's 1 MHz pages, which the Electron needs; EMUDBG_OFF: no network debugger;
    # miniz as the zip programs have it (apps/zip/miniz_cfg.h)
    cmd += ['--cflag=-DPICOMITE', '--cflag=-DM6502_SLOW_PAGES', '--cflag=-DM6502_COMPACT', '--cflag=-DEMUDBG_OFF',
            '--cflag=-DMINIZ_NO_STDIO', '--cflag=-DMINIZ_NO_TIME', '--cflag=-DMINIZ_NO_ZLIB_COMPATIBLE_NAMES', '--cflag=-DMINIZ_NO_ARCHIVE_APIS',
            '--cflag=-DMINIZ_LITTLE_ENDIAN=1', '--cflag=-DMINIZ_HAS_64BIT_REGISTERS=0', '--cflag=-DMINIZ_USE_UNALIGNED_LOADS_AND_STORES=0']
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]
    print('the SRAM part: %s; stack %d' % (', '.join(parts) or 'none', stack), flush=True)
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
