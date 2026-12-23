"""make.py [--opt 0|1] [--cpu] [--ref]: nn.mod, the USER module that runs TinyMaix's INT8 models (nnmod.c), and the
example models and pictures to try it with. The PicoMite's (PicoMitePC3: USER modules need the loader and its PSRAM),
from the Colour Maximite 2's apps/nn (a545aac, 12 Dec 2026; the CMM2's docs/Neural_Net_Plan.md, layer 3, stage A):
the same nnmod.c, tm_port.h and arch_arm_simd.h, built with this tree's tools/sdk for the RP2350's Cortex-M33, which
has the M7's DSP instructions. RUN SCREEN and RUN PICTURE are the CMM2's only (nnmod.c says why).

- TinyMaix is fetched into TinyMaix/ at PIN the first time (git), and its C files copied to out/tm/ with this folder's
  tm_port.h in place of its own (tinymaix.h finds the one beside it), and its arch_arm_simd.h (the DSP loops written
  with intrinsics: GCC could not fit TinyMaix's inline assembly).
- out/nn.mod: built by tools/sdk/build.py --user, with a 1 MB heap, TinyMaix's faster layers (tm_layers_O1.c, TM_OPT1:
  MobileNet 105 ms on the G3, against 141 ms with --opt 0, its smallest) and the M7's DSP instructions (--cpu: plain
  C, 135 ms). 29 KB.
- out/models/: TinyMaix's example models as .tmdl files (from the C arrays in its tools/tmdl/), the pictures its
  examples use as raw bytes in the model's order (y, then x, then the channel), and the labels of CIFAR-10 and
  ImageNet, a line each.
- --ref: nnref.c built with the PC's gcc (WSL), TinyMaix's plain C at the same --opt, and run on each picture: its
  outputs as doubles in out/models/NAME.ref, for nn_models.bas to compare the board's with.

TinyMaix: Copyright 2022 Sipeed Technology Co., Ltd., Apache License 2.0 (TinyMaix/LICENSE). Its example models and
pictures are its repository's."""
import os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.path.join(HERE, '..', '..', 'tools', 'sdk')
URL = 'https://github.com/sipeed/TinyMaix.git'
PIN = '0532eceb92097dc97fb39b1d01a41f6736eb51bb'          # 5 Feb 2025, the newest on 12 Dec 2026
TM = os.path.join(HERE, 'TinyMaix')
OUT = os.path.join(HERE, 'out')
SRC = ['tm_model.c', 'tm_layers.c', 'tm_layers_O1.c', 'tm_stat.c']
CIFAR10 = ['airplane', 'automobile', 'bird', 'cat', 'deer', 'dog', 'frog', 'horse', 'ship', 'truck']
MODELS = {'mnist': 'mnist_valid_q', 'cifar10': 'cifar10_q', 'vww96': 'vww96_q', 'mbnet128': 'mbnet128_0.25_q'}


def run(cmd, **kw):
    print('>', ' '.join(cmd), flush=True)
    subprocess.run(cmd, check=True, **kw)


