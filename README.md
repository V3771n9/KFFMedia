# KFFMedia

KFFMedia adds artwork, game notes and a SID jukebox to the Kung Fu Flash 2 browser. Highlight a game to show its companion files on a Commodore 128 VDC monitor, or use the VIC-II screen to browse Koala pictures and text. The menu theme can keep playing as you change folders.

## KFFMedia running on real hardware

KFFMedia running on a real Commodore 128 NTSC with Kung Fu Flash 2, using the VDC 80-column display for multimedia previews.

![KFFMedia on Commodore 128](KFFMedia_C128.jpg)



https://github.com/user-attachments/assets/56b1fd05-72c7-4ac5-806f-cf8d5d5e2e22

**v0.9.0-beta** packages the MD128 2.08 firmware with the POC9F1 launcher fix. The maintainer tested this build on a real NTSC Commodore 128 with a Kung Fu Flash 2. The update filename retains the POC9F label.

## Install on an existing Kung Fu Flash 2

1. Download **KFFMedia-v0.9.0-beta-SD.zip** from this repository’s Releases page. Keep a copy of your working firmware and, if present, your card’s `KFFSYS/MEDIA.CFG`.
2. Extract the kit to the microSD root. The update file belongs next to the `KFFSYS` folder. The supplied `KFFSYS/SID8B.BIN` is the menu player.
3. On the cartridge, select `KungFuFlash_v2.08_MD128_VIC_POC9F.upd`, confirm the upgrade and let writing finish before resetting or switching off. For board-level recovery, see the upstream [firmware instructions](firmware/README.md).
4. Open **F5 → VDC & Media Settings**. Enable VDC Media for the C128 display. Choose **Music → menu theme** to hear a global track or **per game** for game-specific tracks. Choose **Save media settings for startup** to keep the settings.

## Try one game

For a game at `Games/Orbit.d64`, save a short plain-text description as `Games/KFFMedia/Orbit.txt`. Convert a screenshot to `Games/KFFMedia/Orbitscrs.vdc` and `Games/KFFMedia/Orbitscrs.kla`. Highlight **Orbit.d64** in the cartridge browser. On a C128, press the upper Down cursor through the last text page to reach the VDC image. Press **F2** to switch the VIC-II display between browser and artwork.

To try the jukebox, put two compatible converted SIDs in `/KFFMedia/Menu_preview/` at the **root** of the card. Select **Jukebox duration → 60 s** and browse across folders. The next track follows in FAT directory order. Games with their own saved music choice can override the theme.

| Read next | What it covers |
|---|---|
| [Media, naming and controls](docs/MEDIA.md) | Companion formats, per-game preferences, VDC pages, VIC-II gallery, jukebox and timing |
| [Prepare a collection on a PC](docs/TOOLS.md) | Media Finder, saved Lemon64 HTML, itch.io URLs, VDC, Koala and SID conversion, bulk organization |
| [Build and verify](docs/BUILD.md) | Compiler versions, clean build, update layout, checksum and host tests |
| [Guía rápida en castellano](README_ES.md) | Instalación, conversión y prueba del jukebox |
| [Credits](CREDITS.md) | Firmware lineage and component notices |

KFFMedia is an independent modification of Kung Fu Flash 2. See the [license](LICENSE).
