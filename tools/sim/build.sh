#!/bin/sh
# PC harness: real src/main.c built natively (registers remapped into R[]),
# with a K2GE line renderer. Usage: tools/sim/build.sh [scen_kns.c]
#   MODE=0|1 MACH=0..2 TRACK=n (right presses) MAN=1 KONAMI=1 SHOTS=10,20 RANGE=40,46 ./sim
set -e
H=$(cd "$(dirname "$0")" && pwd); SRC="$H/../../src"; W="${SIMDIR:-/tmp/kns-sim}"
mkdir -p "$W/out" "$W/shim"; cp "$H"/shim/*.h "$W/shim/"; cp "$H"/*.c "$H"/*.inc "$H"/sheet.py "$W/"
sed -E 's/\(volatile (u8|u16|u32) \*\)(0x[0-9A-Fa-f]+)/(volatile \1 *)(R+\2)/g' "$SRC/main.c" > "$W/main.c"
cat "$H/dbg.inc" >> "$W/main.c"
cp "$SRC"/kns_data.c "$SRC"/kns_data.h "$SRC"/sound.c "$SRC"/sound.h "$SRC"/carthdr.h "$W/"
cd "$W" && gcc -O1 -g -Wall -Wno-main -Wno-unused-function -Wno-unused-variable -Ishim -I. -o sim sim.c main.c kns_data.c sound.c "${1:-scen_kns.c}" 2>&1 | grep -v "^$" | head -30
echo "built $W/sim"
