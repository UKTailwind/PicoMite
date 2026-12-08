"""make.py: radio.app, an internet radio (and, in time, podcast player) for the PicoMite and the Colour Maximite 2:
docs/Internet_Radio_Study.md, from its step 2 on (Peter, 6 December 2026: "carry on developing the app"). One set of
sources for both machines, kept here; the CMM2's is built from here with the CMM2 tree's tools/sdk and apps/curl.

    python apps/radio/make.py [pico] [options]     out/radio.app, for the PicoMite (PC3, PicoCalc)
    python apps/radio/make.py cmm2 [options]       out/cmm2/radio.app (tree=FOLDER, or the environment's CMM2_TREE)
    python apps/radio/make.py host [options]       out/host/radio, with the PATH's cc (Linux, WSL): no sound, for
                                                   testing; with the network if the system has libcurl.so.4 (it is
                                                   built against apps/curl's copy of curl's headers)

Options:
    aac=helix|faad      the AAC decoder: Helix (fixed point; HE-AAC v2 in mono) or libfaad3 (floating point; all in
                        stereo; LGPL). Default helix: see docs/Internet_Radio_Study.md's results
    name=NAME           the program's name (default radio)
    arena=BYTES         (pico) the decoders' block of the SRAM (default 52000 with Helix: dec_helix.c says what each size holds)
    stack=BYTES         the stack (default: the PicoMite 64 KB, the CMM2 128 KB, as curl.app)
    -O3 and the like    passed to the compiler

It is built on:
    apps/codecbench     the decoders and their fetching (dec_mp3.c, dec_helix.c, dec_faad.c; make.py's fetch)
    apps/curl           libcurl, mbedTLS and zlib as curl.app builds them, and its port/ (sockets, TLS, stdio), from the
                        tree being built for; their sources are fetched by apps/curl/make.py if they are not there
then, at the prompt:
    RUN "B:/radio/radio.app", "http://stream.example.com/live.mp3"
"""
import importlib.util, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(HERE, 'out')
CB = os.path.join(REPO, 'apps', 'codecbench')


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def font(work):
    """radio_font.h: Spleen's 6x12 characters 32 to 126, a byte a row with the left pixel its top bit, from
    apps/vt100's copy of the font (fetched by its make.py the first time)"""
    vt = load('vt100_make', os.path.join(REPO, 'apps', 'vt100', 'make.py'))
    bdf = os.path.join(vt.SPLEEN, 'spleen-6x12.bdf')
    if not os.path.exists(bdf):
        vt.fetch()
    g = vt.read_bdf(bdf, 6, 12)
    rows = ['    { ' + ', '.join('0x%02X' % (r << 2) for r in g[c]) + ' },   /* %s */' % (chr(c) if c not in (47, 92) else 'slash' if c == 47 else 'backslash')
            for c in range(32, 127)]
    text = ('/* made by apps/radio/make.py from Spleen 6x12 (Frederic Cambus, BSD-2-Clause) */\n'
            'static const uint8_t font6x12[95][12] = {\n' + '\n'.join(rows) + '\n};\n')
    p = os.path.join(work, 'radio_font.h')
    if not os.path.exists(p) or open(p).read() != text:
        open(p, 'w').write(text)