def fetch():
    if not os.path.isdir(TM):
        run(['git', 'clone', '-q', URL, TM])
    head = subprocess.run(['git', '-C', TM, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    if head != PIN:
        run(['git', '-C', TM, '-c', 'advice.detachedHead=false', 'checkout', '-q', PIN])


def sources():
    d = os.path.join(OUT, 'tm')
    os.makedirs(d, exist_ok=True)
    for f in os.listdir(os.path.join(TM, 'src')):
        if f.endswith('.h') or f in SRC:
            shutil.copy(os.path.join(TM, 'src', f), d)
    shutil.copy(os.path.join(TM, 'include', 'tinymaix.h'), d)
    shutil.copy(os.path.join(HERE, 'tm_port.h'), d)
    shutil.copy(os.path.join(HERE, 'arch_arm_simd.h'), d)       # the DSP loops in intrinsics (that file says why)
    return d


def carray(path, name=None):
    """The numbers of a C array's initialiser (the first one, or the one called name): data, not code."""
    t = open(path, encoding='latin-1').read()
    m = re.search((re.escape(name) if name else r'\w+') + r'\s*\[[^\]]*\]\s*=\s*\{', t)
    body = t[m.end():t.index('}', m.end())]
    return bytes(int(v, 0) & 0xFF for v in re.findall(r'0x[0-9a-fA-F]+|\d+', body))


def models():
    from PIL import Image
    d = os.path.join(OUT, 'models')
    os.makedirs(d, exist_ok=True)
    for short, h in MODELS.items():
        open(os.path.join(d, short + '.tmdl'), 'wb').write(carray(os.path.join(TM, 'tools', 'tmdl', h + '.h')))
    ex = os.path.join(TM, 'examples')
    pics = {'mnist_2': carray(os.path.join(ex, 'mnist', 'main.c'), 'mnist_pic'),
            'mbnet128_tiger': carray(os.path.join(ex, 'mbnet', 'pic128.h'))}
    for model, side, folder in (('cifar10', 32, 'cifar10'), ('vww96', 96, 'vww')):
        for f in sorted(os.listdir(os.path.join(ex, folder, 'pic'))):
            if not f.lower().endswith(('.jpg', '.jpeg', '.png', '.bmp')):
                continue
            img = Image.open(os.path.join(ex, folder, 'pic', f)).convert('RGB').resize((side, side), Image.LANCZOS)
            stem = os.path.splitext(f)[0]
            pics[model + '_' + (stem[-4:] if stem.startswith('COCO') else stem)] = img.tobytes()   # COCO_train2014_000000000250: 0250
    for k, v in pics.items():
        open(os.path.join(d, k + '.raw'), 'wb').write(v)
    cl = CIFAR10                                              # (TinyMaix's example spells horse "hrose")
    open(os.path.join(d, 'cifar10.txt'), 'w').write('\n'.join(cl) + '\n')
    t = open(os.path.join(ex, 'mbnet', 'label.c'), encoding='latin-1').read()
    il = re.findall(r'"((?:[^"\\]|\\.)*)"', t[t.index('{'):])
    open(os.path.join(d, 'mbnet128.txt'), 'w').write('\n'.join(s.replace('\\"', '"').replace("\\'", "'") for s in il) + '\n')
    print('models: %s; pictures: %s; labels: CIFAR-10 %d, ImageNet %d' % (', '.join(MODELS), ', '.join(pics), len(cl), len(il)))
    return pics


def wsl(p):
    return subprocess.run(['wsl.exe', 'wslpath', '-a', p.replace('\\', '/')], capture_output=True, text=True).stdout.strip()


def ref(tm, opt, pics):
    exe = os.path.join(OUT, 'nnref')
    src = [wsl(os.path.join(HERE, 'ref', 'nnref.c'))] + [wsl(os.path.join(tm, f)) for f in SRC]
    run(['wsl.exe', 'gcc', '-O2', '-ffp-contract=off', '-DTM_ARCH=0', '-DTM_OPT_LEVEL=%d' % opt, '-I', wsl(tm)] + src + ['-lm', '-o', wsl(exe)])
    d = os.path.join(OUT, 'models')
    for k in pics:
        model = k.split('_')[0]
        run(['wsl.exe', wsl(exe), wsl(os.path.join(d, model + '.tmdl')), wsl(os.path.join(d, k + '.raw')),
             wsl(os.path.join(d, k + '.ref'))])


def main():
    opt = int(sys.argv[sys.argv.index('--opt') + 1]) if '--opt' in sys.argv else 1
    fetch()
    tm = sources()
    # -ffp-contract=off: no fused multiply-adds, so that a model's outputs are the PC's to the bit (with them, one of
    # MobileNet's 1,000 outputs on the tiger came out one step of its scale lower; the time is the same)
    flags = ['--cflag=-DTM_OPT_LEVEL=%d' % opt, '--cflag=-ffp-contract=off'] + (['--cflag=-DTM_ARCH=0'] if '--cpu' in sys.argv else [])
    run([sys.executable, os.path.join(SDK, 'build.py'), os.path.join(OUT, 'nn.mod'), os.path.join(HERE, 'nnmod.c')] +
        [os.path.join(tm, f) for f in SRC] + ['-I', tm, '--user', '--heap', str(1 << 20)] + flags)   # (the heap in the PSRAM)
    pics = models()
    if '--ref' in sys.argv:
        ref(tm, opt, pics)


if __name__ == '__main__':
    main()
