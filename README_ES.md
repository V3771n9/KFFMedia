# KFFMedia para Kung Fu Flash 2
Descargá el ZIP para microSD desde Releases y extraelo en la raíz. Guardá tu firmware anterior y KFFSYS/MEDIA.CFG. En el cartucho elegí el UPD, confirmá y esperá a que termine. La versión probada en el C128 NTSC corresponde a POC9F1 y el archivo conserva el nombre POC9F.

Para un juego Games/Orbit.d64, poné Orbit.txt, Orbitscrs.vdc y Orbitscrs.kla en Games/KFFMedia. En VDC los cursores superiores recorren páginas e imágenes. F2 activa el arte VIC-II. Para convertir tus imágenes ejecutá `py -m pip install -r requirements.txt` y después `py herramientas/media_finder.py`. En itch.io podés leer la URL del juego. Para Lemon64 guardá la página web completa en el navegador y abrí el HTML junto a su carpeta de imágenes.

Para el jukebox colocá los SID convertidos en /KFFMedia/Menu_preview/ y el reproductor en /KFFSYS/SID8B.BIN. En F5 → VDC & Media Settings elegí Music → menu theme y la duración. Auto usa los cuadros del preview o un archivo .sid.len en segundos para una pista nativa; si falta, usa 180 segundos. Guardá las preferencias con Save media settings for startup.

[Formatos y controles](docs/MEDIA.md) · [Herramientas](docs/TOOLS.md) · [Compilación](docs/BUILD.md)
