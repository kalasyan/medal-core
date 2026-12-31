#!/bin/sh
# ext.sh: brings what the pack is built from into ext/, from its authors' own pages, each file checked by its SHA-256.
set -e
cd "$(dirname "$0")"; mkdir -p ext/dl; cd ext
get() { # URL SHA256
  f=dl/${1##*/}; [ -f "$f" ] || curl -fL -o "$f" "$1"
  echo "$2  $f" | sha256sum -c -
}
repo() { # DIR URL COMMIT
  [ -d "$1" ] || { git clone "$2" "$1"; git -C "$1" checkout -q "$3"; }
}
N=https://github.com/caribbeansc/mdr-navi-i18n/releases/download/v2026.10.03-822db99
get $N/medarot-navi-kabuto-en.ips 3c37a396ea5d4d0e6c62dfa6c7b5a32c47b85cf46145b06a309fd548a27cd865
get $N/medarot-navi-kabuto-es.ips 62fa67997d1538c5543cc6cd7872be8e6d351b87bb497d7c079be14603c9ca1c
get $N/medarot-navi-kuwagata-en.ips 05a17e188a5f0356343b5da018101186690c9568ed1a32f469a4ece5161c4978
get $N/medarot-navi-kuwagata-es.ips 10e34f752c1bed2a777df2fbb6fdf45d159abaad818e85601e6589b540f15f0e
get https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-35/wasi-sdk-35.0-x86_64-linux.tar.gz 92848e3c1e3ba924d88489232ab916af7e7ff143ae9dd5f0e437ee0ba4e88d72
[ -d wasi ] || { tar xf dl/wasi-sdk-35.0-x86_64-linux.tar.gz; mv wasi-sdk-35.0-x86_64-linux wasi; }
repo Meda2ReCore https://github.com/jvsdm/Meda2ReCore d7a0e46c3c1a4eae5008493da517db8347f7762a
# The pack's own APK is made with the kit of 1.1-beta-3 (SHA-256 77b6ea62a1ec0e8dc73fa1db27067db2357dd36e1bff46d6a26093bde5da6ffc),
# which its author has since replaced by this one. The save states of one are not for the other; the saves are.
get https://github.com/jvsdm/Meda2ReCore/releases/download/v1.1-beta-2/meda2recore-source-kit-1.1-beta-2.zip 7b0ef730abce4a9c8ce11cd3b6c75c5ba76022b26611aa91813fb894ae013412
[ -d kit ] || { mkdir kit; unzip -q dl/meda2recore-source-kit-1.1-beta-2.zip -d kit; }
repo gbarecomp https://github.com/RetroPortingToolKit/gbarecomp d637d9897f52bfefa9525e0d200229de6e3ee63f
git -C gbarecomp submodule update --init --recursive
git -C gbarecomp apply --check ../../ports/gba/gbarecomp.patch 2>/dev/null && git -C gbarecomp apply ../../ports/gba/gbarecomp.patch
true
