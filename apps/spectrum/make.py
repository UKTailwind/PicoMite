"""make.py: builds apps/spectrum/out/spectrum.app, a Sinclair ZX Spectrum for the PicoMite (the PC3, and the PicoMiteHDMIUSB with its
PSRAM), from the Colour Maximite 2's port: pico-spec (DnCraptor's port of ESPectrum to the RP2040 and RP2350), fetched the first time into
apps/spectrum/pico-spec (git ignores it) at the commit below, patches/*.patch applied to it in order. Its emulator, tape and snapshot code
and its on-screen menus are built as they are, as the RP2040's build, which leaves out the network, General Sound and the rest that needs
the RP2350's own hardware. spectrum_pico.cpp stands in for its drivers (the display, the sound stream, the USB keyboard and gamepads, on
the loader's services), ff_cmm2.c for FatFs, and stub/ for the Pico SDK (Peter, 5 Nov 2026 on the CMM2; 4 Dec 2026 here). stub/,
patches/0001 and ff_cmm2.c are the CMM2's, but for ff_cmm2.c's folder, which is RUN's name's (argv[0]) when it has one, and its names
without a slash at the end; patches/0002 (the 128K's RAM pages in .bss) and 0003 (the frames paced from when they were due) are the
PicoMite's.

The program is GPL-3.0, as pico-spec is: its source must go with any copy given out (pico-spec's, at that commit, and this directory). The
ROMs built into it are pico-spec's and are not under the GPL: the README of the programs' zip says whose they are.

    python apps/spectrum/make.py
then put out/spectrum.app in B:/spectrum with what it is to load (pico-spec's files go in that folder: its /spec/... and /.config/...),
and at the prompt:
    DRIVE "B:" : CHDIR "/spectrum"
    RUN "spectrum.app"                          or RUN "spectrum.app", "-stats" for the frames a second every 5 s
"""
import glob, hashlib, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'pico-spec')
URL = 'https://github.com/DnCraptor/pico-spec.git'
COMMIT = '7b8f48f70437deb2230bf7b92a1515d99c8a21e2'   # 30 Jul 2026, as the CMM2's

# the CMM2's (CMM2_APP: a loadable program, which the patches go by; CPU_MHZ only the menu's figure, as the clock is the firmware's)
DEFINES = ['CMM2_APP', 'PICO_RP2040=1', 'VGA_HDMI', 'CPU_MHZ=480', 'FLASH_SIZE=4096', 'CONFIG_BOARD_TAG="cmm2"', 'PORT_VERSION="1.2.28"',
           'PORT_VERSION_LEN=6', 'IDE_PORT_TRACE=0', 'FDD_PORT_TRACE=0', 'RTC_PORT_TRACE=0', 'PROFI_PORT_TRACE=0', 'SND_PORT_TRACE=0',
           'PERF_TRACE=0', 'MEM_ACCESS_TRACE=0', 'GS_PERF_TRACE=0', 'GS_DEBUG_TRACE=0', 'ZIFI_TRACE=0', 'ZIFI_NET_CLIENT=0',
           'DEFAULT_THROTTLING=0', 'KBDUSB', 'USE_NESPAD=1', 'NES_GPIO_CLK=0', 'NES_GPIO_DATA=0', 'NES_GPIO_LAT=0']

OUT = ('pwm_audio.cpp', 'UsbMsc.cpp', 'hid_app.cpp', 'hid_ri.c', 'hid_rip.c', 'joy_hid.cpp', 'xinput_host.c', 'PinSerialData_595.c')   # (the drivers)


def fetch():
    """pico-spec at COMMIT: that commit alone (a whole history does not unpack well in a Dropbox folder)"""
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
    """its CMakeLists.txt's list, but for main.cpp and what stands for a driver"""
    src = os.path.join(SRC, 'src')
    out = glob.glob(os.path.join(src, '**', '*.cpp'), recursive=True) + glob.glob(os.path.join(src, '**', '*.c'), recursive=True)
    out += glob.glob(os.path.join(SRC, 'drivers', 'picomp3lib', '*.c'))
    out = [f.replace('\\', '/') for f in out]
    out = [f for f in out if os.path.basename(f) not in OUT and '/src/GS/' not in f]
    out += [os.path.join(HERE, 'spectrum_pico.cpp').replace('\\', '/'), os.path.join(HERE, 'ff_cmm2.c').replace('\\', '/')]
    return sorted(out)


def includes():
    return [os.path.join(HERE, 'stub'), os.path.join(SRC, 'src'), os.path.join(SRC, 'src', 'roms'), os.path.join(SRC, 'drivers', 'picomp3lib')]


# the SRAM part (build.py --sram: the code the PSRAM's 16 KB XIP cache, which code and data share, cannot hold), by sram=z80,video,...: each
# pico-spec file named whole. The stack comes from the same SRAM heap: stack=BYTES (the CMM2's 64 KB was a template). Measured on a PC3 at
# 315 MHz, 640x480, a 48K Spectrum (-stats, 4 Dec 2026): all in the PSRAM 1% of the time to spare, so barely 50 frames a second and the
# sound ring low; z80 (39.7 KB) 20%; z80,video (57.9 KB) 24%. The stack's deepest, with the menus and the file browser, 3.8 KB: 12 KB.
# The SRAM heap at 640x480 is about 90 KB, which the sound's 8 KB shares: z80,video with a 32 KB stack left no room for the sound.
SRAM_FILES = {'z80': 'Z80_JLS.cpp', 'video': 'Video.cpp', 'mem': 'MemESP.cpp', 'ports': 'Ports.cpp', 'ay': 'AySound.cpp',
              'cpu': 'CPU.cpp', 'espectrum': 'ESPectrum.cpp'}
SRAM_DEFAULT = ['z80', 'video']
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
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(HERE, 'out', 'spectrum.app'),
           '--sources', listfile, '--api', '1', '--psram', '--stack', hex(stack), '--heap', str(2 << 20)]
    for p in parts:
        cmd += ['--sram', os.path.join(SRC, 'src', SRAM_FILES[p])]
    print('the SRAM part: %s; stack %d' % (', '.join(parts) or 'none', stack), flush=True)
    for d in includes():
        cmd += ['-I', d]
    cmd += ['--cflag=-D' + d for d in DEFINES] + ['--cflag=-w', '--cxxflag=-std=gnu++17']
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
