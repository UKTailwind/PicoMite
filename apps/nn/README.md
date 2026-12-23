# apps/nn: neural networks on the PicoMite

The Colour Maximite 2's apps/nn (its repository, a545aac, 12 December 2026), ported: two neural network examples in
BASIC, which use the MATH commands for neural networks (in the firmware from V8.00.00RC5, 173d731), and nn.mod, a USER module
that runs networks trained on a PC with TinyMaix. On the PicoMite the files go on B:, the SD card (the CMM2's A: is
its card), in a folder `nn`, with `out/nn_digits.bin`, `out/nn_dtest.bin` and `out/nn_dtest.txt` beside the
programs and `out/nn.mod` and `out/models/` (as `models/`) for nn_models.bas.

| File | What it is |
|---|---|
| nn_xor.bas | A 2-4-1 network learns XOR while you watch, trained in BASIC with MATH SIGMOID and MATH V_OUTER. `RUN "nn_xor", SHOT` saves the finished screen as nn_xor.bmp. Any PicoMite with a screen. |
| nn_digits.bas | Draw a digit with the mouse (or the cursor keys and SPACE) and a 784-64-10 network says which it is: MATH V_MULT, C_ADD, CLAMP and MATH(MAX. `RUN "nn_digits", TEST` checks it on 200 test digits. Its weights are about 400 KB, so it needs PSRAM (a PicoMitePC3, for one). |
| nn_models.bas | Each example model run by nn.mod, its answer named and timed, and its outputs compared with the PC's. Needs nn.mod in B:/nn and out/models/ in B:/nn/models. |
| nnmod.c, make.py | nn.mod, a USER module (PicoMitePC3: USER modules need the loader's PSRAM): USER LOAD "B:/nn/nn", then USER MODEL, INFO, RUN (an array), READ, STAT, TIME and USER(TIME), described at the top of nnmod.c. `python make.py --ref` fetches TinyMaix at a pinned commit, builds out/nn.mod (24 KB) with this tree's tools/sdk, out/models/ (TinyMaix's example models, their pictures, the labels) and, with --ref, the PC's outputs (WSL's gcc). |
| tm_port.h, arch_arm_simd.h | Put over TinyMaix's own by make.py: its settings, and its DSP loops written with intrinsics, which the RP2350's Cortex-M33 runs as the CMM2's M7 does. |
| ref/nnref.c | The same model run on the PC (WSL's gcc, TinyMaix's plain C) for the reference outputs. |
| train_digits.py | Trains nn_digits.bas's network on MNIST with numpy alone (about 90 seconds) and writes out/: the weights, nn_digits.bin, and the test digits. Fetches MNIST into mnist/ the first time. |

What the port changed: nnmod.c is the CMM2's file, the same for both (`PMIMG_API_VERSION`, which only the PicoMite's
loader header defines, tells them apart). The PicoMite's loader has no services to read the screen or decode a
picture, so RUN SCREEN and RUN PICTURE are refused there and a model's input comes in an array. make.py builds with
this tree's SDK (no `--api 23`). nn_digits.bas finds the mouse with MM.INFO(USB n) and reads it with
DEVICE(MOUSE n, ...), where the CMM2 has MM.MOUSE and MOUSE(); the two programs use MODE 3 on a VGA or HDMI screen,
whose MODE 1 has two colours. nn_models.bas looks in B:. The CMM2's nn_check.bas is for its NN command, which the
PicoMite does not have.

Measured on a PicoComputer 3 (version 3.4) at 315 MHz, 12 December 2026, against the CMM2 G3 at 480 MHz:

| | PC3 | G3 |
|---|---|---|
| nn_xor: 1,500 rounds, drawing included | 16 s | 6.9 s |
| nn_digits: the weights read | 56 ms | 0.3 s |
| nn_digits: a drawing normalised and classified | 214 ms | 86 ms |
| nn_digits TEST: the 200 test digits | 197 right, every answer the PC's | 197 right, the same |
| nn.mod, mnist (28 x 28 grey) | 0.6 ms | 0.3 ms |
| nn.mod, cifar10 (32 x 32 colour) | 113 ms | 23.1 ms |
| nn.mod, vww96 (96 x 96 colour, a person or not) | 217 ms | 70.9 ms |
| nn.mod, mbnet128 (MobileNet v1 0.25, 1,000 ImageNet classes) | 357 ms | 105.5 ms |

nn.mod's outputs for all 14 pictures are the PC's to the bit, as on the CMM2. The module's heap, with the model and
TinyMaix's buffers, is in the PSRAM.

## Licences

The programs and train_digits.py are the firmware's licence. The weights are trained on MNIST (Yann LeCun, Corinna
Cortes and Christopher J.C. Burges), which is published under the Creative Commons Attribution-Share Alike 3.0
licence: the programs zip should carry that attribution with nn_digits.bin, and the test digits in nn_dtest.bin are
MNIST's own.

nn.mod is built from TinyMaix (Copyright 2022 Sipeed Technology Co., Ltd., Apache License 2.0); tm_port.h and
arch_arm_simd.h are TinyMaix's files changed, and say so. Its example models and pictures come from TinyMaix's
repository: the COCO pictures (vww96_*) are from the COCO data set, whose images carry their own Flickr licences, and
should not go in the programs zip without checking them.
