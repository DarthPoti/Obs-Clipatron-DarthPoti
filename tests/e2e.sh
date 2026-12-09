#!/usr/bin/env bash
# Clipatron by DarthPoti - prueba completa con libobs real (Linux)
# Genera voces sinteticas con espeak-ng y comprueba que el filtro detecta la
# palabra de activacion, los gritos y los picos de chat, y que no salta sin
# motivo. Requiere: espeak-ng, sox, python3, xvfb-run, libobs-dev.
# Uso: tests/e2e.sh carpeta/del/paquete/clipatron
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
P="$(cd "$1" && pwd)"
W="$(mktemp -d)"
gcc -O1 -o "$W/harness" "$ROOT/tests/obs_harness.c" "$ROOT/src/wav.c" -I/usr/include/obs -lobs -lm -lpthread || exit 1

voz() { espeak-ng -v es -s "${3:-140}" -a "${4:-100}" -w "$W/$1.raw.wav" "$2" && sox "$W/$1.raw.wav" -r 22050 "$W/$1.wav"; }
# frases separadas por 1 s de silencio
frases() { out=$1; shift; files=(); i=0; sox -n -r 22050 -c 1 "$W/sil.wav" trim 0 1
  for f in "$@"; do voz "$out.$i" "$f"; files+=("$W/$out.$i.wav" "$W/sil.wav"); i=$((i+1)); done
  sox "${files[@]}" "$W/$out.wav"; }

frases clip "qué jugada más buena" "clip" "venga seguimos"
frases bingo "bueno chicos vamos allá" "bingo" "sigamos con la partida"
frases marca "bueno chicos vamos allá" "marca eso" "sigamos con la partida"
frases eso "eso no lo marca nadie" "la jugada de antes"
# dos veces «bingo» con 5 s entre medias (la segunda llega mientras la primera
# espera la reaccion): deben salir dos clips
frases dos "bueno chicos vamos allá" "bingo" "venga que seguimos jugando un rato más" "bingo" "y ahora a por otra"
frases nada "he hecho clic en el botón de la tienda" "hoy vamos a jugar un rato con vosotros"
# la voz sintetica dice «clip» tan parecido a «clic» que el modelo duda
# segun como caiga el audio: la palabra dentro de una frase se prueba con
# «bingo», y «clip» suelta con la precision permisiva (PRECISION=2)
voz frase "vaya jugada más increíble, bingo, menuda locura de partida" 125
voz normal "hola a todos y bienvenidos al directo de hoy, vamos a jugar un rato, a ver qué tal sale la partida" 190 10
voz grito "aaaah no puede ser" 170 200
sox "$W/normal.wav" "$W/grito.wav" "$W/conGrito.wav"
sox -n -r 22050 -c 1 "$W/silencio.wav" trim 0 2

fallos=0
caso() { # nombre, wav, palabra, esperadas, [variables...]
  local n=$1 wav=$2 pal=$3 esp=$4; shift 4
  echo "== $n"
  if env "$@" timeout 150 xvfb-run -a "$W/harness" "$P/bin/64bit/clipatron.so" "$P/data" "$P/data/modelo-es" \
       "$W/$wav.wav" "$esp" "$pal" > "$W/$n.log" 2>&1; then
    grep -E "esperadas|chat de Twitch" "$W/$n.log"; echo "OK"
  else
    cat "$W/$n.log"; echo "FALLO: $n"; fallos=$((fallos+1))
  fi
}
caso "palabra clip" clip clip 1 VOZ=0 PRECISION=2
caso "palabra bingo" bingo bingo 1
caso "palabra dentro de una frase" frase bingo 1
caso "frase de varias palabras" marca "clip, marca eso, menuda jugada" 1
caso "frase a medias no salta" eso "clip, marca eso, menuda jugada" 0
caso "dos palabras seguidas, dos clips" dos bingo 2 REACCION=10 SEGUNDOS=30
caso "clic no es clip" nada clip 0 VOZ=0
caso "grito" conGrito clip 0 VOZ=1
caso "hablar normal no salta" normal clip 0 VOZ=0
python3 "$ROOT/tests/irc_falso.py" 16667 & sleep 1
caso "pico de chat" silencio clip 0 SEGUNDOS=90 PICOS=1 CANAL=prueba CLIPATRON_IRC=127.0.0.1:16667
if [ -n "${CANAL_REAL:-}" ]; then
  caso "conexion real al chat de Twitch" silencio clip 0 SEGUNDOS=15 CANAL="$CANAL_REAL"
fi
rm -rf "$W"
echo "casos fallidos: $fallos"
exit $fallos
