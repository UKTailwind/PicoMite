"""make.py: builds codecbench, which times the decoders an internet radio would carry (step 1 of
docs/Internet_Radio_Study.md: Peter, 6 December 2026, "Yes, build it"): dr_mp3 for MP3, and for AAC both Helix (fixed
point, no parametric stereo) and libfaad3 (floating point, with it), each decoding a station's own frames to nothing.

    python apps/codecbench/make.py [pico] [options]     out/codecbench.app, for the PicoMite (PC3, PicoCalc)
    python apps/codecbench/make.py cmm2 [options]       out/cmm2/codecbench.app, with the CMM2 tree's tools/sdk
                                                        (tree=FOLDER, or the environment's CMM2_TREE)
    python apps/codecbench/make.py host [options]       out/host/codecbench, with the PATH's cc (Linux, WSL)

Options:
    name=NAME           the program's name (default codecbench)
    with=mp3,helix      the decoders built in (default mp3,helix,faad)
    sram=NAME,...       (pico) those sources' code in the program's SRAM part: mp3 (all of dr_mp3), a Helix file
                        (sbrqmf, sbrhfgen, dct4, fft, imdct ...: helix/NAME.c), a libfaad3 one as faad/NAME (faad/sbr,
                        faad/fft), or a set: aac-lc, aac-sbr
    axi=NAME,...        (cmm2) the same, in a G2's or G3's AXI RAM (the program then needs a G2)
    arena=BYTES         (pico) the decoders' state in the program's SRAM part and not its PSRAM heap (arena.h):
                        80000 holds Helix with SBR; dr_mp3 decodes on a stack there
    stack=BYTES         the stack (default: the PicoMite 32 KB, the CMM2 64 KB)
    -O3 and the like    passed to the compiler

The decoders are fetched the first time, each file from its repository at a fixed commit, into helix/ and faad3/
(git ignores them), and the SHA-256 of each set is checked:
    Helix AAC   github.com/earlephilhower/BackgroundAudio 1.4.4, src/libhelix-aac (RealNetworks' decoder, RPSL, with
                the SBR that BackgroundAudio's timings on the Pico 2 used)
    libfaad3    github.com/FreewareAdvancedAudio/faac at c05fc29 (3.0.1 and after), libfaad and common (LGPL-2.1+)
dr_mp3.h is the tree's own: third_party_mod/dr_mp3.h here, Inc/dr_mp3.h on the CMM2 (copied into the build's folder,
because the firmware's include folders must stay off a program's -I).

The clips to time are recorded by getclips.py (30 s each from four stations), then at the prompt:
    RUN "B:/codecbench.app", "B:/clips/mp3.mp3 B:/clips/lc.aac B:/clips/he.aac B:/clips/hev2.aac"
"""
import hashlib, os, shutil, subprocess, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(HERE, 'out')
RAW = 'https://raw.githubusercontent.com/'

HELIX = os.path.join(HERE, 'helix')
HELIX_AT = 'earlephilhower/BackgroundAudio/94641100866beae2cc97dc925c0d4562ad168879/src/libhelix-aac/'
HELIX_C = ('aacdec aactabs bitstream buffers dct4 decelmnt dequant fft filefmt huffmanaac hufftabs imdct noiseless pns '
           'sbr sbrfft sbrfreq sbrhfadj sbrhfgen sbrhuff sbrimdct sbrmath sbrqmf sbrside sbrtabs stproc tns trigtabs').split()
HELIX_FILES = [f + '.c' for f in HELIX_C] + ['aaccommon.h', 'aacdec.h', 'assembly.h', 'bitstream.h', 'coder.h', 'sbr.h',
                                             'statname.h', 'readme.txt']
HELIX_SHA256 = '214d1e1a392792ac7bad49edc02d1e9e3b50241c33d5f64a70a1a59955f9dfbc'

FAAD = os.path.join(HERE, 'faad3')
FAAD_AT = 'FreewareAdvancedAudio/faac/c05fc29723fdcc8f853ee99439be0dfcff003d48/'
FAAD_C = ['libfaad/' + f + '.c' for f in 'decoder bits asc huffman syntax dequant stereo tns imdct sbr ps sbr_dec_tables'.split()] + \
         ['common/' + f + '.c' for f in ('fft', 'sbr_tables', 'sfb_tables')]
