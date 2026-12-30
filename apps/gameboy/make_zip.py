"""make_zip.py: Game_Boy_Emulator.zip, for the forum: both computers' programs, zip_readme.txt and the licences, and no game. It builds both programs
first, from this folder's copy in each repository, which must be the same.

    python apps/gameboy/make_zip.py
"""
import filecmp, os, re, subprocess, sys, time, zipfile

PICOMITE = r'D:\Dropbox\PicoMite\PicoMite'
CMM2 = r'D:\Dropbox\VSCode-STM32\CMM2V1.5'
OUT = os.path.join(PICOMITE, 'Game_Boy_Emulator.zip')
SKIP = {'pico-gameboy', 'out', '.git', '__pycache__'}
WANT = ['README.txt', 'LICENSE.txt', 'CMM2/gameboy/gameboy.app', 'PicoMite/gameboy/gameboy.app']
LOGO = bytes.fromhex('CEED6666CC0D000B03730083000C000D')          # (the start of what every cartridge has at 0x104)


def files(top):
    for d, dirs, names in os.walk(top):
        dirs[:] = sorted(x for x in dirs if x not in SKIP)
        for n in sorted(names):
            yield os.path.relpath(os.path.join(d, n), top)


def head(path):
    """the licence in a source file's first comment"""
    t = open(path, encoding='utf-8').read().replace('\r\n', '\n')
    return re.sub(r'(?m)^ \* ?', '', re.match(r'/\*\*\n(.*?)\n \*/', t, re.S)[1])


def main():
    a, b = (os.path.join(r, 'apps', 'gameboy') for r in (PICOMITE, CMM2))
    fa, fb = list(files(a)), list(files(b))
    if fa != fb or any(not filecmp.cmp(os.path.join(a, f), os.path.join(b, f), False) for f in fa):
        sys.exit('the two copies of apps/gameboy differ')
    for p in [subprocess.Popen([sys.executable, '-I', os.path.join(d, 'make.py')]) for d in (a, b)]:
        if p.wait():
            sys.exit('make.py failed')
    s = os.path.join(a, 'pico-gameboy')
    text = lambda *n: open(os.path.join(s, *n), encoding='utf-8').read().replace('\r\n', '\n').strip()
    parts = [('gameboy.app: pico-gameboy (github.com/DnCraptor/pico-gameboy), and the files of apps/gameboy that make it run on MMBasic', text('LICENSE')),
             ('Peanut-GB, in it (github.com/deltabeard/Peanut-GB)', head(os.path.join(s, 'inc', 'peanut_gb.h'))),
             ("The Game Boy Color's colours for Game Boy games, in it", head(os.path.join(s, 'inc', 'gbcolors.h'))),
             ('minigb_apu, the sound, in it (github.com/deltabeard/minigb_apu)', text('ext', 'minigb_apu', 'LICENSE'))]
    crlf = lambda t: t.replace('\r\n', '\n').replace('\n', '\r\n').encode('ascii')
    items = {'README.txt': crlf(open(os.path.join(a, 'zip_readme.txt'), encoding='ascii').read()),
             'LICENSE.txt': crlf('\n\n\n'.join('%s\n%s\n\n%s' % (t, '-' * len(t), l) for t, l in parts) + '\n')}
    for name, d in (('CMM2', b), ('PicoMite', a)):
        items[name + '/gameboy/gameboy.app'] = open(os.path.join(d, 'out', 'gameboy.app'), 'rb').read()
    if list(items) != WANT or any(LOGO in d for d in items.values()):
        sys.exit('something is in it that should not be: a game?')
    with zipfile.ZipFile(OUT, 'w', zipfile.ZIP_DEFLATED) as z:
        for n, d in items.items():
            i = zipfile.ZipInfo(n, time.localtime()[:6])
            i.compress_type = zipfile.ZIP_DEFLATED
            i.external_attr = 0o644 << 16
            z.writestr(i, d)
    print('%s: %d files, %d bytes, no game' % (OUT, len(items), os.path.getsize(OUT)))


if __name__ == '__main__':
    main()
