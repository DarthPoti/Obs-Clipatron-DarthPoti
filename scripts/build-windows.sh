#!/usr/bin/env bash
# Clipatron by DarthPoti - compila el plugin para Windows x64 con MinGW-w64
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Uso: OBS_LIBOBS=/ruta/obs-studio/libobs VOSK_DIR=/ruta/con/libvosk.dll \
#      [MODEL_DIR=/ruta/vosk-model-small-es-0.42] scripts/build-windows.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${OBS_LIBOBS:?Indica OBS_LIBOBS (carpeta libobs del codigo de OBS)}"
: "${VOSK_DIR:?Indica VOSK_DIR (carpeta con libvosk.dll y sus DLL)}"
: "${OBS_FRONTEND:=$OBS_LIBOBS/../UI/obs-frontend-api}"
CC=${CC:-x86_64-w64-mingw32-gcc}
DLLTOOL=${DLLTOOL:-x86_64-w64-mingw32-dlltool}
VERSION=${VERSION:-1.0.0-beta.1}
OUT="$ROOT/build/windows"
OBJ="$OUT/obj"
rm -rf "$OUT"; mkdir -p "$OBJ" "$OUT/shim"

# obsconfig.h minimo (en OBS lo genera CMake)
cat > "$OUT/shim/obsconfig.h" <<'H'
#pragma once
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
H

CFLAGS="-O2 -std=gnu11 -Wall -Wno-unused-parameter -Wno-missing-braces -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 \
 -DCLIPATRON_VERSION=\"$VERSION\" -I$OUT/shim -I$OBS_LIBOBS -I$OBS_FRONTEND -I$ROOT/include"
for f in "$ROOT"/src/*.c; do
  $CC $CFLAGS -c "$f" -o "$OBJ/$(basename "${f%.c}").o"
done

LDFLAGS="-shared -static-libgcc -Wl,--enable-stdcall-fixup"
LIBS="$VOSK_DIR/libvosk.dll -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic -lwinhttp -lwinmm -lbcrypt -lshell32 -lole32 -luser32 -lws2_32 -lm"

# 1) enlazar sin libobs para saber que funciones vienen de obs.dll
set +e
$CC $LDFLAGS -o "$OUT/tmp.dll" "$OBJ"/*.o $LIBS 2> "$OUT/undef.log"
set -e
grep -o "undefined reference to \`[^']*'" "$OUT/undef.log" | sed "s/undefined reference to \`//; s/'$//" | sort -u > "$OUT/undef.txt"
{ echo "LIBRARY obs.dll"; echo "EXPORTS"; grep -v '^obs_frontend_' "$OUT/undef.txt"; } > "$OUT/obs.def"
{ echo "LIBRARY obs-frontend-api.dll"; echo "EXPORTS"; grep '^obs_frontend_' "$OUT/undef.txt" || true; } > "$OUT/obs-frontend-api.def"
# Seguridad: si se cuela una funcion del sistema (p. ej. de Winsock) como si
# fuera de OBS, Windows no puede cargar el plugin. Mejor fallar aqui.
if grep -E '^(__imp_|__WSA|WSA|os_fopen$)' "$OUT/obs.def"; then
  echo "ERROR: funciones del sistema tomadas como de obs.dll (falta una -l en LIBS)" >&2
  exit 1
fi
echo "Funciones de libobs usadas: $(($(wc -l < "$OUT/obs.def") - 2)); de la interfaz: $(($(wc -l < "$OUT/obs-frontend-api.def") - 2))"
$DLLTOOL -d "$OUT/obs.def" -l "$OUT/libobs.dll.a" -D obs.dll
$DLLTOOL -d "$OUT/obs-frontend-api.def" -l "$OUT/libobs-frontend-api.dll.a" -D obs-frontend-api.dll

# 2) enlace final
$CC $LDFLAGS -o "$OUT/clipatron.dll" "$OBJ"/*.o "$OUT/libobs.dll.a" "$OUT/libobs-frontend-api.dll.a" $LIBS
rm -f "$OUT/tmp.dll"

# 3) paquete con la estructura de la carpeta de OBS
PKG="$OUT/Clipatron-$VERSION-windows-x64"
mkdir -p "$PKG/obs-plugins/64bit" "$PKG/data/obs-plugins/clipatron"
cp "$OUT/clipatron.dll" "$PKG/obs-plugins/64bit/"
cp "$VOSK_DIR"/libvosk.dll "$VOSK_DIR"/libgcc_s_seh-1.dll "$VOSK_DIR"/libstdc++-6.dll \
   "$VOSK_DIR"/libwinpthread-1.dll "$PKG/obs-plugins/64bit/"
cp -r "$ROOT/data/." "$PKG/data/obs-plugins/clipatron/"
# ventana de la guia (compilada aparte con MSVC: build-guia-windows.cmd)
if [ -n "${GUIA_DLL:-}" ] && [ -f "$GUIA_DLL" ]; then
  cp "$GUIA_DLL" "$PKG/data/obs-plugins/clipatron/clipatron-guia.dll"
else
  echo "AVISO: sin clipatron-guia.dll; la guia usara las ventanas del sistema"
fi
if [ -n "${MODEL_DIR:-}" ] && [ -d "$MODEL_DIR" ]; then
  cp -r "$MODEL_DIR" "$PKG/data/obs-plugins/clipatron/modelo-es"
  "$ROOT/scripts/ajustar-modelo.sh" "$PKG/data/obs-plugins/clipatron/modelo-es"
else
  echo "AVISO: sin modelo de voz; el usuario debe descargarlo (ver GUIA-INSTALACION.md)"
fi
cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/GUIA-INSTALACION.md" "$ROOT/TERCEROS.md" "$PKG/" 2>/dev/null || true
(cd "$OUT" && rm -f "$(basename "$PKG").zip" && zip -qr "$(basename "$PKG").zip" "$(basename "$PKG")")
echo "Listo: $PKG.zip"

# 4) instalador (si hay NSIS)
if command -v makensis >/dev/null; then
  VIVER="$(echo "$VERSION" | sed "s/[^0-9.].*//")"
  makensis -V2 -DVERSION="$VERSION" -DVIVERSION="${VIVER:-0.0.0}" -DPKG="$PKG" \
    -DOUTFILE="$OUT/Clipatron-$VERSION-windows-x64-instalador.exe" \
    "$ROOT/installer/clipatron.nsi"
  (cd "$OUT" && sha256sum "Clipatron-$VERSION-windows-x64-instalador.exe" "$(basename "$PKG").zip" > SHA256SUMS.txt)
  echo "Instalador: $OUT/Clipatron-$VERSION-windows-x64-instalador.exe"
fi
