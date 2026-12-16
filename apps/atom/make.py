"""make.py: builds apps/atom/out/atom.app, the Acorn Atom for the Colour Maximite 2 and the PicoMite, from Atomulator (Tom Walker's, now David Banks's
(hoglet67), with Phill Harvey-Smith's AtoMMC and Kees van Oss's additions), fetched the first time into apps/atom/Atomulator (git ignores it) at the
commit below, with patches/*.patch applied in order: 0001 is what a program without Allegro, OpenAL and zlib needs, and a page table in front of
the memory; 0002 puts right what is wrong in Atomulator itself (the 6502's times, the 6522, tapes). Its window, menus, settings, sound output,
drive noises, films, debugger and SID are not built: atom_app.c is the rest on the loader's services, and atom_gz.c reads the tapes by miniz
(apps/zip's copy, which its make.py fetches). This folder is the same in the CMM2's repository and the PicoMite's: the display alone differs, by
PICOMITE (Peter, 16 Dec 2026).

The program is GPL-2.0, as Atomulator is: its source must go with any copy given out (Atomulator's at that commit, and this folder). No Atom ROM
comes with it: ramrom.rom, and dosrom.rom for the disc drives, go in its folder, or in roms/ there.

    python apps/atom/make.py
then put out/atom.app in a folder of its own (A:/atom) with the ROMs, mmc/ (the AtoMMC's card), and tapes and discs, and at the prompt:
    RUN "A:/atom/atom.app"                      or RUN "A:/atom/atom.app", -stats for the fields a second every 5 s
"""
import glob, hashlib, importlib.util, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'Atomulator')
URL = 'https://github.com/hoglet67/Atomulator.git'
COMMIT = '451570b8b4b280bf0117faaa346df034c7b21d9f'   # 4 Feb 2026
MINIZ = os.path.join(REPO, 'apps', 'zip', 'miniz')
CMM2 = os.path.exists(os.path.join(REPO, 'Inc', 'cmm2img.h'))     # (else the PicoMite's repository)

MACHINE = ['6502', '6522via', '8255', '8271', '1770', 'video', 'disc', 'ssd', 'uef', 'csw', 'atommc',
           'atommc/atmmc2core', 'atommc/atmmc2wfn', 'atommc/ff_emu', 'atommc/ff_emudir', 'atommc/wildcard']
STACK = 0x10000 if CMM2 else 0x3000              # (the PicoMite's is in its SRAM. 8 KB overflowed: the services' file calls run on it, and miniz's deflate)
DEFINES = ['INCLUDE_SDDOS', 'STACK_BYTES=%d' % STACK, 'MINIZ_NO_STDIO', 'MINIZ_NO_TIME', 'MINIZ_NO_ZLIB_COMPATIBLE_NAMES', 'MINIZ_NO_ARCHIVE_APIS',
           'MINIZ_LITTLE_ENDIAN=1', 'MINIZ_HAS_64BIT_REGISTERS=0', 'MINIZ_USE_UNALIGNED_LOADS_AND_STORES=0']


def fetch():
    """Atomulator at COMMIT: that commit alone"""
    if not os.path.isdir(SRC):
        subprocess.run(['git', 'init', '-q', SRC], check=True)
        subprocess.run(['git', '-C', SRC, 'fetch', '-q', '--depth', '1', URL, COMMIT], check=True)
        subprocess.run(['git', '-C', SRC, 'checkout', '-q', 'FETCH_HEAD'], check=True)
    head = subprocess.run(['git', '-C', SRC, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if head != COMMIT:                          # (first: in a folder with a broken .git, git -C falls through to the firmware's repository)
        sys.exit('%s is at %s, not %s' % (SRC, head, COMMIT))
    if not os.path.exists(os.path.join(MINIZ, 'miniz.c')):
        spec = importlib.util.spec_from_file_location('zip_make', os.path.join(REPO, 'apps', 'zip', 'make.py'))
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        m.fetch()


def patch():
    """the patches applied to the commit's files, once: again (from the commit) only when they change"""
    patches = sorted(glob.glob(os.path.join(HERE, 'patches', '*.patch')))
    want = hashlib.sha1(b''.join(open(p, 'rb').read() for p in patches)).hexdigest()
    stamp = os.path.join(SRC, '.app-patches')
    if os.path.exists(stamp) and open(stamp).read().strip() == want:
        return
    subprocess.run(['git', '-C', SRC, 'checkout', '-q', '--', '.'], check=True)
    for p in patches:
        subprocess.run(['git', '-C', SRC, 'apply', p], check=True)
    open(stamp, 'w').write(want + '\n')


def main():
    fetch()
    patch()
    out = os.path.join(HERE, 'out')
    os.makedirs(out, exist_ok=True)
    src = os.path.join(SRC, 'src')
    srcs = [os.path.join(src, f + '.c') for f in MACHINE] + [os.path.join(MINIZ, 'miniz.c')]
    srcs += [os.path.join(HERE, f) for f in ('atom_gz.c', 'atom_app.c')]
    listfile = os.path.join(out, 'sources.txt')
    open(listfile, 'w').write('\n'.join(s.replace('\\', '/') for s in srcs) + '\n')
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(out, 'atom.app'),
           '--sources', listfile, '--stack', hex(STACK), '--heap', str(1 << 20)]
    if CMM2:                                    # --vram: a G1 runs it too, MODE 7's page in its internal RAM
        cmd += ['--api', '13', '--vram']
    else:
        cmd += ['--api', '1', '--psram', '--cflag=-DPICOMITE', '--sram', os.path.join(src, '6502.c')]
    for d in (os.path.join(HERE, 'stub'), HERE, src, MINIZ):
        cmd += ['-I', d]
    cmd += ['--cflag=-D' + d for d in DEFINES]
    cmd += ['--cflag=-fwrapv', '--cflag=-fno-strict-aliasing']   # (Atomulator's counters are ints that run past their end, and it reads floats as words)
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
