"""make.py: builds tts.app, text to speech for the PicoMite, on SVOX PicoTTS, the voices Android had until 2013
(Peter, 26 December 2026: "build a TTS app for the Picomite using SVOX PicoTT").

The engine (Apache 2.0) and its six voices are fetched the first time, each file from github.com/ihuguet/picotts at the commit
below, into apps/tts/picotts (git ignores it), and the SHA-256 of the set is checked. patches/*.patch, the faults found
in the engine (each says which), are applied to copies in out/patched: what was fetched stays as published.

    python apps/tts/make.py             out/tts.app and out/mod/tts.mod (PLAY TTS's module), and out/tts/ as it goes into the programs zip:
                                        the two, the voices, the licence
    python apps/tts/make.py test        for this PC (Linux, or Windows with WSL): the resampler with tones, the module's queue, a sentence in each voice
                                        against the sums below, and random texts said under the address sanitizer
    python apps/tts/make.py say VOICE FILE.wav TEXT      the same speech as the board's, made here
Options: -O3 and the like, passed to the compiler; sram=NAME,... those engine files' code in the SRAM (default: SRAM below)
then, at the prompt:
    RUN "B:/tts/tts.app", "Hello, this is the PicoMite."
"""
import concurrent.futures, glob, hashlib, os, re, shutil, subprocess, sys, tempfile, time, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, 'picotts')
OUT = os.path.join(HERE, 'out')
AT = 'https://raw.githubusercontent.com/ihuguet/picotts/21089d223e177ba3cb7e385db8613a093dff74b5/pico/'
SHA256 = 'f23457aff78951cc17af6a8f5616492c79ae8798e723f2f409f44664d30cb1cf'
BOTH = ('acph api base cep ctrl data dbg extapi fftsg kdbg kdt kfst klex know kpdf kpr ktab os pal pam pr rsrc sa sig sig2 spho tok '
        'trns wa').split()
LIB = ['lib/pico%s.%s' % (n, x) for n in BOTH for x in 'ch'] + \
      ['lib/picoapid.h', 'lib/picodefs.h', 'lib/picodsp.h', 'lib/picopltf.h', 'lib/NOTICE']
VOICES = ['lang/' + v for v in ('en-GB_ta.bin en-GB_kh0_sg.bin en-US_ta.bin en-US_lh0_sg.bin de-DE_ta.bin de-DE_gl0_sg.bin fr-FR_ta.bin '
                                'fr-FR_nk0_sg.bin es-ES_ta.bin es-ES_zl0_sg.bin it-IT_ta.bin it-IT_cm0_sg.bin').split()]
MINE = ['speech.c', 'resample.c', 'hot.c']        # with tts.c, tts.app; with tts_mod.c, tts.mod
WRAP = ['sigAllocate', 'picoos_allocate', 'picoos_deallocate']    # hot.c's
DEFS = ['-DPICO_PLATFORM=PICO_GENERIC']
HEAP = 3 << 20                                  # the least: the engine's 2.5 MB (speech.h), the sound's ring, a text
STACK = 0x2000                                  # (2.3 KB used: -DSTACKTEST)
MODSTACK = 0x1000                               # the module's: it runs beside a BASIC program, so its stack is no bigger than it must be
# code in the SRAM, 33 KB, and there with it hot.c's arrays and the resampler's table, 39 KB. The PC3 at 378 MHz made 9.2 s of speech in 5.9 s
# without, in 3.3 s with the code alone and in 1.8 s with both. picosig2's 28 KB too gained 5 per cent, and -O3 nothing
SRAM = ['picofftsg', 'picocep']
# test: a sentence in each voice, and the sum of its samples: the same on x86-64, a 32-bit ARM (qemu) and the PC3
SAID = {'en-GB': ('Hello. This is the PicoMite speaking, on the 26th of December 2026. How are you today?', 'e72e7fb0'),
        'en-US': ('Hello. This is the PicoMite speaking, on the 26th of December 2026. How are you today?', 'a9cb061b'),
        'de-DE': ('Hallo. Hier spricht der PicoMite, am 26. Dezember 2026. Wie geht es Ihnen heute?', 'c3f0b356'),
        'fr-FR': ('Bonjour. Ici le PicoMite, le 26 décembre 2026. Comment allez-vous ?', '5d6f3a5e'),
        'es-ES': ('Hola. Soy el PicoMite, el 26 de diciembre de 2026. ¿Cómo está usted?', '048b2f7e'),
        'it-IT': ('Buongiorno. Sono il PicoMite, il 26 dicembre 2026. Come sta oggi?', 'd8e3d095')}


