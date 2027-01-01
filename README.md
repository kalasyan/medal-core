<div align="center">

<img src="docs/icon.png" alt="Medal Core" width="128">

# Medal Core

Native versions of three Game Boy Advance games in one Android app, in English and Spanish

[![Available on Recompa](https://recompa.app/badge-en.svg)](https://recompa.app/port/medal-core/)

[Español](README.es.md)

</div>

**There are no games here.** You need your own copy of each one. The app checks your ROM and keeps a copy inside itself.
This is an unofficial fan project. It isn't affiliated with, or endorsed by, the owners of the games, and it is free: it may not be sold.

## What it plays

- **Medabots** (Metabee and Rokusho): with the content of its Expanded version, widescreen, text at the screen's resolution and an optional 3D map.
- **Medarot Navi** (Kabuto and Kuwagata): the Japanese game, with its fan translation applied to your own ROM.
- **Medabots AX** (Metabee and Rokusho).

All three have save slots, go on where you left them, run faster if you want and work with a controller or on the screen. On devices with
two screens you choose which one shows the game.

## Installing

You need Android 9 or newer on a 64-bit ARM device.

1. Download the APK from the [latest release](https://github.com/kalasyan/medal-core/releases/latest) and install it.
2. Open it, tap **Add ROM** and pick your file, `.gba` or `.zip`. You can pick several at once.
3. Choose a game and tap **Play**.

## ROMs it accepts

**Medabots.** One is enough, and it decides the language:

| ROM | SHA-1 | Plays in |
| :--- | :--- | :--- |
| Rokusho (Spain) | `90fe7f2927c592aabc9b33d0df00d92046c5cb92` | Spanish |
| Metabee (Spain) | `fee2d1db994e1a13fc2bc9943198136192412185` | Spanish |
| Rokusho (USA) | `c4572428ea97b302f699a3b4eba2a1f0e87c1c9c` | English |
| Metabee (USA) | `ca185b65ab50ef89a10c8db00d9cd76626b81610` | English |
| Rokusho (Europe) | `fc44b80f3e71effc33d8e05a74888cb885c32eb0` | English |
| Rokusho (Europe), other dump | `7840df2e2dc61de1490725c1b44d4e90131c7d18` | English |
| Metabee (Europe) | `74b72bfff8bdd668069d73263d73419f23781646` | English |
| Metabee (Europe), other dump | `cd3d674e88f40a0707b150c4293588a659001d29` | English |

Either version, Metabee or Rokusho, gives the same game: at the start of a new game you choose which version to play. If you add a Spanish one and a USA or Europe one,
you can change the language in the settings.

**Medarot Navi** (the original Japanese ROM, not patched):

| ROM | SHA-1 |
| :--- | :--- |
| Kabuto (Japan) | `3135545e02fa5557dda0976165cf5c7f3c0b6f8e` |
| Kuwagata (Japan) | `de8de6734f0f990832988ea133fa05241946800e` |

**Medabots AX**:

| ROM | SHA-1 |
| :--- | :--- |
| Metabee (Europe) | `130c908d24ba3e422fd8db84e683bacc87235e78` |
| Rokusho (Europe) | `35e35139e4d8d91ca52983097f3ce8fe090e3598` |

## Box art

The cards show our own drawings. To see other pictures, put them in `Android/data/com.kalasyan.medabotspack/files/covers/` on the device, as `.webp`, `.png`
or `.jpg`, with these names: `medabots-rokusho`, `medabots-metabee`, `navi-kabuto`, `navi-kuwagata`, `ax-metabee`, `ax-rokusho`.

## Building

See [`docs/BUILDING.md`](docs/BUILDING.md).

## Credits

- [Meda2ReCore](https://github.com/jvsdm/Meda2ReCore), by jvsdm and the rommer-gba contributors: the port of Medabots that this one brings to Android. Its patches are in the APK unchanged. MIT.
- [mdr-navi-i18n](https://github.com/caribbeansc/mdr-navi-i18n), by caribbeansc: the English and Spanish translations of Medarot Navi, unchanged. CC BY-SA 4.0.
- [GBARecomp](https://github.com/RetroPortingToolKit/gbarecomp), by Matthew Stanley: it turns the code of Medarot Navi and Medabots AX into native code and runs it. PolyForm Noncommercial 1.0.0.
- [wabt](https://github.com/WebAssembly/wabt) and [Oxanium](https://github.com/sevmeyer/oxanium).

They haven't made or endorsed this app, so please report its problems here and not to them.

The GameCube game of the series has its own app: [Medal Infinity](https://github.com/kalasyan/medal-infinity).

## License

**Noncommercial use only.** What was written for this project is under the [PolyForm Noncommercial License 1.0.0](LICENSE). The parts of others keep their own licenses, in
[`licenses/`](licenses) and inside the app.

There is no ROM, game art, sound or text in this repository. The app has the games' programs translated to native code, but it doesn't work without your ROMs.
The games and their names belong to their owners.
