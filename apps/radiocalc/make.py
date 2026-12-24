"""make.py: radiocalc.app, radio.app with screens of its own for the PicoCalc (320 x 320, no touch: ui.c and screen.c
here). All the rest is apps/radio's, and it is that folder's make.py that builds it, with the same options.

    python apps/radiocalc/make.py [options]        out/radiocalc.app, for the PicoMitePicoCalc build
"""
import importlib.util, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
RADIO = os.path.join(os.path.dirname(HERE), 'radio')


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


radio = load('radio_make', os.path.join(RADIO, 'make.py'))


def fonts(work):
    """radiocalc_font.h: Spleen's 6x12, 8x16 and 12x24 characters 32 to 126 and 160 to 255 (Latin-1's accents), and its
    32x64 figures, colon and dash; a glyph is its rows, each of (width + 7) // 8 bytes with the left pixel the top bit"""
    vt = load('vt100_make', os.path.join(radio.REPO, 'apps', 'vt100', 'make.py'))
    latin = list(range(32, 127)) + list(range(160, 256))
    text = '/* made by apps/radiocalc/make.py from Spleen (Frederic Cambus, BSD-2-Clause) */\n'
    for name, w, h, codes in (('small_bits', 6, 12, latin), ('text_bits', 8, 16, latin), ('name_bits', 12, 24, latin),
                              ('clock_bits', 32, 64, [ord(c) for c in '0123456789:-'])):
        bdf = os.path.join(vt.SPLEEN, 'spleen-%dx%d.bdf' % (w, h))
        if not os.path.exists(bdf):
            vt.fetch()
        g, n = vt.read_bdf(bdf, w, h), (w + 7) // 8
        missing = [c for c in codes if c not in g]
        if missing:
            sys.exit('spleen-%dx%d has no character %s' % (w, h, missing))
        rows = [', '.join('0x%02X' % b for r in g[c] for b in (r << (8 * n - w)).to_bytes(n, 'big')) for c in codes]
        text += 'static const uint8_t %s[%d] = {\n%s\n};\n' % (name, len(codes) * h * n, ',\n'.join('    ' + r for r in rows))
    p = os.path.join(work, 'radiocalc_font.h')
    if not os.path.exists(p) or open(p).read() != text:
        open(p, 'w').write(text)


if __name__ == '__main__':
    if any(a in ('cmm2', 'host') for a in sys.argv[1:]):
        sys.exit(__doc__)
    # VOLUME_FIRST: full, as the PicoCalc has a volume wheel, after the PWM and its filter: less here only loses bits
    radio.main(home=HERE, ui=('ui.c', 'screen.c'), name='radiocalc', fonts=fonts, defines=['-DVOLUME_FIRST=100'])