def fetch():
    """the files, each from its repository at the commit, once; then the set's SHA-256"""
    def one(f):
        p = os.path.join(SRC, f.replace('/', os.sep))
        if not os.path.exists(p):
            data = urllib.request.urlopen(urllib.request.Request(AT + f, headers={'User-Agent': 'make/1.0'}), timeout=120).read()
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'wb').write(data)
    if not os.path.exists(SRC):
        print('fetching PicoTTS and its voices, 8 MB', flush=True)
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        list(ex.map(one, LIB + VOICES))
    h = hashlib.sha256()
    for f in sorted(LIB + VOICES):
        h.update(f.encode() + b'\0' + open(os.path.join(SRC, f.replace('/', os.sep)), 'rb').read())
    if h.hexdigest() != SHA256:
        sys.exit('%s: SHA-256 %s, not %s' % (SRC, h.hexdigest(), SHA256))


def patched():
    """the engine's sources, those that patches/*.patch change as copies in out/patched (written only when they differ, so that only
    they are compiled again)"""
    dest = os.path.join(OUT, 'patched')
    patches = sorted(glob.glob(os.path.join(HERE, 'patches', '*.patch')))
    names = sorted({f for p in patches for f in re.findall(r'^\+\+\+ b/(\S+)', open(p).read(), re.M)})
    with tempfile.TemporaryDirectory() as tmp:
        for f in names:
            os.makedirs(os.path.dirname(os.path.join(tmp, f)), exist_ok=True)
            shutil.copyfile(os.path.join(SRC, f), os.path.join(tmp, f))
        for p in patches:
            subprocess.run(['git', '-c', 'core.autocrlf=false', 'apply', '--whitespace=nowarn', p], cwd=tmp, check=True)
        for f in names:
            new, to = open(os.path.join(tmp, f), 'rb').read(), os.path.join(dest, f)
            if new == open(os.path.join(SRC, f), 'rb').read():
                sys.exit('the patches did not change ' + f)
            if not os.path.exists(to) or open(to, 'rb').read() != new:
                os.makedirs(os.path.dirname(to), exist_ok=True)
                open(to, 'wb').write(new)
    return [os.path.join(dest if f in names else SRC, f.replace('/', os.sep)) for f in LIB if f.endswith('.c')]


