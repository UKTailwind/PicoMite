#!/bin/bash
# run.sh SCRIPT FOLDER [words]: apps/zx81 on a PC (Linux or WSL, gcc), by host_cmm2.c, which says what a script is. FOLDER has the ROMs, config.ini and
# the programs, as on a card. Built in ~/zx81_host (or ~/zx81_host_cmm2), again when a source has changed; make.py must have fetched and patched picozx81 (make.py --fetch).
H=$(cd "$(dirname "$0")" && pwd); A=$(dirname "$H"); R=$(dirname "$(dirname "$A")"); P=$A/picozx81; O=~/zx81_host
# as the PicoMite's, or in the CMM2's repository as its (three pictures, and the DMA2D at each frame's blanking)
D=-DPICOMITE; [ -f "$R/Inc/cmm2img.h" ] && { D=; O=~/zx81_host_cmm2; }; mkdir -p $O
F="-O2 -g -DHOST $D -DCMM2_APP -DSUPPORT_CHROMA -DLOAD_AND_SAVE -DI2S -DSTACK_BYTES=0 -fshort-enums -funsigned-char -fwrapv -fno-strict-aliasing -w ${SAN:-} \
 -I$A/stub -I$A -I$P/src -I$P/display -I$P/usb -I$R/tools/sdk"
S="$P/src/z80.c $P/src/zx8x.c $P/src/sound.c $P/src/loadp.c $P/src/hid_usb.c $P/src/emukeyboard.cpp $P/src/emuapi.cpp $P/src/emuvideo.cpp $P/src/menu.cpp \
 $A/zx81_app.c $A/ff_zx.c $A/ini.c $H/host_cmm2.c"
new=$(find "$A" -path "$P/.git" -prune -o \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name run.sh \) -newer $O/zx81_host -print 2>/dev/null | head -1)
if [ ! -f $O/zx81_host ] || [ -n "$new" ] || [ -n "${SAN:-}" ]; then
  rm -f $O/*.o $O/zx81_host; for f in $S; do
    c=gcc; x="-std=gnu11"; [ "${f##*.}" = cpp ] && { c=g++; x="-std=gnu++14"; }
    m=; [ "$(basename $f)" = zx81_app.c ] && m=-Dmain=app_main
    case $(basename $f) in z80.c|sound.c) m="-include $H/long32.h";; esac
    $c $F $x $m -c $f -o $O/$(basename $f).o & done; wait
  [ $(ls $O/*.o | wc -l) = $(echo $S | wc -w) ] || exit 1
  g++ ${SAN:-} -o $O/zx81_host $O/*.o || exit 1
fi
[ $# -ge 2 ] && exec $O/zx81_host "$@"
