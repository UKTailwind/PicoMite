"""make.py: builds apps/heretic/out/heretic.app, Heretic for the PicoMite (the PC3), from the Colour Maximite 2's port
(heretic_pico.c, from its heretic_cmm2.c, with apps/doom's changes for the PicoMite). frank-heretic is fetched the first
time into apps/heretic/frank-heretic (git ignores it), at the commit below, and its game (src/heretic: Chocolate Heretic
on doomgeneric) is built with patches/*.patch applied to it, its board's files replaced by heretic_pico.c, and stub/ (a
Pico header and psram_malloc, for the three files of the game that name them). The program is GPL-2.0, as frank-heretic
is: its source must go with any copy given out (frank-heretic's, at that commit, and this directory). The game's data is
not part of it: heretic1.wad, the shareware's, or heretic.wad.

    python apps/heretic/make.py
then put out/heretic.app beside the WAD (B:/Heretic: a WAD is too big for A:) and, at the prompt:
    CHDIR "B:/Heretic"
    RUN "heretic.app"                       or RUN "heretic.app", "-timedemo demo1" to measure it
"""
import glob, hashlib, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'frank-heretic')
URL = 'https://github.com/rh1tech/frank-heretic.git'
COMMIT = 'cdd0e4a580df3472fd8bfa44bf8de84607ce4369'   # 12 May 2026, as the CMM2's
# of src/heretic/*.c, what the game does not use here: other platforms' sound, music and files, and the main that
# frank-heretic replaces
LEAVE = re.compile(r'^(i_allegro\w*|i_flmusic|i_musicpack|i_oplmusic|i_pcsound|i_sdl\w*|i_videohr|i_winmusic|i_main|'
                   r'i_input_stubs|i_joystick|d_dedicated|z_native|w_file_posix|w_file_win32|heretic_icon|doomgeneric_\w+|'
                   r'gusconf)\.c$')


def patch():
    """the patches applied to the commit's files, once: again (from the commit) only when they change"""
    patches = sorted(glob.glob(os.path.join(HERE, 'patches', '*.patch')))
    want = hashlib.sha1(b''.join(open(p, 'rb').read() for p in patches)).hexdigest()
    stamp = os.path.join(SRC, '.pico-patches')
    if os.path.exists(stamp) and open(stamp).read().strip() == want:
        return
    subprocess.run(['git', '-C', SRC, 'checkout', '-q', '--', '.'], check=True)
    for p in patches:
        subprocess.run(['git', '-C', SRC, 'apply', p], check=True)
    open(stamp, 'w').write(want + '\n')


def main():
    if not os.path.isdir(SRC):
        subprocess.run(['git', 'clone', '-q', URL, SRC], check=True)
        subprocess.run(['git', '-C', SRC, 'checkout', '-q', COMMIT], check=True)
    head = subprocess.run(['git', '-C', SRC, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if head != COMMIT:
        sys.exit('%s is at %s, not %s' % (SRC, head, COMMIT))
    patch()
    os.makedirs(os.path.join(HERE, 'out'), exist_ok=True)
    game = os.path.join(SRC, 'src', 'heretic')
    srcs = [f for f in sorted(glob.glob(os.path.join(game, '*.c'))) if not LEAVE.match(os.path.basename(f))]
    srcs.append(os.path.join(HERE, 'heretic_pico.c'))
    flags = ['-DHERETIC=1', '-DCMAP256', '-DDOOMGENERIC_RESX=320', '-DDOOMGENERIC_RESY=240', '-DFEATURE_SOUND',
             '-DNUM_SOUND_CHANNELS=16', '-DNO_USE_LIBSAMPLERATE', '-DNO_USE_TIMIDITY', '-DNO_USE_GUS',
             '-DNO_USE_MUSIC_PACKS', '-w']
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(HERE, 'out', 'heretic.app')]
    cmd += srcs + ['--psram', '--stack', '0x10000', '--heap', str(2560 << 10), '-I', game, '-I', os.path.join(HERE, 'stub')]
    cmd += ['--cflag=' + f for f in flags]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
