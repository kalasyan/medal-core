#!/bin/sh
# build.sh [pack]: the APK from the game libraries already in build/android/<abi>
set -e
cd "$(dirname "$0")"; P=${1:-medabots}
B=build/android; mkdir -p $B/jni $B/assets/$P/modules/medabots $B/licenses/licenses
a=arm64-v8a; mkdir -p $B/jni/$a; cp -u $B/$a/*.so $B/jni/$a/ # what phones, tablets and handhelds are
cp -r ext/kit/kit/patches ext/kit/kit/packs $B/assets/$P/modules/medabots/
M=$B/assets/$P/modules; mkdir -p $M/navi $M/ax
for v in kabuto kuwagata; do for l in en es; do cp ext/dl/medarot-navi-$v-$l.ips $M/navi/navi-$v-$l.ips; done; done
for l in en es; do cp ports/gba/games/boot/ax-$l.keys $M/ax/boot-$l.keys; done
rm -rf $B/assets/$P/pack/covers # box art is the player's: a folder of the app on the device (README)
cp ports/medabots/es.map ports/medabots/one.map $B/assets/$P/modules/medabots/
rm -rf $B/licenses/licenses; mkdir -p $B/licenses/licenses; cp LICENSE $B/licenses/licenses/medabots-pack.txt
cp licenses/* $B/licenses/licenses/
export ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk}
nice ~/.gradle/wrapper/dists/gradle-8.14.3-bin/*/gradle-8.14.3/bin/gradle -q -p android assembleRelease -Ppack=$P
ls -la android/app/build/outputs/apk/release/*.apk
