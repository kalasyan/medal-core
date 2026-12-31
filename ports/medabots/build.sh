#!/bin/sh
# Builds the Medabots game module: C -> wasm32 -> C (build/meda2/out). Nothing of a ROM is read here.
set -e; export LC_ALL=C # the order of the objects makes the addresses, and those the build id of the save states
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=$ROOT/build/meda2; W=$ROOT/ext/wasi; KIT=$ROOT/ext/kit/kit; HERE=$ROOT/ports/medabots
mkdir -p "$B/obj" "$B/out"
[ "$1" = link ] || python3 "$HERE/prepare.py" "$ROOT/ext/Meda2ReCore/source" "$KIT" "$B/tree"
[ "$1" = link ] || cp "$HERE"/wasm/*.c "$B/tree/platform/pc/"
cd "$B/tree"
BASE="--target=wasm32-wasip1 --sysroot=$W/share/wasi-sysroot -O2 -w -fno-strict-aliasing -fwrapv -D_WASI_EMULATED_SIGNAL -D_WASI_EMULATED_PROCESS_CLOCKS -I $HERE/shim"
GAME="-std=gnu89 -DPORTABLE -funsigned-char -femit-all-decls -I include -I platform/pc $(cat "$KIT/cppflags.txt")"
export BASE GAME W HERE KIT B
cat > "$B/one.sh" <<'S'
f=$1; o=$B/obj/$(echo "$f" | tr / _).o
case $f in
  platform/pc/third_party/lua/*|*stb_vorbis.c) $W/bin/clang $BASE -std=gnu99 -include $HERE/shim/lua_wasi.h -c "$f" -o "$o" ;;
  *) python3 "$HERE/cc_abs.py" "$W/bin/clang" "$KIT/arm_syms.tsv" "$f" "$o" $BASE $GAME ;;
esac || { echo "FAILED $f"; exit 1; }
S
if [ "$1" != link ]; then
rm -f "$B"/obj/*.o
find src platform/pc generated -name '*.c' | nice -n 15 xargs -P "${JOBS:-5}" -n1 sh "$B/one.sh"
fi
OWN=$("$W/bin/llvm-nm" --defined-only -g "$B"/obj/*.o 2>/dev/null | awk '$2 ~ /[DBR]/{print $3}' | LC_ALL=C sort -u > "$B/def.txt"
  awk -F'\t' '$4==1{print $1}' "$KIT/arm_syms.tsv" | LC_ALL=C sort -u | LC_ALL=C comm -12 "$B/def.txt" - | tr '\n' ' ')
grep -qF "OWN = \"${OWN% }\"" "$HERE/cc_abs.py" || { echo "cc_abs.py: OWN should be: $OWN"; exit 1; }
"$W/bin/clang" --target=wasm32-wasip1 --sysroot="$W/share/wasi-sysroot" -o "$B/out/meda.wasm" "$B"/obj/*.o -lwasi-emulated-signal -lwasi-emulated-process-clocks \
  -Wl,--global-base=268435456 -Wl,-z,stack-size=4194304 -Wl,--no-stack-first -Wl,--no-gc-sections \
  -Wl,--max-memory=1073741824 -Wl,--initial-memory=402653184 -Wl,--export-table -Wl,--export=__stack_pointer
cd "$B/out" && rm -f meda*.c meda*.h && wasm2c -n meda --num-outputs=8 meda.wasm -o meda.c && python3 "$HERE/post.py" "$B/out" "$KIT/arm_syms.tsv" "$KIT/generated/game_text_es.c"
ls -la "$B/out"
