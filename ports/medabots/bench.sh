#!/bin/sh
# The Linux test bench of the Medabots module: build/meda2/bench
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd); B=$ROOT/build/meda2; O=$B/lin; mkdir -p "$O"
cd "$B/out"
D="-DWASM_RT_SKIP_SIGNAL_RECOVERY=1 -DWASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION=1 -I. -I/usr/include -I$ROOT/native"
export D O
[ "$1" = host ] || ls meda*.c | nice -n 15 xargs -P5 -I{} sh -c 'gcc -O2 -g1 -w $D -c {} -o $O/{}.o'
[ "$1" = host ] || gcc -c rodata.S -o "$O/rodata.o"
nice g++ -std=c++17 -O2 -g -w $D "$ROOT"/native/gfx.cpp "$ROOT"/native/linux.cpp "$ROOT"/ports/medabots/host/*.cpp "$O"/*.o -o "$B/bench" -rdynamic -lEGL -lGLESv2 -lz -lm
ls -la "$B/bench"
