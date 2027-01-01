# Building Medal Core

You need Linux, your own ROMs, Python 3.11 or newer, clang and CMake, Ninja, `wasm2c` (package `wabt` 1.0.36), JDK 17, Gradle 8.14, the Android SDK (platform 35)
and NDK 28.2. The generated C and C++ is made from the ROMs and is never published on its own: `roms/`, `ext/` and `build/` are ignored by git.

    sh ext.sh                                    brings the projects it is built from into ext/ (each at a fixed version)
    sh ports/medabots/build.sh                   Medabots: C -> wasm32 -> C
    sh ports/medabots/android.sh arm64-v8a       ... and its Android library
    cmake -S ext/gbarecomp -B build/gbarecomp-host -G Ninja && cmake --build build/gbarecomp-host --target gba_recompile
    sh ports/gba/generate.sh                     Medarot Navi and Medabots AX: build/roms/<id>.gba -> C++
    sh ports/gba/android.sh arm64-v8a ax-metabee ax-rokusho navi-kabuto-en navi-kabuto-es navi-kuwagata-en navi-kuwagata-es
    sh build.sh                                  the APK

`build/roms/<id>.gba` are your ROMs of Medabots AX as `ax-metabee.gba` and `ax-rokusho.gba`, and those of Medarot Navi with the translations already in them:
`python3 ports/ips.py ROM ext/dl/medarot-navi-kabuto-es.ips build/roms/navi-kabuto-es.gba`, and the same for `-en` and `kuwagata`.

The APK is signed with the key of `keystore.properties` (`storeFile`, `alias`, `password`), or with the debug key if there is none.
An APK signed with another key does not install over the published one.

## What is where

    pack/<name>/        everything of one pack: pack.json (games, texts, colours, accepted ROM SHA-1s, settings),
                        artwork, app name, icon and package id (pack.properties)
    android/            the launcher, the same for every pack (assets/settings.json: settings every game has)
    native/             pack.h: the one start interface of a port (pack_game_main) and the host it runs on:
                        gfx.cpp (OpenGL ES 2), android.cpp, linux.cpp (test bench without a window)
    ports/<module>/     how each port is built into libgame_<...>.so
    build.sh <name>     the APK, from the libraries in build/android/<abi>

The public name is `name` in `pack/medabots/pack.properties`. `lib` in pack.json may hold `{version}` and `{lang}`.
`covers` in pack.json names a box for each version (start of the ROM's name -> file). There is no box art in the repository nor in the APK: the launcher reads
`Android/data/com.kalasyan.medabotspack/files/covers/<file>` (webp, png or jpg) and shows our own pictures without it.

## Medabots (ports/medabots)

Meda2ReCore (MIT) is 32-bit C that keeps the GBA's memory at the GBA's addresses. `build.sh` compiles it to wasm32, where
those addresses are plain offsets, and wasm2c turns that into C that builds for any 64-bit machine. `bench.sh` builds the
Linux test bench, `android.sh` the Android libraries. Needs in `ext/`: Meda2ReCore, its source kit (`kit/`), wasi-sdk (`wasi/`).

`ext.sh` gets the kit of Meda2ReCore 1.1-beta-2. The APKs of 0.4.1 and 0.4.2 were made with 1.1-beta-3, which its author has since withdrawn. They differ in a
few menu texts, so a build of your own has another build id: saves made in the game work in both, slots only in the build that made them.

The kit holds the Spanish script and pictures of the Spanish cartridges. They are not in the APK: `post.py` sets them to zero in the module, and
`host/spanish.cpp` puts them back when the game starts, from the player's own Spanish ROM and `es.map` (`es_map.py` makes it: it says where each piece is).
Without that ROM the game is in English. `textRoms` in pack.json lists the ROMs that a language needs.

The Spanish ROM is enough to play. The module starts from the American one, so `host/one_rom.cpp` first lays the Spanish cartridge out like it, with `one.map`:
where each piece is, the addresses that changed and a few sprite numbers. `one_map.py` makes that file from your own ROMs, and says how it works:

    build/venv/bin/python ports/medabots/one_map.py ext/kit/kit ports/medabots/one.map ROKUSHO_USA METABEE_USA ROKUSHO_SPAIN METABEE_SPAIN

It needs numpy. Save states made with the Spanish ROM alone do not load with the others, and the other way round; the game's own saves do.

## Medarot Navi and Medabots AX (ports/gba)

gbarecomp (PolyForm Noncommercial, in `ext/gbarecomp`) turns each ROM into C++, one library for each version and language:
Navi's translations are IPS patches (mdr-navi-i18n, CC BY-SA 4.0) applied to the ROM first; AX has its languages inside.
Apply `ports/gba/gbarecomp.patch` to gbarecomp first (made on d637d98): without its CpuSet fix, Navi crashes when it saves.

    generate.sh [ID…]     C++ from build/roms/<id>.gba (up to 3 passes: seeds.py adds the code the recompiler did not find)
    bench.sh ID…          Linux test bench, build/gba/lin/bench-<id>
    android.sh ABI ID…    build/android/<abi>/libgame_<id>.so

`host/` replaces gbarecomp's window by `native/pack.h`. Leaving a game writes `suspend.state`, and the next start resumes there;
the pause menu's slots and "back to the title" are the settings `save_state`, `load_state` and `reset`. `games/boot/ax-<lang>.keys`
presses through AX's language screen on a fresh start. minSdk is 28 because the slots need zlib's `uncompress2`.

The game thread unpacks the module's files and loads its library: tens of MB, which on the UI thread is "App not responding".
Medabots has the same resume and slots (`ports/medabots/host/state.cpp`): its whole state is the module's linear memory, asked for
where a frame of `AgbMain`'s loop starts. A state only fits the module it was made with, so an update that changes the module
refuses the older ones and starts normally; the game's own saves do not depend on it. A newer save about to be overwritten by an
older state's game is kept as `slotNN.sav.before`.

## Publishing a release

Attach `recompa.json` to every release, next to the APK. [Recompa](https://recompa.app/sdk/) reads from there what the app is and the files it needs. To check it:

    pipx run check-jsonschema --schemafile https://recompa.app/schema/recompa.json recompa.json
