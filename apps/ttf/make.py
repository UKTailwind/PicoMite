"""make.py: builds ttf.mod, the TrueType fonts behind LOAD FONT, TEXT, FONT and PRINT, from ttf_mod.c and FreeType: the PicoMite's
version of the Colour Maximite 2's (Peter, 29 December 2026). FreeType 2.15.0 (its own licence, FTL) and the DejaVu fonts 2.37 are
fetched the first time into apps/ttf/src (git ignores it), each checked against its SHA-256; port/ has FreeType's settings.

    python apps/ttf/make.py             out/ttf.mod, and out/ttf/ as it goes into the programs zip: the module, four of the DejaVu
                                        fonts, the demo, the licences
    python apps/ttf/make.py test        ttf_mod.c on this PC (Linux, or Windows with WSL) with the address and undefined-behaviour
                                        checks: host/check.c. out/cases.png is what it drew
then, with out/ttf on the card as B:/ttf (or on A:), in a program:
    LOAD FONT "DejaVuSans.ttf", 10, 20
    TEXT 0, 0, "Hello", "LT", 10
test/ holds the tests that run on a board. ttf_guide.md is the user's guide.
"""
import hashlib, os, shutil, subprocess, sys, tarfile, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(HERE, 'out')
SRC = os.path.join(HERE, 'src')
PORT = os.path.join(HERE, 'port')
ARCHIVES = {                                    # folder: (url, SHA-256)
    'freetype-2.15.0': ('https://download.savannah.gnu.org/releases/freetype/freetype-2.15.0.tar.xz',
                        '93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5'),
    'dejavu-fonts-ttf-2.37': ('https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/'
                              'dejavu-fonts-ttf-2.37.tar.bz2',
                              'fa9ca4d13871dd122f61258a80d01751d603b4d3ee14095d65453b4e846e17d7'),
}
FT, DEJAVU = (os.path.join(SRC, n) for n in ARCHIVES)
HEAP = 256 << 10                                # FreeType (72 to 170 KB) and the kept letters (96 KB and a text's)
STACK = 0x8000                                  # (17.8 KB used on the CMM2; and the interrupts', which use the stack there is)
SOURCES = ['src/base/ftsystem.c', 'src/base/ftinit.c', 'src/base/ftdebug.c', 'src/base/ftbase.c', 'src/base/ftbitmap.c',
           'src/truetype/truetype.c', 'src/sfnt/sfnt.c', 'src/smooth/smooth.c']
FLAGS = ['-DFT2_BUILD_LIBRARY', '-DFT_CONFIG_OPTIONS_H=<ftoption_ttf.h>', '-DFT_CONFIG_MODULES_H=<ftmodule_ttf.h>']
INCLUDES = [os.path.join(REPO, 'loader'), PORT, os.path.join(FT, 'include')]
FONTS = ['DejaVuSans.ttf', 'DejaVuSans-Bold.ttf', 'DejaVuSansMono.ttf', 'DejaVuSerif.ttf']


def fetch():
    os.makedirs(SRC, exist_ok=True)
    for name, (url, sha) in ARCHIVES.items():
        if os.path.isdir(os.path.join(SRC, name)):
            continue
        arc = os.path.join(SRC, os.path.basename(url))
        if not os.path.exists(arc):
            print('fetching', url, flush=True)
            urllib.request.urlretrieve(url, arc)
        got = hashlib.sha256(open(arc, 'rb').read()).hexdigest()
        if got != sha:
            sys.exit('%s: SHA-256 %s, not %s' % (arc, got, sha))
        with tarfile.open(arc) as t:
            t.extractall(SRC, filter='data')


def wsl(p):
    return '/mnt/' + p[0].lower() + p[2:].replace('\\', '/') if os.name == 'nt' else p


def test():
    p = [os.path.join(HERE, 'host', 'check.c')] + [os.path.join(FT, f) for f in SOURCES]
    exe = '/tmp/ttf_check_pm'
    cmd = ['gcc', '-O1', '-g', '-w', '-fsanitize=address,undefined', '-fno-sanitize=alignment,shift'] + FLAGS + \
          ['-I' + wsl(d) for d in INCLUDES] + [wsl(x) for x in p] + ['-o', exe, '-lm']
    pre = ['wsl', '-e'] if os.name == 'nt' else []
    if subprocess.run(pre + cmd).returncode:
        sys.exit('check.c did not compile')
    r = subprocess.run(pre + [exe, wsl(os.path.join(DEJAVU, 'ttf'))], cwd=OUT).returncode
    raw = os.path.join(OUT, 'cases.rgb')
    if os.path.exists(raw):
        try:
            from PIL import Image
            data = open(raw, 'rb').read()
            Image.frombytes('RGB', (800, len(data) // 2400), data).save(os.path.join(OUT, 'cases.png'))
        except ImportError:
            pass
        os.remove(raw)
    sys.exit(r)


def main():
    os.makedirs(OUT, exist_ok=True)
    fetch()
    if sys.argv[1:] == ['test']:
        test()
    mod = os.path.join(OUT, 'ttf.mod')
    r = subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), mod, os.path.join(HERE, 'ttf_mod.c')] +
                       [os.path.join(FT, f) for f in SOURCES] +
                       ['--module', '--psram', '--api', '1', '--stack', hex(STACK), '--heap', str(HEAP), '--no-printf-float'] +
                       ['--cflag=' + f for f in FLAGS] + sum((['-I', d] for d in INCLUDES), []) + sys.argv[1:])
    if r.returncode:
        sys.exit(r.returncode)
    card = os.path.join(OUT, 'ttf')
    shutil.rmtree(card, ignore_errors=True)
    os.makedirs(card)
    for f in [mod, os.path.join(HERE, 'ttfdemo.bas')] + [os.path.join(DEJAVU, 'ttf', f) for f in FONTS]:
        if os.path.exists(f):
            shutil.copy(f, card)
    shutil.copy(os.path.join(DEJAVU, 'LICENSE'), os.path.join(card, 'LICENSE-DejaVu.txt'))
    shutil.copy(os.path.join(FT, 'docs', 'FTL.TXT'), os.path.join(card, 'LICENSE-FreeType.txt'))


main()