def main(argv=None, ui=None, home=None, default_name='radio'):
    """argv: the arguments (sys.argv's if None). A fork of the screens (apps/radiotouch) gives its own: ui, the
    sources that stand for ui.c and screen.c; home, its folder (its headers found first, its out/ built in); and
    its program's name."""
    cb = load('codecbench_make', os.path.join(CB, 'make.py'))
    target, opt, flags = 'pico', {}, []
    for a in (sys.argv[1:] if argv is None else argv):
        if a in ('pico', 'cmm2', 'host'):
            target = a
        elif a.startswith('-'):
            flags.append(a)
        elif '=' in a:
            opt[a.split('=', 1)[0]] = a.split('=', 1)[1]
        else:
            sys.exit(__doc__)
    name, aac = opt.get('name', default_name), opt.get('aac', 'helix')
    top = os.path.join(home, 'out') if home else OUT
    out = top if target == 'pico' else os.path.join(top, target)
    work = os.path.join(out, name + '.inc')                         # the shims and dr_mp3.h, for this build
    cb.shims(work)
    tree = REPO
    if target == 'cmm2':
        tree = opt.get('tree') or os.environ.get('CMM2_TREE') or sys.exit('cmm2: tree=FOLDER (the CMM2 firmware\'s tree), or set CMM2_TREE')
    shutil.copyfile(os.path.join(tree, 'Inc' if target == 'cmm2' else 'third_party_mod', 'dr_mp3.h'), os.path.join(work, 'dr_mp3.h'))

    mine = [os.path.join(HERE, f) for f in ('radio.c', 'player.c', 'source.c', 'episode.c', 'library.c')] + [os.path.join(CB, 'dec_mp3.c')]
    theirs, incs, defs = [], [work] + ([home] if home else []) + [HERE, CB], ['-DWITH_MP3', '-DTARGET_' + target.upper()]
    if aac == 'helix':
        cb.fetch(cb.HELIX, cb.HELIX_AT, cb.HELIX_FILES, cb.HELIX_SHA256)
        mine.append(os.path.join(CB, 'dec_helix.c'))
        theirs += [os.path.join(cb.HELIX, f + '.c') for f in cb.HELIX_C]
        incs.append(cb.HELIX)
        defs += ['-DWITH_HELIX', '-DARDUINO']
    elif aac == 'faad':
        cb.fetch(cb.FAAD, cb.FAAD_AT, cb.FAAD_FILES, cb.FAAD_SHA256)
        mine.append(os.path.join(CB, 'dec_faad.c'))
        theirs += [os.path.join(cb.FAAD, f.replace('/', os.sep)) for f in cb.FAAD_C]
        incs += [os.path.join(cb.FAAD, d) for d in ('include', 'common', 'libfaad')]
        defs += ['-DWITH_FAAD'] + cb.FAAD_DEFS
    else:
        sys.exit('aac=helix or aac=faad')
    hot = []
    if target == 'pico':                                            # (codecbench's arena.c says why)
        arena = int(opt.get('arena', '0'), 0) or (52000 if aac == 'helix' else 32768)   # (dec_helix.c: either part of its state)
        mine.append(os.path.join(CB, 'arena.c'))
        defs.append('-DDEC_ARENA=%d' % arena)
        if aac == 'helix':
            hot.append(os.path.join(cb.HELIX, 'sbrqmf.c'))
    os.makedirs(out, exist_ok=True)
    if target != 'host':                                            # the screens: ui.c, screen.c and the font they draw with
        mine += ui or [os.path.join(HERE, 'ui.c'), os.path.join(HERE, 'screen.c')]
        font(work)

    if target == 'host':
        cc = shutil.which('cc') or shutil.which('gcc') or sys.exit('host: no cc on the PATH (run it under Linux or WSL)')
        import glob
        objs, libs = [], ['-lm']
        so = glob.glob('/usr/lib/*/libcurl.so.4') + glob.glob('/usr/lib/libcurl.so.4')
        hdr = glob.glob(os.path.join(REPO, 'apps', 'curl', 'src', 'curl-*', 'include'))
        if so and hdr:
            defs.append('-DWITH_NET')
            incs.append(hdr[0])
            libs.append(so[0])
        os.makedirs(os.path.join(out, name + '.obj'), exist_ok=True)
        for s in mine + theirs:                                     # (ours with every warning, the decoders' with none)
            o = os.path.join(out, name + '.obj', os.path.basename(os.path.dirname(s)) + '_' + os.path.basename(s)[:-2] + '.o')
            warn = ['-Wall', '-Wextra'] if s in mine and 'dec_mp3' not in s else ['-w']
            if subprocess.run([cc, '-O2', '-std=gnu11', '-DHOST'] + warn + defs + flags + ['-I' + i for i in incs] + ['-c', s, '-o', o]).returncode:
                sys.exit(1)
            objs.append(o)
        sys.exit(subprocess.run([cc] + objs + libs + ['-o', os.path.join(out, name)]).returncode)

    curl = load('curl_make', os.path.join(tree, 'apps', 'curl', 'make.py'))
    curl.fetch_all()
    if target == 'cmm2':
        lib = curl.sources(tool=False)
    else:                                                           # (the PicoMite's list has curl's tool in it: left out)
        tool = os.path.join(curl.CURL, 'src') + os.sep
        lib = [s for s in curl.sources() if not s.startswith(tool) and os.path.basename(s) != 'curl_main.c']
    stack = int(opt.get('stack', '0'), 0) or (128 if target == 'cmm2' else 64) * 1024
    listfile = os.path.join(out, name + '.sources')
    open(listfile, 'w').write('\n'.join(mine + [os.path.join(HERE, 'ca.c')] + theirs + lib) + '\n')
    app = os.path.join(out, name + '.app')
    cmd = [sys.executable, '-I', os.path.join(tree, 'tools', 'sdk', 'build.py'), app, '--sources', listfile,
           '--heap', str(2 << 20), '--stack', str(stack), '--cflag=-w']
    cmd += ['--api', '21'] if target == 'cmm2' else ['--api', '1', '--psram']
    cmd += ['--cflag=' + f for f in defs + ['-DWITH_NET', '-DAPP_STACK=%d' % stack] + curl.FLAGS + flags]
    for i in incs + curl.includes():
        cmd += ['-I', i]
    cmd += ['--ldflag=' + f for f in curl.LDFLAGS]
    for f in hot:
        cmd += ['--sram', f]
    if subprocess.run(cmd).returncode:
        sys.exit(1)
    print('%s: %d bytes (%s, AAC by %s)' % (app, os.path.getsize(app), {'pico': 'PicoMite', 'cmm2': 'CMM2'}[target], aac))


if __name__ == '__main__':
    main()
