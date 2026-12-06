"""make.py: builds apps/c64/out/c64.app, a Commodore 64 for the PicoMite (the PC3, and the PicoMiteHDMIUSB with its PSRAM), from
the Colour Maximite 2's port: frank-c64 (rh1tech's RP2350 port of Christian Bauer's Frodo 4), fetched the first time into
apps/c64/frank-c64 (git ignores it) at the commit below, patches/*.patch applied to it in order. Its emulator (Frodo's line-based
core, as frank-c64 builds it), its settings, disk loader, disk menu and start screen are built as they are, but for its
main_rp2350.c, the RP2350's start-up, and sid_i2s.cpp, the RP2350's sound: c64_pico.c has what the rest needs of those, and stands
in for the drivers (the display, the sound stream, the USB keyboard and gamepads, on the loader's services), ff_cmm2.c for FatFs,
and stub/ for the Pico SDK (Peter, 8 Nov 2026 on the CMM2; 6 Dec 2026 here). stub/ and patches/0001 are the CMM2's; patches/0002
(the VIC's lines drawn in one SRAM buffer and copied to the screen) is the PicoMite's; ff_cmm2.c is the CMM2's with the Spectrum's
folder (RUN's name's, argv[0]) and its names without a slash at the end.

The program is GPL-2.0-or-later, as frank-c64 and Frodo are: its source must go with any copy given out (frank-c64's, at that
commit, and this directory). The C64's ROMs (BASIC, KERNAL, the characters and the 1541's) are frank-c64's, built in, as on the
CMM2 (Peter, 8 Nov 2026: "we can include the commodore roms as everyone else does").

    python apps/c64/make.py
then put out/c64.app in B:/c64 with the disk images and programs (.d64, .d81, .prg, .crt: frank-c64's /c64 is this folder), and at
the prompt:
    DRIVE "B:" : CHDIR "/c64"
    RUN "c64.app"                               or RUN "c64.app", "-stats" for the frames a second every 5 s
"""
import glob, hashlib, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'frank-c64')
URL = 'https://github.com/rh1tech/frank-c64.git'
COMMIT = '97a3592a02f015419c2114c13ffbd8af1e226fe3'   # as the CMM2's

# the CMM2's (its CMakeLists.txt's, for an M2 board with HDMI, whose pins are not used here; CPU_CLOCK_MHZ only the start screen's
# figure, which is the firmware's clock here), and PICOMITE_APP, which patches/0002 goes by
DEFINES = ['CMM2_APP', 'PICOMITE_APP', 'BOARD_M2', 'CPU_CLOCK_MHZ=378', 'FLASH_MAX_FREQ_MHZ=66', 'FIRMWARE_VERSION="v1.08"', 'FRODO_RP2350=1',
           'VIDEO_HDMI', 'VIDEO=HDMI', 'FEATURE_AUDIO_I2S=1', 'PSRAM_MAX_FREQ_MHZ=133', 'ENABLE_PS2_KEYBOARD=1', 'ENABLE_DEBUG_LOGS=0',
           'USB_HID_ENABLED=1', 'I2S_DATA_PIN=9', 'I2S_CLOCK_PIN_BASE=10']


def fetch():
    """frank-c64 at COMMIT: that commit alone (a whole history does not unpack well in a Dropbox folder)"""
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
    """the add_executable of its CMakeLists.txt, but for main_rp2350.c and sid_i2s.cpp; and the USB wrapper"""
    src = os.path.join(SRC, 'src')
    out = [os.path.join(src, 'rp2350', f) for f in ('Display_rp2350.cpp', 'C64_rp2350.cpp', 'Prefs_rp2350.cpp', 'ROM_data.cpp',
                                                    'SID_rp2350.cpp', 'input_rp2350.cpp', 'disk_loader.c', 'disk_ui.c',
                                                    'startscreen.c', 'fatfs_stdio.c', 'Tape_stub.cpp')]
    out += [os.path.join(src, f + '.cpp') for f in ('CPUC64', 'VIC', 'CIA', 'IEC', 'Cartridge', 'REU', '1541d64', '1541gcr', 'CPU1541', 'VIA')]
    out += [os.path.join(SRC, 'drivers', 'usbhid', 'usbhid_wrapper.c')]
    out += [os.path.join(HERE, 'c64_pico.c'), os.path.join(HERE, 'ff_cmm2.c')]
    return sorted(f.replace('\\', '/') for f in out)


# the SRAM part (build.py --sram: the code the PSRAM's 16 KB XIP cache, which code and data share, cannot hold), by sram=cpu,vic,...: each
# file named whole (its code only: SID_rp2350.cpp's 64 KB of waveform tables stay in the PSRAM). The stack comes from the same SRAM heap:
# stack=BYTES (the CMM2's 64 KB was a template). Measured on a PC3 at 378 MHz, 640x480 (-stats, 6 Dec 2026), with the VIC's lines in SRAM
# (patches/0002), at the BASIC prompt and with eight expanded sprites on the same lines and a SID voice: none 62% of the time to spare, 37% with the
# sprites; vic (10 KB) 67%, 54%; cpu,vic (44 KB) 68%, 63%. Before patches/0002, with the VIC drawing in the PSRAM: none 6%, cpu,vic,cia,sid 12%. The
# stack's deepest, with the disk menu and a .d64 loaded, 2 KB: 12 KB. vic leaves room at 720x576, whose SRAM heap is smaller.
SRAM_FILES = {'cpu': 'src/CPUC64.cpp', 'vic': 'src/VIC.cpp', 'cia': 'src/CIA.cpp', 'sid': 'src/rp2350/SID_rp2350.cpp',
              'c64': 'src/rp2350/C64_rp2350.cpp', 'iec': 'src/IEC.cpp'}
SRAM_DEFAULT = ['vic']
STACK_DEFAULT = 0x3000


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
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(HERE, 'out', 'c64.app'),
           '--sources', listfile, '--api', '1', '--psram', '--stack', hex(stack), '--heap', str(2 << 20)]
    for p in parts:
        cmd += ['--sram', os.path.join(SRC, SRAM_FILES[p]).replace('\\', '/')]
    print('the SRAM part: %s; stack %d' % (', '.join(parts) or 'none', stack), flush=True)
    for d in (os.path.join(HERE, 'stub'), os.path.join(SRC, 'src'), os.path.join(SRC, 'src', 'rp2350'), os.path.join(SRC, 'drivers'),
              os.path.join(SRC, 'drivers', 'usbhid')):
        cmd += ['-I', d]
    cmd += ['--cflag=-D' + d for d in DEFINES] + ['--cflag=-w', '--cflag=-O3', '--cflag=-fno-strict-aliasing', '--cxxflag=-std=gnu++20']   # (its CMakeLists.txt's)
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
