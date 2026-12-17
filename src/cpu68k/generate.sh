#!/bin/sh
# generate.sh OUTDIR MUSASHI_DIR CC -- the generated part of the Thumb-2
# 68000 core, for the Makefile: cpu68k_gen.S, cpu68k_table.c,
# cpu68k_fallback.h (gen68k.py) and cpu68k_offsets.h (offsets.c, compiled).
# A file in OUTDIR is replaced only if it changed, so nothing rebuilds for
# nothing. Prints "ok".
here=$(dirname "$0")
out=$1 musashi=$2 cc=$3
# (hot68k.py reads this line too)
OPTIONS="--mul 1 --idle-hook --clr-no-read --musashi-cycles"
set -e
mkdir -p "$out/new"
hot=
if [ -f "$here/hot68k.txt" ]; then hot="--hot $here/hot68k.txt"; fi
python3 "$here/gen68k.py" "$out/new" "$musashi" $OPTIONS $hot >/dev/null
"$cc" -mcpu=cortex-m7 -mthumb -mfloat-abi=hard -mfpu=fpv5-d16 -O2 -DCPU68K \
    -I"$musashi" -S -o - "$here/offsets.c" |
    sed -n 's/^.*@@OFF \([A-Z_0-9]*\) #\{0,1\}\(-\{0,1\}[0-9]*\).*$/#define OFF_\1 \2/p' \
    >"$out/new/cpu68k_offsets.h"
grep -q OFF_IDLE "$out/new/cpu68k_offsets.h"
for f in cpu68k_gen.S cpu68k_table.c cpu68k_fallback.h cpu68k_offsets.h; do
    cmp -s "$out/new/$f" "$out/$f" || cp "$out/new/$f" "$out/$f"
done
echo ok
