# Media on the card

## Match a game to its files

Use the exact game filename stem. The browser can search alongside the game, in the adjacent KFFMedia folder, or both. In both-locations mode a local duplicate has priority. A separate folder under the SD root holds the global jukebox.

```text
/KFFSYS/SID8B.BIN
/KFFMedia/Menu_preview/First_preview.sid
/KFFMedia/Menu_preview/Second_preview.sid
/Games/Orbit.d64
/Games/KFFMedia/Orbit.txt
/Games/KFFMedia/Orbit_box.vdc
/Games/KFFMedia/Orbitscrs_02.vdc
/Games/KFFMedia/Orbit_lscr.kla
/Games/KFFMedia/Orbit_preview.sid
```

The VDC list accepts the base name and the categories art, box, lscr, scrs, map, logo and walk. A category may follow the stem directly or after an underscore. Add _01 through _99 for additional files. The VDC browser keeps up to 64 visual entries per selection. F5 controls search locations, preview delay, format priority and preferred image category.

| File | Display and encoding |
|---|---|
| .vdc | C128 VDC. KVD1 is a 640×200 monochrome bitmap. KVD2 supports 320×200 in modes 4, 5 and 6, with an 8×8, 8×4 or 8×2 color cell, and 640×176 in mode 7 with an 8×8 cell. Each cell selects two RGBI colors. |
| .kla, .koa, .vic | VIC-II Koala multicolor image. All three extensions use the same 10,003-byte layout with a two-byte load address of $6000. Convert image data to Koala before naming it. |
| .txt | Plain text. The VDC reader wraps at 80 columns and reads the first 32 KiB. Plain ASCII gives predictable results. TXT also opens in the VIC-II gallery. |
| .seq | Ordinary PETSCII with supported colors and cursor controls on VDC. Use a raw screen export for artwork relying on extended escape sequences. |
| .scrn | VDC 80×25 character-and-attribute screen, 4,048 bytes or 4,050 with a two-byte prefix. Export from a compatible screen editor. |
| .sid | Converted native menu PSID or validated frame preview. The menu requires its SD player and a compatible payload. Conversion steps are in [Tools](TOOLS.md). |

## Controls

| Control | Action |
|---|---|
| Upper Up / Down on C128 | Previous / next VDC page or companion. At either end of the text, navigation continues into the other files and wraps. |
| F2 | Toggle VIC-II artwork and browser. |
| Ctrl + physical cursor Right / Down | Next / previous entry in the VIC-II image and TXT gallery. Closing the viewer returns to the selected game. |
| Shift + Return → Game media | Pin the current visual or music, skip a track, mute a game, or restore its defaults. |
| Ctrl + comma / period | Previous / next music file. The upper Left / Right keys on the C128 do the same. |
| Ctrl + equals | Pause / resume. The jukebox countdown pauses too. |
| Ctrl + P | Stop music and latch mute. Ctrl + equals requests playback again. |

## Jukebox

Place converted files directly in **/KFFMedia/Menu_preview/**. Any filename ending in .sid can be used there. The legacy single-track location is **/KFFMedia/Menu_preview.sid**. Per-game audio accepts Orbit_preview.sid, numbered variants such as Orbit_preview_02.sid, and a compatible Orbit.sid.

| F5 duration | When the global track advances |
|---|---|
| Auto | A short frame preview uses its frame count. A native track reads a companion such as First_preview.sid.len containing an integer number of seconds from 1 to 1200. The default for an unknown native duration is 180 seconds. |
| 60, 120, 180 or 300 s | Advance at the selected limit. A shorter frame preview advances at its end. |
| Manual | Select the next track with the keyboard. A one-shot preview ends in silence. |

Auto uses duration metadata supplied on the card. A native SID may loop or become silent before its configured limit. The last global track wraps to the first compatible entry. Highlighting a compatible SID directly or selecting a game with a saved music preference can change playback. Automatic timing applies to global menu tracks. When returning to an older firmware, restore its saved MEDIA.CFG if it does not recognize the duration setting.
