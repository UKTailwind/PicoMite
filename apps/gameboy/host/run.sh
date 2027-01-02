#!/bin/bash
# run.sh SCRIPT FOLDER [words]: apps/gameboy on a PC (Linux or WSL, gcc), by host_cmm2.c, which says what a script is. FOLDER has the games, as on a card.
# Built in ~/gb_host_pm (or ~/gb_host_cmm2), again when a source has changed; make.py must have fetched pico-gameboy (make.py --fetch). AS=pm or AS=cmm2
# in the environment: as that one's, whichever repository this is.
H=$(cd "$(dirname "$0")" && pwd); A=$(dirname "$H"); R=$(dirname "$(dirname "$A")"); P=$A/pico-gameboy
[ -z "${AS:-}" ] && { AS=pm; [ -f "$R/Inc/cmm2img.h" ] && AS=cmm2; }
D=; [ $AS = pm ] && D=-DPICOMITE; O=~/gb_host_$AS${SAN:+_san}; mkdir -p $O
F="-O2 -g -DHOST $D -DSTACK_BYTES=0 -fshort-enums -funsigned-char -fwrapv -fno-strict-aliasing -w ${SAN:-} \
 -I$A/stub -I$A -I$A/out/core -I$P/inc -I$P/src -I$P/ext/minigb_apu -I$P/drivers/graphics -I$R/tools/sdk"
S="$A/gb_app.cpp $A/gb_core.cpp $A/gb_apu.c $A/gb_files.cpp $P/src/game_genie.cpp $H/host_cmm2.c"
new=$(find "$A" -path "$P/.git" -prune -o \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name run.sh \) -newer $O/gb_host -print 2>/dev/null | head -1)
if [ ! -f $O/gb_host ] || [ -n "$new" ]; then
  rm -f $O/*.o $O/gb_host; for f in $S; do
    c=gcc; x="-std=gnu11"; [ "${f##*.}" = cpp ] && { c=g++; x="-std=gnu++14"; }
    m=; [ "$(basename $f)" = gb_app.cpp ] && m='-Dmain=app_main'
    $c $F $x $m -c $f -o $O/$(basename $f).o & done; wait
  [ $(ls $O/*.o | wc -l) = $(echo $S | wc -w) ] || exit 1
  g++ ${SAN:-} -o $O/gb_host $O/*.o || exit 1
fi
[ $# -ge 2 ] && exec $O/gb_host "$@"
