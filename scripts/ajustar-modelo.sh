#!/usr/bin/env bash
# Clipatron by DarthPoti - ajusta el modelo de voz para que confirme las
# palabras antes (fin de frase tras pausas mas cortas). Sin esto, el modelo
# espera hasta 1 s de silencio y las palabras llegan tarde al filtro.
# Uso: scripts/ajustar-modelo.sh carpeta/del/modelo
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
CONF="$1/conf/model.conf"
[ -f "$CONF" ] || { echo "no existe $CONF" >&2; exit 1; }
sed -i.bak -E \
  -e 's/(--endpoint\.rule2\.min-trailing-silence=).*/\10.15/' \
  -e 's/(--endpoint\.rule3\.min-trailing-silence=).*/\10.3/' \
  -e 's/(--endpoint\.rule4\.min-trailing-silence=).*/\10.6/' \
  "$CONF"
rm -f "$CONF.bak"
grep -q 'rule1.min-trailing-silence' "$CONF" || echo '--endpoint.rule1.min-trailing-silence=1.0' >> "$CONF"
echo "modelo ajustado: $CONF"
