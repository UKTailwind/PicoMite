#!/bin/bash
# compare.sh KICKSTART DISK FRAMES [the PC emulator's options, as --mouse 2000:0:0:1]: runs a disk on the PC (Linux, or WSL) with
# pico-amiga's own picture code and lean.c side by side, and compares every pixel of every frame. LEAN_SKIP=3 leaves each third frame
# undrawn by lean.c, as the player does when it is late, and compares the others. make.py first: it fetches pico-amiga.
# (AMIGA_FAST_MEM must go with AMIGA_SKIP_WAITS, as in make.py: only that way in are the reads of the hardware counted, and without it a loop
# that waits for the hardware is skipped for ever and the game stops.)
set -e
A=$(cd "$(dirname "$0")/.." && pwd); P=$A/pico-amiga; O=${TMPDIR:-/tmp}/amiga-compare; mkdir -p "$O"
kick=$(realpath "$1"); disk=$(realpath "$2"); frames=$3; shift 3
for f in "$P"/src/amiga/*.c "$P"/external/musashi/{m68kcpu.c,gen/m68kops.c,softfloat/softfloat.c} "$P"/src/pico/dms.c "$P"/host/main.c "$A"/src/{lean,ipf}.c "$A"/test/compare.c; do
  x=""; case $f in */denise.c) x="-include $A/test/as_full.h";; */lean.c) x="-Wall -include $A/test/as_lean.h";; esac
  gcc -c -O2 -w -DHOST_IPF -DM68K_INSTRUCTION_HOOK=0 -DAMIGA_SKIP_WAITS -DAMIGA_FAST_MEM -DAMIGA_FAST_FETCH -I"$P"/src/amiga -I"$P"/src/pico -I"$P"/external/musashi -I"$P"/external/musashi/gen -I"$A"/src $x "$f" -o "$O/$(basename "$f" .c).o" &
done; wait
gcc -o "$O/compare" "$O"/*.o -lpthread -lm
"$O/compare" --rom "$kick" --slow --adf "$disk" --raw-speed 4 --frames "$frames" "$@" 2>&1 | grep "compare:\|diff:"
