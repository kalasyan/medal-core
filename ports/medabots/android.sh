#!/bin/sh
# android.sh ABI...: build/android/<abi>/libgame_medabots.so
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd); OUT=$ROOT/build/meda2/out
NDK=${NDK:-$HOME/Android/Sdk/ndk/28.2.13676358}; T=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
for ABI in ${@:-arm64-v8a x86_64}; do
  case $ABI in arm64-v8a) A=aarch64;; x86_64) A=x86_64;; esac
  O=$ROOT/build/meda2/$ABI; L=$ROOT/build/android/$ABI; mkdir -p "$O" "$L"
  F="-fPIC -O2 -w -DWASM_RT_SKIP_SIGNAL_RECOVERY=1 -DWASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION=1 -DWASM_RT_USE_MMAP=1 -I$OUT -I$ROOT/build/wasmrt -I$ROOT/native"
  mkdir -p "$ROOT/build/wasmrt"; cp /usr/include/wasm-rt.h "$ROOT/build/wasmrt/"
  export F O T A OUT
  cd "$OUT"
  ls meda*.c | nice -n 15 xargs -P5 -I{} sh -c '[ $O/{}.o -nt {} ] || $T/${A}-linux-android26-clang $F -c {} -o $O/{}.o'
  $T/${A}-linux-android26-clang -c rodata.S -o "$O/rodata.o"
  nice $T/${A}-linux-android26-clang++ -std=c++17 $F -shared -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,-s \
    "$ROOT"/native/gfx.cpp "$ROOT"/native/android.cpp "$ROOT"/ports/medabots/host/*.cpp "$O"/*.o -o "$L/libgame_medabots.so" -lEGL -lGLESv2 -lz -laaudio -landroid -llog
  ls -la "$L/libgame_medabots.so"
done
