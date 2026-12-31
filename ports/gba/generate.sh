#!/bin/sh
# Recompiles each ROM of build/roms to C++ (build/gba/<id>/gen). The output is derived from the ROMs: never published.
cd "$(dirname "$0")/../.." || exit 1
gen() {
  nice -n 15 python3 -I ext/gbarecomp/tools/generate_game.py --rom build/roms/$1.gba --config ports/gba/games/$1.toml \
    --config build/gba/$1/seeds.toml --producer "$PWD/build/gbarecomp-host/gba_recompile" --out "$PWD/build/gba/$1/gen" > build/gba/$1/gen.log 2>&1
}
for id in ${*:-ax-metabee ax-rokusho navi-kabuto-en navi-kabuto-es navi-kuwagata-en navi-kuwagata-es}; do
  mkdir -p build/gba/$id; [ -f build/gba/$id/seeds.toml ] || : > build/gba/$id/seeds.toml
  for pass in 1 2 3; do
    gen $id || { echo "$id FAILED"; tail -5 build/gba/$id/gen.log; break; }
    r=$(python3 -I ports/gba/seeds.py build/roms/$id.gba ports/gba/games/$id.toml build/gba/$id/gen build/gba/$id/seeds.toml) || break
    echo "$id pass $pass: $r"
    case $r in "0 new"*) break;; esac
  done
done
