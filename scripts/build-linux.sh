#!/usr/bin/env bash
# Clipatron by DarthPoti - compila el plugin para Linux x86_64
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Requiere: gcc, libobs-dev (cabeceras y libobs), libcurl-dev
# Uso: VOSK_DIR=/ruta/con/libvosk.so [MODEL_DIR=...] [VERSION=1.0.0] scripts/build-linux.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${VOSK_DIR:?Indica VOSK_DIR (carpeta con libvosk.so)}"
VERSION=${VERSION:-1.0.0-beta.1}
OBS_INC=${OBS_INC:-/usr/include/obs}
OUT="$ROOT/build/linux"
NAME="Clipatron-$VERSION-linux-x86_64"
PKG="$OUT/$NAME"
rm -rf "$OUT"; mkdir -p "$PKG/clipatron/bin/64bit" "$PKG/clipatron/data"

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
    -DCLIPATRON_VERSION="\"$VERSION\"" -DCLIPATRON_UPDATER_POSIX \
    -I"$OBS_INC" -I"$ROOT/include" -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
g++ -shared "$OUT"/obj/*.o -o "$PKG/clipatron/bin/64bit/clipatron.so" \
  -L"$VOSK_DIR" -l:libvosk.so -lobs -lobs-frontend-api $QTLIBS -lcurl -lm -lpthread \
  -Wl,-rpath,'$ORIGIN'
cp "$VOSK_DIR/libvosk.so" "$PKG/clipatron/bin/64bit/"
cp -r "$ROOT/data/." "$PKG/clipatron/data/"
if [ -n "${MODEL_DIR:-}" ] && [ -d "$MODEL_DIR" ]; then
  cp -r "$MODEL_DIR" "$PKG/clipatron/data/modelo-es"
  "$ROOT/scripts/ajustar-modelo.sh" "$PKG/clipatron/data/modelo-es"
else
  echo "AVISO: sin modelo de voz; ver GUIA-INSTALACION.md"
fi
cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/GUIA-INSTALACION.md" "$ROOT/TERCEROS.md" "$PKG/"
cat > "$PKG/instalar.sh" <<'SH'
#!/usr/bin/env bash
# Clipatron by DarthPoti - instala el plugin para tu usuario
set -e
DEST="${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/clipatron"
cp -r "$(dirname "$0")/clipatron" "$DEST/"
echo "Clipatron instalado en $DEST/clipatron. Abre OBS y pon el filtro en tu micrófono."
SH
chmod +x "$PKG/instalar.sh"
(cd "$OUT" && tar czf "$NAME.tar.gz" "$NAME")
echo "Listo: $OUT/$NAME.tar.gz"
