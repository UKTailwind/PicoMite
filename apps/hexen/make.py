"""make.py: builds apps/hexen/out/hexen.app, Hexen for the PicoMite (the PC3): the Hexen of frank-idtech1 (Chocolate Hexen
on doomgeneric, for the RP2350), which is fetched the first time into apps/hexen/frank-idtech1 (git ignores it) at the
commit below, without its frank-sdk submodule: only its src/common and src/hexen are built, with patches/*.patch
applied, hexen_pico.c (on apps/heretic's front end) in place of its board's files, and stub/ (a Pico header and
psram_malloc).
frank-idtech1 builds four games into one firmware: each game's files are compiled with its prefix header, which renames
its symbols (HEXEN_...), and src/common once for all. So here each file of src/hexen is compiled through a wrapper
made in out/hexen.wrap (GAME_HEXEN and HEXEN defined, hexen_prefix.h included, then the file), and src/common as it is.
Of src/common, frank-idtech1's own list is left out, but Chocolate's i_system.c, m_misc.c and w_file_stdc.c are built
in place of its board's and FatFS's; doomgeneric.c and game_dispatch.c (the four games' dispatch) are in hexen_pico.c
for the one, as are i_glob.c's functions (its embedded version is FatFS's). src/hexen/fs_glue.c (its F12 window) is
left out. The program is GPL-2.0, as frank-idtech1 is: its source must go with any copy given out (frank-idtech1's, at
that commit, and this directory). The game's data is not part of it: hexen.wad, the full game's or the 4-level demo's.

    python apps/hexen/make.py
then put out/hexen.app beside the WAD (B:/Hexen: a WAD is too big for A:) and, at the prompt:
    CHDIR "B:/Hexen"
    RUN "hexen.app"                         or RUN "hexen.app", "-timedemo demo1" to measure it
"""
import glob, hashlib, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'frank-idtech1')
URL = 'https://github.com/rh1tech/frank-idtech1.git'
COMMIT = '28fae56ccac86b66e648f66f7fa0b05f788927c6'   # 28 Nov 2026, version 2.00
# of src/common/*.c: frank-idtech1's list (other platforms' sound, music, files and video, the networking it stubs),
# less i_system, m_misc and w_file_stdc (built here), and its dispatch and FatFS glob (in hexen_pico.c)
LEAVE_COMMON = re.compile(r'^(doomgeneric\w*|game_dispatch|i_glob|i_main|d_dedicated|z_native|w_file_win32|w_file_posix|'
                          r'i_sdl\w*|i_allegro\w*|i_pcsound|i_musicpack|i_oplmusic|i_winmusic|i_flmusic|i_scale|i_videohr|'
                          r'i_joystick|i_input_stubs|midifile|net_dedicated|net_server|net_client|gusconf)\.c$')
LEAVE_HEXEN = re.compile(r'^(fs_glue)\.c$')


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
        subprocess.run(['git', 'clone', '-q', '-n', URL, SRC], check=True)
        subprocess.run(['git', '-C', SRC, 'checkout', '-q', COMMIT], check=True)
    head = subprocess.run(['git', '-C', SRC, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if head != COMMIT:
        sys.exit('%s is at %s, not %s' % (SRC, head, COMMIT))
    patch()
    out = os.path.join(HERE, 'out')
    wrap = os.path.join(out, 'hexen.wrap')
    os.makedirs(wrap, exist_ok=True)
    common = os.path.join(SRC, 'src', 'common')
    game = os.path.join(SRC, 'src', 'hexen')
    srcs = [f for f in sorted(glob.glob(os.path.join(common, '*.c'))) if not LEAVE_COMMON.match(os.path.basename(f))]
    for f in sorted(glob.glob(os.path.join(game, '*.c'))):
        if LEAVE_HEXEN.match(os.path.basename(f)):
            continue
        w = os.path.join(wrap, 'hexen_' + os.path.basename(f))
        text = ('/* made by make.py: %s with GAME_HEXEN, HEXEN and its prefix header, as frank-idtech1 builds it */\n'
                '#define GAME_HEXEN 1\n#define HEXEN 1\n#include "hexen_prefix.h"\n#include "%s"\n'
                % (os.path.basename(f), f.replace('\\', '/')))
        if not os.path.exists(w) or open(w).read() != text:
            open(w, 'w').write(text)
        srcs.append(w)
    srcs.append(os.path.join(HERE, 'hexen_pico.c'))
    flags = ['-DCMAP256', '-DDOOMGENERIC_RESX=320', '-DDOOMGENERIC_RESY=240', '-DFEATURE_SOUND', '-DNUM_SOUND_CHANNELS=16',
             '-DNO_USE_LIBSAMPLERATE', '-DNO_USE_TIMIDITY', '-DNO_USE_GUS', '-DNO_USE_MUSIC_PACKS', '-w']
    lst = os.path.join(out, 'hexen.sources')
    open(lst, 'w').write('\n'.join(srcs) + '\n')
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(out, 'hexen.app'),
           '--sources', lst, '--psram', '--stack', '0x10000', '--heap', str(2560 << 10),
           '-I', game, '-I', common, '-I', os.path.join(SRC, 'src'), '-I', os.path.join(HERE, 'stub')]
    cmd += ['--cflag=' + f for f in flags]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == '__main__':
    main()
