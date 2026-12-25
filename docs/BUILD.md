# Build and verify
Use a POSIX shell (MSYS2 on Windows), GNU Make, coreutils, Python 3, cc65 and the Arm GNU bare-metal toolchain on PATH. The tested Windows build used cc65 V2.19 (0264732), Arm GNU 14.3.1 and Make 4.4.1. If cc65 cannot find c64.lib, set CC65_LIB to its library directory.

Run `bash kff_build.sh` from the repository root. On Windows, compilar.bat starts MSYS2; set MSYS2_BASH if bash.exe is outside the default location. The script rebuilds the launcher and firmware, checks the linker map, the 16 KiB launcher, the 128 KiB update, the updater identifier, EAPI, reset and vectors against the POC7 reference. The verified update is copied to salida/. The build does not flash a cartridge.

Released UPD SHA-256: `68393a7b4117010927603d33993be916c35e25ab6893d707d3d560fe2ddbee31`. Use sha256sum or PowerShell Get-FileHash on the extracted UPD. Compiler differences can change a locally built image.

Run the host checks from the repository root with a C compiler:
```sh
cc -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections pruebas_host/test_media.c -o /tmp/test_media && /tmp/test_media
for t in test_8b test_jukebox test_vic9; do
  cc -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections "pruebas_host/$t.c" firmware/fatfs/ff.c firmware/fatfs/ffunicode.c -o "/tmp/$t" && "/tmp/$t" || exit 1
done
```
