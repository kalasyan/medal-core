#!/bin/sh
# bench.sh ID...: build/gba/lin/bench-<id>
cd "$(dirname "$0")/../.." || exit 1
nice cmake -S ports/gba -B build/gba/lin -G Ninja -DCMAKE_BUILD_TYPE=Release -DGAMES="ax-metabee;ax-rokusho;navi-kabuto-en;navi-kabuto-es;navi-kuwagata-en;navi-kuwagata-es" > build/gba/lin.log 2>&1 || { tail -20 build/gba/lin.log; exit 1; }
for i in "$@"; do set -- "$@" bench-$i; shift; done
nice -n 15 cmake --build build/gba/lin -j ${J:-5} --target "$@" 2>&1 | tail -${T:-15}
