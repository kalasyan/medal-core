<div align="center">

<img src="docs/icon.png" alt="Medal Core" width="128">

# Medal Core

Versiones nativas de tres juegos de Game Boy Advance en una sola app de Android, en español e inglés

[![Disponible en Recompa](https://recompa.app/badge.svg)](https://recompa.app/port/medal-core/)

[English](README.md)

</div>

**Aquí no hay ningún juego.** Necesitas tu propia copia de cada uno. La app comprueba tu ROM y guarda una copia dentro de ella.
Es un proyecto de aficionados, no oficial. No tiene relación con los dueños de los juegos ni su respaldo, y es gratis: no se puede vender.

## A qué se juega

- **Medabots** (Metabee y Rokusho): con el contenido de su versión Expanded, pantalla ancha, texto a la resolución de la pantalla y mapa en 3D opcional.
- **Medarot Navi** (Kabuto y Kuwagata): el juego japonés, con su traducción de aficionados aplicada a tu propia ROM.
- **Medabots AX** (Metabee y Rokusho).

Los tres tienen ranuras de guardado, siguen donde los dejas, se pueden acelerar y se juegan con mando o en la pantalla. En los aparatos con
dos pantallas eliges en cuál se ve el juego.

## Instalación

Necesitas Android 9 o posterior en un aparato ARM de 64 bits.

1. Descarga la APK de la [última release](https://github.com/kalasyan/medal-core/releases/latest) e instálala.
2. Ábrela, toca **Añadir ROM** y elige tu archivo, `.gba` o `.zip`. Puedes elegir varios a la vez.
3. Elige un juego y toca **Jugar**.

## ROMs que admite

**Medabots.** Basta con una, y ella decide el idioma:

| ROM | SHA-1 | Se juega en |
| :--- | :--- | :--- |
| Rokusho (Spain) | `90fe7f2927c592aabc9b33d0df00d92046c5cb92` | Español |
| Metabee (Spain) | `fee2d1db994e1a13fc2bc9943198136192412185` | Español |
| Rokusho (USA) | `c4572428ea97b302f699a3b4eba2a1f0e87c1c9c` | Inglés |
| Metabee (USA) | `ca185b65ab50ef89a10c8db00d9cd76626b81610` | Inglés |
| Rokusho (Europe) | `fc44b80f3e71effc33d8e05a74888cb885c32eb0` | Inglés |
| Rokusho (Europe), otra copia | `7840df2e2dc61de1490725c1b44d4e90131c7d18` | Inglés |
| Metabee (Europe) | `74b72bfff8bdd668069d73263d73419f23781646` | Inglés |
| Metabee (Europe), otra copia | `cd3d674e88f40a0707b150c4293588a659001d29` | Inglés |

Da igual que sea Metabee o Rokusho: el juego es el mismo y al empezar una partida nueva eliges qué versión jugar. Si añades una española y una de EE. UU. o de Europa,
puedes cambiar de idioma en los ajustes.

**Medarot Navi** (la ROM japonesa original, sin parchear):

| ROM | SHA-1 |
| :--- | :--- |
| Kabuto (Japan) | `3135545e02fa5557dda0976165cf5c7f3c0b6f8e` |
| Kuwagata (Japan) | `de8de6734f0f990832988ea133fa05241946800e` |

**Medabots AX**:

| ROM | SHA-1 |
| :--- | :--- |
| Metabee (Europe) | `130c908d24ba3e422fd8db84e683bacc87235e78` |
| Rokusho (Europe) | `35e35139e4d8d91ca52983097f3ce8fe090e3598` |

## Carátulas

Las tarjetas llevan dibujos nuestros. Para ver otras imágenes, ponlas en `Android/data/com.kalasyan.medabotspack/files/covers/`, en el aparato, como `.webp`,
`.png` o `.jpg` y con estos nombres: `medabots-rokusho`, `medabots-metabee`, `navi-kabuto`, `navi-kuwagata`, `ax-metabee`, `ax-rokusho`.

## Compilación

Está en [`docs/BUILDING.md`](docs/BUILDING.md) (en inglés).

## Créditos

- [Meda2ReCore](https://github.com/jvsdm/Meda2ReCore), de jvsdm y los colaboradores de rommer-gba: el port de Medabots que este lleva a Android. Sus parches van en la APK sin cambios. MIT.
- [mdr-navi-i18n](https://github.com/caribbeansc/mdr-navi-i18n), de caribbeansc: las traducciones de Medarot Navi al inglés y al español, sin cambios. CC BY-SA 4.0.
- [GBARecomp](https://github.com/RetroPortingToolKit/gbarecomp), de Matthew Stanley: convierte el código de Medarot Navi y Medabots AX en código nativo y lo ejecuta. PolyForm Noncommercial 1.0.0.
- [wabt](https://github.com/WebAssembly/wabt) y [Oxanium](https://github.com/sevmeyer/oxanium).

Ellos no han hecho ni respaldan esta app: cuenta aquí sus problemas, no a ellos.

El juego de GameCube de la serie tiene su propia app: [Medal Infinity](https://github.com/kalasyan/medal-infinity).

## Licencia

**Solo para uso no comercial.** Lo escrito para este proyecto está bajo la [PolyForm Noncommercial License 1.0.0](LICENSE). Las partes de otros conservan sus licencias, en
[`licenses/`](licenses) y dentro de la app.

En este repositorio no hay ROMs ni gráficos, sonido o texto de los juegos. La app lleva los programas de los juegos traducidos a código nativo, pero no funciona sin tus ROMs.
Los juegos y sus nombres son de sus dueños.
