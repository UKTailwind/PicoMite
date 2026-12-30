"""make.py: builds apps/gameboy/out/gameboy.app, a Nintendo Game Boy and Game Boy Color for the Colour Maximite 2 and the PicoMite, from pico-gameboy
(DnCraptor's, version 3.4.7), fetched the first time into apps/gameboy/pico-gameboy (git ignores it) at the commit below. Its core (inc/peanut_gb.h), its
sound (ext/minigb_apu), its Game Genie (src/game_genie.cpp) and its palettes (inc/) are built as they are, unchanged; gb_core.cpp and gb_apu.c build the
first two, gb_app.cpp is the rest on the loader's services (the picture, the sound, the keyboard, the gamepad, the menus and main), gb_files.cpp the card,
and stub/ the few headers of the Pico's those files take. This folder is the same in the CMM2's repository and the PicoMite's: the display alone differs,
by PICOMITE (Peter, 30 Dec 2026).

The program is MIT licensed, as pico-gameboy, Peanut-GB and minigb_apu are. It has no game in it, and no boot ROM: it needs none.

    python apps/gameboy/make.py
then put out/gameboy.app in a folder of its own (A:/gameboy) with games (.gb .gbc .sgb, or each in a .zip), and at the prompt:
    RUN "A:/gameboy/gameboy.app"                or RUN "A:/gameboy/gameboy.app", "game.gb" (README.md has the other words)
"""
import os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'pico-gameboy')
URL = 'https://github.com/DnCraptor/pico-gameboy.git'
COMMIT = 'f943c298558797aaccf1c398194f5ca132e82c05'   # version 3.4.7 (it has no tag)
CMM2 = os.path.exists(os.path.join(REPO, 'Inc', 'cmm2img.h'))     # (else the PicoMite's repository)
OWN = ['gb_app.cpp', 'gb_core.cpp', 'gb_apu.c', 'gb_files.cpp']
STACK = 0x10000 if CMM2 else 0x1800              # (the PicoMite's is in its SRAM, where the sound's 8 KB must fit too: with 12 KB they did not on a PicoComputer 3. It uses 1 KB)


def git(*a, **k):
    return subprocess.run(['git', '-C', SRC, '-c', 'core.autocrlf=false', *a], check=True, **k)


def fetch():
    """pico-gameboy at COMMIT: that commit alone, without its submodule (a launcher: not used)"""
    if not os.path.isdir(SRC):
        subprocess.run(['git', 'init', '-q', SRC], check=True)
        git('fetch', '-q', '--depth', '1', URL, COMMIT)
        git('checkout', '-q', 'FETCH_HEAD')
    head = subprocess.run(['git', '-C', SRC, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if head != COMMIT:                          # (first: in a folder with a broken .git, git -C falls through to the firmware's repository)
        sys.exit('%s is at %s, not %s' % (SRC, head, COMMIT))


def main():
    fetch()
    out = os.path.join(HERE, 'out')
    os.makedirs(out, exist_ok=True)
    if '--fetch' in sys.argv[1:]:               # (host/run.sh: the source only)
        return
    srcs = [os.path.join(HERE, f) for f in OWN] + [os.path.join(SRC, 'src', 'game_genie.cpp')]
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(out, 'gameboy.app'), *srcs,
           '--stack', hex(STACK), '--heap', str(512 << 10), '--no-printf-float']
    if CMM2:                                    # --vram: a G1 runs it too, its page in the internal RAM
        cmd += ['--api', '19', '--vram']
    else:                                       # (the processor and the display, with their memory, in the SRAM)
        cmd += ['--api', '1', '--psram', '--cflag=-DPICOMITE', '--sram', os.path.join(HERE, 'gb_core.cpp')]
    for d in (os.path.join(HERE, 'stub'), HERE, os.path.join(SRC, 'inc'), os.path.join(SRC, 'src'), os.path.join(SRC, 'ext', 'minigb_apu'),
              os.path.join(SRC, 'drivers', 'graphics')):
        cmd += ['-I', d]
    cmd += ['--cflag=-DSTACK_BYTES=%d' % STACK, '--cflag=-fwrapv', '--cflag=-fno-strict-aliasing', '--cflag=-Wno-unused-variable', '--cflag=-Wno-format-truncation']
    cmd += ['--cflag=' + a for a in sys.argv[1:] if a.startswith('-')]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