FAAD_FILES = FAAD_C + ['libfaad/' + f for f in ('faad_internal.h', 'faad_stats.h', 'faad_symbols.h', 'imdct_window.inc')] + \
             ['common/' + f for f in ('asc_codec.h', 'atomic.h', 'bits.h', 'build_defaults.h', 'common_symbols.h',
                                      'faac_endian.h', 'fft.h', 'sbr_tables.h', 'sfb_tables.h')] + \
             ['include/faad3.h', 'docs/libfaad.md', 'COPYING']
FAAD_SHA256 = 'f30878bf34bcc6edda04630ef98e9445d11af02f01dbfa2cd175f8885eae945a'
# libfaad3 as its meson.build builds it for two channels, without DAB's frame lengths or dynamic range control
# (and one thread: its once-only table set-up without C11's atomics, whose wait loop is no use to a program)
FAAD_DEFS = ['-DCOMMON_PREFIX=faad_', '-DMAX_CHANNELS=2', '-DFAAD_DISABLE_DRC', '-DFAAD_DISABLE_DAB', '-D__STDC_NO_ATOMICS__']

SETS = {            # sram= and axi= names for what the decoders spend their time in
    'aac-lc': ['dct4', 'fft', 'imdct', 'huffmanaac', 'dequant'],
    'aac-sbr': ['sbrqmf', 'sbrfft', 'sbrhfgen', 'sbrhfadj'],
}


def fetch(folder, at, files, sha256):
    """the files, each from its repository at the commit, once; then the set's SHA-256, every time"""
    for f in files:
        p = os.path.join(folder, f.replace('/', os.sep))
        if not os.path.exists(p):
            print('fetching', at.split('/')[1], f, flush=True)
            data = urllib.request.urlopen(urllib.request.Request(RAW + at + f, headers={'User-Agent': 'codecbench/1.0'}),
                                          timeout=120).read()
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'wb').write(data)
    h = hashlib.sha256()
    for f in sorted(files):
        h.update(f.encode() + b'\0' + open(os.path.join(folder, f.replace('/', os.sep)), 'rb').read())
    if h.hexdigest() != sha256:
        sys.exit('%s: SHA-256 %s, not %s' % (folder, h.hexdigest(), sha256))


def shims(folder):
    """Helix as BackgroundAudio has it includes Arduino's headers: empty ones, and PROGMEM as nothing"""
    os.makedirs(folder, exist_ok=True)
    for name, text in (('Memory.h', '/* (make.py: the PicoMite\'s dr_mp3.h asks for the firmware\'s; its file reader, not used\n'
                                    '   here, takes its work space from MMBasic\'s heap: from malloc) */\n#include <stdlib.h>\n'
                                    '#define GetMemory(n) calloc(1, (n))\n#define FreeMemory(p) free(p)\n'
                                    '#define ReAllocMemory(p, n) realloc((p), (n))\n'
                                    'static inline void FreeMemorySafe(void **p) { free(*p); *p = NULL; }\n'),
                       ('Arduino.h', '/* (make.py: Helix AAC asks for it) */\n'),
                       ('pgmspace.h', '/* (make.py: Helix AAC keeps its tables in PROGMEM) */\n#define PROGMEM\n')):
        p = os.path.join(folder, name)
        if not os.path.exists(p) or open(p).read() != text:
            open(p, 'w', newline='\n').write(text)


