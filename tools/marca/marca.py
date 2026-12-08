#!/usr/bin/env python3
# Clipatron by DarthPoti - imagenes de marca (cabecera de GitHub e icono)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# Uso: python3 marca.py && node render.js  -> assets/
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'guia'))
from gen import ICON, CSS, RED, PURPLE, LIGHT, BG
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
OUT = os.path.join(ROOT, 'assets')
os.makedirs(OUT, exist_ok=True)
social = f'''<!DOCTYPE html><html><head><meta charset="utf-8"><style>{CSS}
#s{{position:relative;width:1280px;height:640px;overflow:hidden;font-family:'DejaVu Sans',sans-serif;color:{LIGHT};
background:radial-gradient(ellipse at 85% 0%,#3a2560 0%,transparent 60%),radial-gradient(ellipse at 0% 100%,#3a1a24 0%,transparent 55%),{BG}}}
.g{{position:absolute;inset:0;background-image:linear-gradient(#ffffff08 1px,transparent 1px),linear-gradient(90deg,#ffffff08 1px,transparent 1px);background-size:32px 32px}}
</style></head><body style="width:1280px;height:640px"><div id="s"><div class="g"></div>
<div style="position:absolute;left:150px;top:150px;width:240px;height:240px">{ICON}</div>
<div style="position:absolute;left:430px;top:170px">
 <div style="font-weight:bold;font-size:112px;letter-spacing:10px;line-height:1">CLIPATRON</div>
 <div style="font-size:34px;letter-spacing:8px;color:#aab4c0;margin-top:14px">BY DARTHPOTI</div>
 <div style="font-size:30px;margin-top:40px">Clips automáticos para OBS · PC y Twitch</div>
</div>
<div style="position:absolute;bottom:60px;width:100%;text-align:center;font-size:24px;color:#aab4c0">Gratis · Código abierto · Windows · macOS · Linux</div>
</div></body></html>'''
icon = f'<!DOCTYPE html><html><body style="margin:0;background:transparent"><div id="s" style="width:256px;height:256px">{ICON}</div></body></html>'
HERE = os.path.dirname(os.path.abspath(__file__))
for name, h in (('social.html', social), ('icono.html', icon)):
    with open(os.path.join(HERE, name), 'w', encoding='utf-8') as f:
        f.write(h)
with open(os.path.join(OUT, 'clipatron-icono.svg'), 'w') as f:
    f.write(ICON)
