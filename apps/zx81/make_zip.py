"""make_zip.py: ZX81_Emulator_Test.zip, for the forum: both computers' programs, zip_readme.txt, the licence and the source, and no ROM (no permission to
give them out was found; zip_readme.txt says where a user gets one). It builds both first, from this folder's copy in each repository, which must be the
same.

    python apps/zx81/make_zip.py
"""
import filecmp, os, re, subprocess, sys, time, zipfile

PICOMITE = r'D:\Dropbox\PicoMite\PicoMite'
CMM2 = r'D:\Dropbox\VSCode-STM32\CMM2V1.5'
OUT = os.path.join(PICOMITE, 'ZX81_Emulator_Test.zip')
ROM = re.compile(r'zx8\w*rom\.h$|\.rom$')        # (picozx81's src/ has the ROMs, as headers)
SKIP = {'picozx81', 'out', '.git', '__pycache__', 'make_zip.py'}


def files(top):
    for d, dirs, names in os.walk(top):
        dirs[:] = sorted(x for x in dirs if x not in SKIP)
        for n in sorted(set(names) - SKIP):
            yield os.path.relpath(os.path.join(d, n), top)


def main():
    a, b = (os.path.join(r, 'apps', 'zx81') for r in (PICOMITE, CMM2))
    fa, fb = list(files(a)), list(files(b))
    if fa != fb or any(not filecmp.cmp(os.path.join(a, f), os.path.join(b, f), False) for f in fa):
        sys.exit('the two copies of apps/zx81 differ')
    for d in (a, b):
        subprocess.run([sys.executable, '-I', os.path.join(d, 'make.py')], check=True)
    items = {'README.txt': open(os.path.join(a, 'zip_readme.txt'), 'rb').read().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')}
    p = os.path.join(a, 'picozx81')
    items['LICENSE.txt'] = open(os.path.join(p, 'LICENSE'), 'rb').read()
    for name, d in (('CMM2', b), ('PicoMite', a)):
        for f in ('zx81.app', 'config.ini'):
            items['%s/zx81/%s' % (name, f)] = open(os.path.join(d, 'out', f), 'rb').read()
    for f in fa:
        items['source/apps/zx81/' + f.replace('\\', '/')] = open(os.path.join(a, f), 'rb').read()
    for part in ('LICENSE', 'README.md', 'src', 'display', 'usb'):   # picozx81 as patched: all that is built is there
        top = os.path.join(p, part)
        for f in files(top) if os.path.isdir(top) else ['']:
            if not ROM.search(f):
                n = '/'.join(x for x in ('source/apps/zx81/picozx81', part, f.replace('\\', '/')) if x)
                items[n] = open(os.path.join(top, f) if f else top, 'rb').read()
    roms = [open(os.path.join(a, 'out', r), 'rb').read() for r in ('zx81.rom', 'zx80.rom', 'zx81x2.rom')]
    for n, d in items.items():                  # (a ROM's code, its first 64 bytes or its middle, in any file, as bytes or as a header's numbers)
        low = re.sub(rb'\s', b'', d.lower())
        for r in roms:
            for piece in (r[:64], r[2048:2112]):
                if piece in d or b','.join(b'0x%02x' % x for x in piece) in low:
                    sys.exit('%s holds a ROM' % n)
    with zipfile.ZipFile(OUT, 'w', zipfile.ZIP_DEFLATED) as z:
        for n, d in items.items():
            i = zipfile.ZipInfo(n, time.localtime()[:6])
            i.compress_type = zipfile.ZIP_DEFLATED
            i.external_attr = 0o644 << 16
            z.writestr(i, d)
    print('%s: %d files, %d bytes, no ROM' % (OUT, len(items), os.path.getsize(OUT)))


if __name__ == '__main__':
    main()