def main():
    target, opt, flags = 'pico', {}, []
    for a in sys.argv[1:]:
        if a in ('pico', 'cmm2', 'host'):
            target = a
        elif a.startswith('-'):
            flags.append(a)
        elif '=' in a:
            opt[a.split('=', 1)[0]] = a.split('=', 1)[1]
        else:
            sys.exit(__doc__)
    name = opt.get('name', 'codecbench')
    use = opt.get('with', 'mp3,helix,faad').split(',')
    out = OUT if target == 'pico' else os.path.join(OUT, target)
    work = os.path.join(out, name + '.inc')                         # the shims and dr_mp3.h, for this build
    shims(work)
    tree = REPO
    if target == 'cmm2':
        tree = opt.get('tree') or os.environ.get('CMM2_TREE') or sys.exit('cmm2: tree=FOLDER (the CMM2 firmware\'s tree), or set CMM2_TREE')
    mp3h = os.path.join(tree, 'Inc' if target == 'cmm2' else 'third_party_mod', 'dr_mp3.h')

    srcs, incs, defs = [os.path.join(HERE, 'codecbench.c')], [work, HERE], []
    hot = {}                                                        # a name for sram= or axi=: its source
    if 'mp3' in use:
        shutil.copyfile(mp3h, os.path.join(work, 'dr_mp3.h'))
        srcs.append(os.path.join(HERE, 'dec_mp3.c'))
        defs.append('-DWITH_MP3')
        hot['mp3'] = srcs[-1]
    if 'helix' in use:
        fetch(HELIX, HELIX_AT, HELIX_FILES, HELIX_SHA256)
        srcs += [os.path.join(HERE, 'dec_helix.c')] + [os.path.join(HELIX, f + '.c') for f in HELIX_C]
        incs.append(HELIX)
        defs += ['-DWITH_HELIX', '-DARDUINO']                       # (ARDUINO: assembly.h's plain C, as on the Pico 2)
        hot.update((f, os.path.join(HELIX, f + '.c')) for f in HELIX_C)
    if 'faad' in use:
        fetch(FAAD, FAAD_AT, FAAD_FILES, FAAD_SHA256)
        srcs += [os.path.join(HERE, 'dec_faad.c')] + [os.path.join(FAAD, f.replace('/', os.sep)) for f in FAAD_C]
        incs += [os.path.join(FAAD, d) for d in ('include', 'common', 'libfaad')]
        defs += ['-DWITH_FAAD'] + FAAD_DEFS
        hot.update(('faad/' + os.path.basename(f)[:-2], os.path.join(FAAD, f.replace('/', os.sep))) for f in FAAD_C)
    fast = []
    for n in (opt.get('sram') or opt.get('axi') or '').split(','):
        for m in SETS.get(n, [n] if n else []):
            fast.append(hot.get(m) or sys.exit('sram=/axi=: no source called %s among: %s' % (m, ' '.join(sorted(hot)))))
    stack = int(opt.get('stack', '0'), 0) or (64 if target == 'cmm2' else 32) * 1024
    what = '%s%s%s' % ({'pico': 'PicoMite', 'cmm2': 'CMM2', 'host': 'PC'}[target],
                       ''.join(', ' + k + '=' + opt[k] for k in ('sram', 'axi', 'arena', 'stack') if k in opt), ''.join(' ' + f for f in flags))
    defs += ['-DAPP_STACK=%d' % stack, '-DBUILD_NAME="%s"' % what, '-DTARGET_' + target.upper()]
    os.makedirs(out, exist_ok=True)

    if target == 'host':
        cc = shutil.which('cc') or shutil.which('gcc') or sys.exit('host: no cc on the PATH (run it under Linux or WSL)')
        cmd = [cc, '-O2', '-std=gnu11', '-w', '-DHOST'] + defs + flags + ['-I' + i for i in incs] + srcs + \
              ['-lm', '-o', os.path.join(out, name)]
        sys.exit(subprocess.run(cmd).returncode)

    if target == 'pico':
        if 'arena' in opt:                                          # arena=BYTES: the decoders' state in the SRAM (arena.h)
            srcs.append(os.path.join(HERE, 'arena.c'))
            defs.append('-DDEC_ARENA=%d' % int(opt['arena'], 0))
    cmd = [sys.executable, '-I', os.path.join(tree, 'tools', 'sdk', 'build.py'), os.path.join(out, name + '.app')] + srcs
    cmd += ['--heap', str(3 << 19), '--stack', str(stack), '--cflag=-w']      # (-w: the decoders' warnings are theirs)
    for i in incs:
        cmd += ['-I', i]
    cmd += ['--cflag=' + d for d in defs + flags]
    if target == 'pico':
        cmd += ['--api', '1', '--psram']
        for f in fast:
            cmd += ['--sram', f]
    else:
        cmd += ['--api', '10']
        for f in fast:                                              # (by the source's name alone: helix/fft and faad/fft both)
            cmd += ['--axi', os.path.splitext(os.path.basename(f))[0]]
        if fast:
            cmd.append('--g2')
    if subprocess.run(cmd).returncode:
        sys.exit(1)
    print('%s: %d bytes (%s)' % (os.path.join(out, name + '.app'), os.path.getsize(os.path.join(out, name + '.app')), what))


if __name__ == '__main__':
    main()
