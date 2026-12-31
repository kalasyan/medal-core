#!/bin/sh
# android.sh ABI ID...: build/android/<abi>/libgame_<id>.so
set -e
cd "$(dirname "$0")/../.."; ABI=$1; shift
NDK=${NDK:-$HOME/Android/Sdk/ndk/28.2.13676358}; B=build/gba/$ABI; mkdir -p $B build/android/$ABI
nice cmake -S ports/gba -B $B -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_static \
  -DGAMES="ax-metabee;ax-rokusho;navi-kabuto-en;navi-kabuto-es;navi-kuwagata-en;navi-kuwagata-es" > $B.log 2>&1 || { tail -20 $B.log; exit 1; }
for i in "$@"; do
  nice -n 15 cmake --build $B -j ${J:-5} --target game_$i > $B-$i.log 2>&1 || { tail -30 $B-$i.log; exit 1; }
  cp $B/libgame_$i.so build/android/$ABI/; ls -la build/android/$ABI/libgame_$i.so
done
