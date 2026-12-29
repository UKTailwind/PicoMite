"""make.py: printer.app for the PicoMite: text files, .BAS listings and pictures (JPEG, PNG and BMP) printed on a
printer on the network. All that is here but this file is the same, byte for byte, in the CMM2's and the PicoMite's
repositories. It needs a build that runs programs and has Wi-Fi (the PC3), and OPTION WIFI.

    python apps/printer/make.py

makes out/printer.app, and out/zip/ as it goes into the programs zip:
    printer/printer.app
    licences/DejaVu-LICENSE.txt                  the font's
    licences/libjpeg-README.txt, libpng-LICENSE.txt, zlib-LICENSE.txt
then, at the prompt (the address once: it is kept in printer.cfg beside the program):
    RUN "B:/printer/printer.app", "-a 192.168.1.20"
    RUN "B:/printer/printer.app", "photo.jpg"
JPEG is the Independent JPEG Group's libjpeg and PNG is libpng with zlib, each fetched as its release archive into src/ and
checked by its SHA-256; only the parts that decode are built.
"""
import hashlib, os, re, shutil, subprocess, sys, tarfile, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(HERE, 'out')
SRC = os.path.join(HERE, 'src')
OURS = ['printer.c', 'text.c', 'picture.c', 'escpr.c', 'escp2.c', 'airprint.c', 'ipp.c', 'pcl.c', 'sheet.c', 'out.c']
LIBS = {                                        # folder: (url, SHA-256, the sources that decode)
    'jpeg-9f': ('https://www.ijg.org/files/jpegsrc.v9f.tar.gz',
                '04705c110cb2469caa79fb71fba3d7bf834914706e9641a4589485c1f832565b',
                'jaricom jcomapi jdapimin jdapistd jdarith jdatasrc jdcoefct jdcolor jddctmgr jdhuff jdinput jdmainct '
                'jdmarker jdmaster jdmerge jdpostct jdsample jerror jidctflt jidctfst jidctint jmemmgr jmemnobs jquant1 '
                'jquant2 jutils'),
    'libpng-1.6.59': ('https://download.sourceforge.net/libpng/libpng-1.6.59.tar.xz',
                      'd80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389',
                      'png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset pngtrans'),
    'zlib-1.3.1': ('https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.xz',
                   '38ef96b8dfe510d42707d9c781877914792541133e1870841463bfa73f883e32',
                   'adler32 crc32 inffast inflate inftrees zutil'),
}


def fetch():
    os.makedirs(SRC, exist_ok=True)
    for name, (url, sha, _) in LIBS.items():
        if os.path.isdir(os.path.join(SRC, name)):
            continue
        arc = os.path.join(SRC, os.path.basename(url))
        if not os.path.exists(arc):
            print('fetching', url)
            urllib.request.urlretrieve(url, arc)
        got = hashlib.sha256(open(arc, 'rb').read()).hexdigest()
        if got != sha:
            sys.exit('%s: its SHA-256 is %s, not %s' % (arc, got, sha))
        with tarfile.open(arc) as t:
            t.extractall(SRC, filter='data')
    png = os.path.join(SRC, 'libpng-1.6.59')    # libpng's settings: its own, less all that writes
    s = open(os.path.join(png, 'scripts', 'pnglibconf.h.prebuilt')).read()
    s = re.sub(r'(?m)^#define (PNG_\w*WRITE\w*|PNG_SAVE_INT_32)_SUPPORTED$', r'/*#undef \1_SUPPORTED*/', s)
    conf = os.path.join(png, 'pnglibconf.h')
    if not os.path.exists(conf) or open(conf).read() != s:
        open(conf, 'w', newline='\n').write(s)


def includes():
    return [HERE, os.path.join(HERE, 'port')] + [os.path.join(SRC, n) for n in LIBS]


def main():
    fetch()
    os.makedirs(OUT, exist_ok=True)
    app = os.path.join(OUT, 'printer.app')
    listing = os.path.join(OUT, 'sources.txt')
    with open(listing, 'w', newline='\n') as f:
        f.write(''.join(os.path.join(HERE, n) + '\n' for n in OURS))
        f.write(''.join(os.path.join(SRC, n, c + '.c') + '\n' for n, (_, _, cs) in LIBS.items() for c in cs.split()))
    subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), app, '--sources', listing,
                    '--api', '1', '--no-printf-float', '--cflag=-Wall', '--cflag=-DPNG_ARM_NEON_OPT=0',
                    '--cflag=-DHAVE_UNISTD_H'] + sum([['-I', i] for i in includes()], []), check=True)
    z = os.path.join(OUT, 'zip')
    for d in ('printer', 'licences'):
        os.makedirs(os.path.join(z, d), exist_ok=True)
    shutil.copyfile(app, os.path.join(z, 'printer', 'printer.app'))
    for f, to in ((os.path.join(HERE, 'DejaVu-LICENSE.txt'), 'DejaVu-LICENSE.txt'),
                  (os.path.join(SRC, 'jpeg-9f', 'README'), 'libjpeg-README.txt'),
                  (os.path.join(SRC, 'libpng-1.6.59', 'LICENSE'), 'libpng-LICENSE.txt'),
                  (os.path.join(SRC, 'zlib-1.3.1', 'LICENSE'), 'zlib-LICENSE.txt')):
        shutil.copyfile(f, os.path.join(z, 'licences', to))
    print('%s: %d bytes' % (app, os.path.getsize(app)))


if __name__ == '__main__':
    main()
