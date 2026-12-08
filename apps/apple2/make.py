"""make.py: builds apps/apple2/out/apple2.app, an Apple //e for the PicoMite (the PC3, the PicoMiteHDMIUSB with its PSRAM, and the PicoMitePicoCalc
and WebMiteRP2350USB with a buffered panel), from the Colour Maximite 2's port: frank-apple (rh1tech's RP2350 port of Michel Pollet's MII), fetched
the first time into apps/apple2/frank-apple (git ignores it) at the commit below, patches/*.patch applied to it in order. Its emulator (MII's 65C02,
memory, soft switches, Disk II, SmartPort, paddles), its disk loader, disk menu and start screen are built as they are, but for its main.c, the
RP2350's start-up and second core, and mii_audio_i2s.c, the RP2350's sound: apple_pico.c has what the rest needs of those, and stands in for the
drivers (the display, the speaker, the USB keyboard and gamepads, on the loader's services), apple_video.c draws the screen at the Apple's full
resolution a line at a time, ff_cmm2.c stands in for FatFs, and stub/ for the Pico SDK (Peter, 9 Nov 2026 on the CMM2; 8 Dec 2026 here). stub/,
patches/0001 and apple_video.c's renderer are the CMM2's; ff_cmm2.c is the CMM2's with the C64's folder (RUN's name's, argv[0]) and its names
without a slash at the end.

The program is MIT licensed, as frank-apple and MII are (frank-apple's usbhid wrapper, GPL-2.0, is not built). The Apple //e Enhanced ROMs (the
computer's and its characters') and the Disk II's boot ROM are frank-apple's, built in.

    python apps/apple2/make.py
then put out/apple2.app in B:/apple2 with the disk images (.dsk, .do, .po, .nib, .woz: frank-apple's /apple is this folder), and at the prompt:
    DRIVE "B:" : CHDIR "/apple2"
    RUN "apple2.app"                            or RUN "apple2.app", "-stats" for the frames a second every 5 s
"""
import glob, hashlib, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'frank-apple')
URL = 'https://github.com/rh1tech/frank-apple.git'
COMMIT = '1420e27abd555473817d94672b265d89e60b07f0'   # as the CMM2's
# the CMM2's (its CMakeLists.txt's, for an RP2350 board, whose pins are not used here, without PSRAM: the second drive's disk goes to the heap,
# patches/), printf named apple_printf in its sources, so that its messages go to the console only when asked for (-log), and PICOMITE_APP
DEFINES = ['CMM2_APP', 'PICOMITE_APP', 'BOARD_M2', 'CPU_CLOCK_MHZ=378', 'MII_65C02_DIRECT_ACCESS=1', 'MII_RP2350=1', 'PICO_RP2350=1', 'VIDEO_HDMI',
           'VIDEO=HDMI', 'ENABLE_PS2_KEYBOARD=0', 'ENABLE_DEBUG_LOGS=0', '_GNU_SOURCE', 'printf=apple_printf']


def fetch():
    """frank-apple at COMMIT: that commit alone (a whole history does not unpack well in a Dropbox folder)"""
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
    """the add_executable of its CMakeLists.txt, but for main.c and mii_audio_i2s.c"""
    src = os.path.join(SRC, 'src')
    out = [os.path.join(src, f + '.c') for f in ('mii_65c02', 'mii_bank', 'mii_video', 'mii_rom', 'mii', 'mii_rom_iiee', 'mii_rom_iiee_video',
                                                 'disk_loader', 'disk_ui', 'mii_startscreen', 'mii_analog', 'mii_slot', 'mii_dd_stub', 'mii_floppy',
                                                 'mii_disk2', 'mii_dsk', 'mii_nib', 'mii_woz', 'mii_vcd_stub', 'mii_rom_disk2_p5', 'mii_smartport',
                                                 'mii_audio')]
    out += [os.path.join(HERE, f) for f in ('apple_pico.c', 'apple_video.c', 'ff_cmm2.c')]
    return sorted(f.replace('\\', '/') for f in out)


# the SRAM part (build.py --sram: code the PSRAM's 16 KB XIP cache, which code and data share, cannot hold), by sram=cpu,video,...: each file
# named whole. The stack comes from the same SRAM heap: stack=BYTES (the CMM2's 64 KB was a template).
SRAM_FILES = {'cpu': 'src/mii_65c02.c', 'bank': 'src/mii_bank.c', 'mii': 'src/mii.c', 'video': 'apple_video.c'}
SRAM_DEFAULT = []
STACK_DEFAULT = 0x4000


def main():
    fetch()
    patch()
    os.makedirs(os.path.join(HERE, 'out'), exist_ok=True)
    listfile = os.path.join(HERE, 'out', 'sources.txt')
    open(listfile, 'w').write('\n'.join(sources()) + '\n')
    parts, stack = SRAM_DEFAULT, STACK_DEFAULT
    for a in sys.argv[1:]:
        if a.startswith('sram='):
            parts = [p for p in a[5:].split(',') if p]
        elif a.startswith('stack='):
            stack = int(a[6:], 0)
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(HERE, 'out', 'apple2.app'),
           '--sources', listfile, '--api', '1', '--psram', '--stack', hex(stack), '--heap', str(2 << 20)]
    for p in parts:
        f = SRAM_FILES[p]
        cmd += ['--sram', (os.path.join(HERE, f) if not f.startswith('src/') else os.path.join(SRC, f)).replace('\\', '/')]
    print('the SRAM part: %s; stack %d' % (', '.join(parts) or 'none', stack), flush=True)
    for d in (os.path.join(HERE, 'stub'), HERE, os.path.join(SRC, 'src'), os.path.join(SRC, 'drivers')):
        cmd += ['-I', d]
    cmd += ['--cflag=-D' + d for d in DEFINES] + ['--cflag=-w', '--cflag=-O3', '--cflag=-fno-strict-aliasing']   # (its CMakeLists.txt's)
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
