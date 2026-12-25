# Prepare media on a PC

Install Python 3 with Tk. From the extracted source directory, run the following on Windows. On Linux or macOS use python3 for py and ensure Tk is installed.

```powershell
py -m pip install -r requirements.txt
py herramientas/media_finder.py
```

## Turn artwork into cartridge files

Choose **Open microSD**, select the directory containing your games and click a game. The right-hand panel shows its existing companions. **Choose local image…** works with an image you already have. Select **Convert to VDC / KLA…**, choose Screenshot, Loading screen or Cover, and enable the desired outputs. The suggested destination is the game's adjacent KFFMedia folder. Existing output files are skipped.

**itch.io.** Select the game, open **itch.io…**, paste the creator’s project URL and select **Read URL**. Review the title, description, credits and available images. Ctrl-click several pictures to convert them together or choose **Save text sheet…** for the edited TXT.

**Lemon64.** Direct page requests can return HTTP 403. Open the game page in your normal browser and use **Save page as → Web page, complete**. Keep the HTML file beside its accompanying resources folder. In Media Finder choose **Lemon64… → Open saved HTML**. The program reads the saved page, extracts its game details and screenshot references, and uses locally saved images when available. Enter the original game URL if the saved HTML lacks a canonical game link. If an image was not saved and its server declines the request, choose a local image you have permission to use. Check credits and redistribution permissions before sharing any media publicly.

**Local collections and VICE.** Select **Local Libretro folder** for an existing Named_Snaps, Named_Boxarts or Named_Titles collection, or **Update C64 catalog** to search the C64 thumbnail index. Right-click a game to configure VICE, open it and watch a folder for screenshots. The finder converts new captures to KLA and VDC alongside the game.

## Batch VDC conversion

```powershell
py herramientas/convertir_lote.py Orbit.png --mode color2 --category scrs --output-dir Games/KFFMedia
py herramientas/convertir_lote.py Maps --recursive --mode wide --category map --output-dir Games/KFFMedia
py herramientas/imagen_a_vdc.py Orbit.png Orbit.vdc
```

The first command creates Orbit_scrs.vdc. Choose color8 for VIC-style screenshots, color2 for covers or photos, color4 for pixel art, wide for maps with color, or mono for fine detail. The last command creates a 640×200 two-color KVD1 file. Use the finder to produce VIC-II Koala from the same input. The VDC converter accepts PNG, JPEG, BMP and WebP. For PETSCII, use an ordinary SEQ export from your editor. For text, save a plain-text file with the game's stem.

## Prepare menu music

Use local SID files you may convert. For native playback install **sidreloc** separately. Give the converter separate input and output directories.

```powershell
py herramientas/reloc_kffmedia.py Originals Converted --sidreloc C:/Tools/sidreloc.exe --separate-clips
```

The converter scans the input tree, relocates suitable PSIDs and writes NAME_preview.sid. Native payloads must fit the $4100–$7FFF region and use supported VBI timing. The wrapper starts the file's default subtune. RSID, extra-chip and custom-IRQ material may be incompatible. When native relocation fails the converter attempts a short one-shot frame preview, normally eight seconds. With --separate-clips those land in Converted/8s. Review the summary for skipped or incompatible files. Outputs are flat, so use separate output folders for different originals with the same stem.

For just a short preview, sidreloc is optional:

```powershell
py herramientas/preparar_sid.py Original.sid Orbit_preview.sid --seconds 8
```

Copy the converted per-game file into Games/KFFMedia. For background music copy files directly into /KFFMedia/Menu_preview. Copy sd/KFFSYS/SID8B.BIN to /KFFSYS/SID8B.BIN on the card. To give a native jukebox track a known duration, put the number of seconds in a plain ASCII file next to it, for example Orbit_preview.sid.len containing 95.

## Organize an existing collection

The organizer matches converted KLA and VDC files under Screenshots, LoadingScreens and Thumbnails to game filenames. Preview the matches, review the CSV report in reports, then add --copy to copy files. Existing files with differing contents are reported as conflicts.

```powershell
py herramientas/organize.py Artwork E:/Games
py herramientas/organize.py Artwork E:/Games --copy
```

The preferred mode prioritizes A–Z CRT collections, then PRGs/Uncrunched, then an unambiguous destination. Use --mode all to prepare artwork for every matching game copy.