def image(name, mine, engine, extra, flags, sram):
    """out/name by tools/sdk/build.py, from mine and the engine. The module's objects and map are in a folder of their own"""
    out = os.path.join(OUT, 'mod' if name.endswith('.mod') else '', name)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    cmd = [sys.executable, '-I', os.path.join(REPO, 'tools', 'sdk', 'build.py'), out] + [os.path.join(HERE, f) for f in mine] + engine
    cmd += ['--api', '1', '--psram', '--heap', str(HEAP), '--no-printf-float'] + extra
    for i in (HERE, os.path.join(HERE, 'port'), os.path.join(SRC, 'lib')):
        cmd += ['-I', i]
    cmd += ['--cflag=' + f for f in DEFS + ['-DPICOMITE_APP', '-w'] + flags] + ['--ldflag=-Wl,--wrap=' + w for w in WRAP]
    for n in sram:
        cmd += ['--sram', next((s for s in [os.path.join(HERE, f) for f in mine] + engine if os.path.basename(s) == n + '.c'), n)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    print(r.stdout + r.stderr, end='')
    if r.returncode:
        sys.exit(1)
    return out


def pico(flags, sram):
    os.makedirs(OUT, exist_ok=True)
    engine = patched()
    files = [image('tts.app', ['tts.c'] + MINE, engine, ['--stack', hex(STACK)], flags, sram),
             image('tts.mod', ['tts_mod.c'] + MINE, engine, ['--stack', hex(MODSTACK), '--module'], flags, sram)]
    z = os.path.join(OUT, 'tts')                                    # as the programs zip has it
    os.makedirs(os.path.join(z, 'tts'), exist_ok=True)
    os.makedirs(os.path.join(z, 'licences'), exist_ok=True)
    for f in files:
        shutil.copyfile(f, os.path.join(z, 'tts', os.path.basename(f)))
    for v in VOICES:
        shutil.copyfile(os.path.join(SRC, v), os.path.join(z, 'tts', os.path.basename(v)))
    shutil.copyfile(os.path.join(SRC, 'lib', 'NOTICE'), os.path.join(z, 'licences', 'PicoTTS-NOTICE.txt'))
    print('%s; out/tts/ has them with the voices and the licence' % ', '.join('%s: %d bytes' % (f, os.path.getsize(f)) for f in files))


def posix(p):
    """a path as the PC's compiler wants it: WSL's name for it on Windows"""
    p = os.path.abspath(p).replace('\\', '/')
    return '/mnt/%s%s' % (p[0].lower(), p[2:]) if sys.platform == 'win32' else p


def linux(cmd, **kw):
    """cmd on this PC's Linux: WSL on Windows"""
    return subprocess.run((['wsl', '-e'] if sys.platform == 'win32' else []) + cmd, capture_output=True, text=True, encoding='utf-8', **kw)


def host(san=False):
    """out/host/say and resample_test, or, with the address sanitizer, out/asan/fuzz and mod_test"""
    d = os.path.join(OUT, 'asan' if san else 'host')
    os.makedirs(d, exist_ok=True)
    tests = ['test/fuzz.c', 'test/mod_test.c', 'tts_mod.c', 'resample.c'] if san else ['test/say.c', 'test/resample_test.c', 'resample.c']
    srcs = patched() + [os.path.join(HERE, f) for f in ['speech.c'] + tests]
    heads = glob.glob(os.path.join(HERE, '*.h')) + [os.path.join(REPO, 'loader', 'ttsmod.h')] + [os.path.abspath(__file__)]
    newest = max(os.path.getmtime(h) for h in heads)
    opt = ['-g', '-O1', '-fsanitize=address', '-fno-omit-frame-pointer'] if san else ['-O2']

    def cc(s):
        o = os.path.join(d, os.path.basename(s)[:-2] + '.o')
        if not os.path.exists(o) or os.path.getmtime(o) < max(newest, os.path.getmtime(s)):
            r = linux(['gcc'] + opt + DEFS + ['-w', '-I' + posix(HERE), '-I' + posix(os.path.join(SRC, 'lib')),
                                                         '-I' + posix(os.path.join(REPO, 'tools', 'sdk')), '-c', posix(s), '-o', posix(o)])
            if r.returncode:
                sys.exit(r.stderr)
        return posix(o)
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        objs = list(ex.map(cc, srcs))
    of = dict((os.path.basename(o)[:-2], o) for o in objs)
    engine = [o for n, o in of.items() if n not in ('say', 'fuzz', 'resample', 'resample_test', 'mod_test', 'tts_mod')]
    progs = {'fuzz': engine + [of['fuzz'], '-fsanitize=address', '-Wl,--wrap=picoos_allocate,--wrap=picoos_deallocate'],
             'mod_test': engine + [of[n] for n in ('mod_test', 'tts_mod', 'resample')] + ['-fsanitize=address']} if san else \
            {'say': engine + [of['say']], 'resample_test': [of['resample_test'], of['resample']]}
    for n, o in progs.items():
        r = linux(['gcc'] + o + ['-lm', '-o', posix(os.path.join(d, n))])
        if r.returncode:
            sys.exit(r.stderr)
    return posix(d) + '/'


def test():
    lang, bad = posix(os.path.join(SRC, 'lang')) + '/', 0
    with concurrent.futures.ThreadPoolExecutor(2) as ex:
        d, a = ex.map(host, (False, True))
    r = linux([d + 'resample_test'])
    print('the resampler: %s' % ('as it should be' if r.returncode == 0 else 'WRONG\n' + r.stdout))
    bad += r.returncode != 0
    r = linux(['env', 'ASAN_OPTIONS=detect_leaks=0', a + 'mod_test', lang])
    print('the module, with a board of its own: %s' % ('as it should be' if r.returncode == 0 else 'WRONG\n' + r.stdout + r.stderr[-3000:]))
    bad += r.returncode != 0
    for v, (text, want) in SAID.items():
        r = linux([d + 'say', lang, v, posix(os.path.join(OUT, v + '.wav')), '100', '100', '100', text])
        m = re.search(r'sum (\w+)', r.stdout)
        got = m.group(1) if m else 'nothing: ' + r.stdout
        print('%s: %s %s' % (v, r.stdout.strip(), '' if got == want else 'WRONG, not %s' % want))
        bad += got != want
    first = int(time.time()) % 100000 * 10000                       # other texts every time; a failure prints its seed

    def one(vm):
        env = ['env', 'ASAN_OPTIONS=detect_leaks=0'] + (['MM=1'] if vm[1] else [])
        r = linux(env + [a + 'fuzz', lang, vm[0], str(first), '20'])
        return r.returncode, (r.stdout.strip() or r.stderr[-3000:].split('\r')[-1])
    with concurrent.futures.ThreadPoolExecutor(12) as ex:
        for code, out in ex.map(one, [(v, m) for v in SAID for m in (0, 1)]):
            print(out)
            bad += code != 0
    print('%d WRONG' % bad if bad else 'all as it should be')
    return bad != 0


def main():
    what, flags, sram, words = 'pico', [], SRAM, []
    a = sys.argv[1:]
    if a and a[0] in ('test', 'say', 'pico'):
        what, a = a[0], a[1:]
    for x in a:
        if what == 'say':
            words.append(x)
        elif x.startswith('-'):
            flags.append(x)
        elif x.startswith('sram='):
            sram = [n for n in x[5:].split(',') if n]
        else:
            sys.exit(__doc__)
    fetch()
    if what == 'pico':
        pico(flags, sram)
    elif what == 'test':
        sys.exit(test())
    elif len(words) < 3:
        sys.exit(__doc__)
    else:
        r = linux([host() + 'say', posix(os.path.join(SRC, 'lang')) + '/', words[0], posix(words[1]), '100', '100', '100', ' '.join(words[2:])])
        print(r.stdout + r.stderr)


if __name__ == '__main__':
    main()
