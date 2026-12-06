#!/usr/bin/env bash
# Censortron by DarthPoti - compila el plugin para Linux x86_64
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Requiere: gcc, libobs-dev (cabeceras y libobs), libcurl-dev
# Uso: VOSK_DIR=/ruta/con/libvosk.so [MODEL_DIR=...] [VERSION=1.0.0] scripts/build-linux.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${VOSK_DIR:?Indica VOSK_DIR (carpeta con libvosk.so)}"
VERSION=${VERSION:-1.0.0}
OBS_INC=${OBS_INC:-/usr/include/obs}
OUT="$ROOT/build/linux"
NAME="Censortron-$VERSION-linux-x86_64"
PKG="$OUT/$NAME"
rm -rf "$OUT"; mkdir -p "$PKG/censortron/bin/64bit" "$PKG/censortron/data"

mkdir -p "$OUT/obj"
QTDEF=""; QTLIBS=""
if pkg-config --exists Qt6Widgets; then
  # ventana de la guia (Qt6, el mismo que usa OBS en Linux)
  g++ -fPIC -O2 -std=c++17 -Wall -DQT_NO_DEBUG $(pkg-config --cflags Qt6Widgets) \
    -c "$ROOT/src/guide-qt.cpp" -o "$OUT/obj/guide-qt.o"
  QTLIBS="$(pkg-config --libs Qt6Widgets)"
else
  echo "AVISO: sin Qt6 (qt6-base-dev); la guia usara las ventanas del sistema"
  QTDEF="-DCT_NO_QT"
fi
for f in "$ROOT"/src/*.c; do
  gcc -fPIC -O2 -std=gnu11 -Wall -Wno-unused-parameter $QTDEF \
    -DCENSORTRON_VERSION="\"$VERSION\"" -DCENSORTRON_UPDATER_POSIX \
    -I"$OBS_INC" -I"$ROOT/include" -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
g++ -shared "$OUT"/obj/*.o -o "$PKG/censortron/bin/64bit/censortron.so" \
  -L"$VOSK_DIR" -l:libvosk.so -lobs -lobs-frontend-api $QTLIBS -lcurl -lm -lpthread \
  -Wl,-rpath,'$ORIGIN'
cp "$VOSK_DIR/libvosk.so" "$PKG/censortron/bin/64bit/"
cp -r "$ROOT/data/." "$PKG/censortron/data/"
if [ -n "${MODEL_DIR:-}" ] && [ -d "$MODEL_DIR" ]; then
  cp -r "$MODEL_DIR" "$PKG/censortron/data/modelo-es"
  "$ROOT/scripts/ajustar-modelo.sh" "$PKG/censortron/data/modelo-es"
else
  echo "AVISO: sin modelo de voz; ver GUIA-INSTALACION.md"
fi
cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/GUIA-INSTALACION.md" "$ROOT/TERCEROS.md" "$PKG/"
cat > "$PKG/instalar.sh" <<'SH'
#!/usr/bin/env bash
# Censortron by DarthPoti - instala el plugin para tu usuario
set -e
DEST="${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/censortron"
cp -r "$(dirname "$0")/censortron" "$DEST/"
echo "Censortron instalado en $DEST/censortron. Abre OBS y añade el filtro."
SH
chmod +x "$PKG/instalar.sh"
(cd "$OUT" && tar czf "$NAME.tar.gz" "$NAME")
echo "Listo: $OUT/$NAME.tar.gz"
