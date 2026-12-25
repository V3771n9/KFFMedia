#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
version=2.08
make -C firmware version="$version" clean
[[ ${1:-build} != clean ]] || exit 0
make -C firmware version="$version"
launcher=launcher/build/KungFuLauncher_v2.08.bin
update=firmware/build/KungFuFlash_v2.08.upd
if command -v python3 >/dev/null; then python_cmd=(python3); else python_cmd=(python); fi
"${python_cmd[@]}" herramientas/verificar_8b.py "$launcher" "$update" "$launcher.map" --poc7 referencia_POC7.bin
mkdir -p salida
cp "$update" salida/KungFuFlash_v2.08_MD128_VIC_POC9F.upd
echo "Verified update in salida/"
