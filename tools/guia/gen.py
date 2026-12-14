#!/usr/bin/env python3
# Clipatron by DarthPoti - imagenes de la guia (HTML -> PNG con render.js)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import os, sys, html
OUT = os.path.dirname(os.path.abspath(__file__))
BG, PANEL, PANEL2, RED, PURPLE, BLUE, LIGHT, GREY, GREEN = '#11161d', '#1a212b', '#232c38', '#e0505e', '#9147ff', '#3e8fd6', '#e6ebf0', '#7d8896', '#3fae5b'

T = {
 'es': dict(
  tag='Guarda tus mejores momentos del directo sin tocar nada',
  b1='Gratis', b2='Voz en tu PC', b3='Clips en Twitch', b4='Win · Mac · Linux',
  news='NOVEDADES', n1='Arreglado: «guardar clip ahora»', n2='Atajos bajo el nombre del micro', n3='Búscalos con «Clipatron»',
  mixer='Mezclador de audio', mic='Mic/Aux', desk='Audio del escritorio', filt='Filtros', props='Propiedades', hide='Ocultar',
  afilt='Filtros de audio', f1='Compresor', f2='Supresión de ruido', f3='Puerta de ruido',
  dest='Dónde guardar el clip', d1='En mi PC (buffer de repetición)', d2='En mi canal de Twitch', d3='En mi PC y en Twitch',
  dur='Duración del clip', buf='Buffer de repetición: 70 s',
  tw='Clips en Twitch', conn='Conectar con Twitch', act='twitch.tv/activate', code='Código', ok='Conectado a Twitch como', you='tu_canal', auth='Autorizar',
  trig='Palabra o frase de activación (trigger)', word='Palabras o frases', say='¡Clip!', saved='Clip guardado',
  chat='Chat de Twitch', voz='Voz fuerte y gritos', off='Desactivado de serie', learn='Aprende cómo hablas y salta al gritar', spikes='Picos de mensajes y risas', ex='clip, marca eso, menuda jugada', canal='Canal de Twitch', actv='Actividad normal del chat', auto='Automático', sens='Sensibilidad', media='Media', pausa='Pausa entre clips',
  done='¡LISTO!', folder='Carpeta de grabaciones', hk='Atajo: guardar clip ahora', panel='Panel de creador › Clips',
 ),
 'en': dict(
  tag='Saves your best stream moments hands-free',
  b1='Free', b2='Voice on your PC', b3='Twitch clips', b4='Win · Mac · Linux',
  news="WHAT'S NEW", n1='Fixed: «save clip now»', n2='Hotkeys under your mic name', n3='Search them with «Clipatron»',
  mixer='Audio Mixer', mic='Mic/Aux', desk='Desktop Audio', filt='Filters', props='Properties', hide='Hide',
  afilt='Audio filters', f1='Compressor', f2='Noise Suppression', f3='Noise Gate',
  dest='Where to save the clip', d1='On my PC (replay buffer)', d2='On my Twitch channel', d3='On my PC and on Twitch',
  dur='Clip length', buf='Replay buffer: 70 s',
  tw='Twitch clips', conn='Connect to Twitch', act='twitch.tv/activate', code='Code', ok='Connected to Twitch as', you='your_channel', auth='Authorize',
  trig='Trigger word or phrase', word='Words or phrases', say='Clip!', saved='Clip saved',
  chat='Twitch chat', voz='Loud voice and shouts', off='Off by default', learn='Learns how you talk, fires on shouts', spikes='Message spikes and laughter', ex='clip, marca eso, menuda jugada', canal='Twitch channel', actv='Usual chat activity', auto='Automatic', sens='Sensitivity', media='Medium', pausa='Pause between clips',
  done='ALL SET!', folder='Recordings folder', hk='Hotkey: save clip now', panel='Creator Dashboard › Clips',
 ),
}

ICON = f'''<svg viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg">
<defs><linearGradient id="g" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{RED}"/><stop offset="1" stop-color="{PURPLE}"/></linearGradient></defs>
<rect x="6" y="6" width="88" height="88" rx="20" fill="url(#g)"/>
<path d="M22 30 v-8 h12 M78 30 v-8 h-12 M22 70 v8 h12 M78 70 v8 h-12" stroke="#fff" stroke-width="6" fill="none" stroke-linecap="round"/>
<path d="M42 36 L66 50 L42 64 Z" fill="#fff"/></svg>'''

CSS = f'''
*{{box-sizing:border-box;margin:0;padding:0}}
body{{width:560px;height:260px;overflow:hidden;background:{BG};font-family:'DejaVu Sans',sans-serif;color:{LIGHT}}}
#stage{{position:relative;width:560px;height:260px;overflow:hidden;
 background:radial-gradient(ellipse at 80% 0%,#2a1d3f 0%,transparent 60%),radial-gradient(ellipse at 0% 100%,#2a1a20 0%,transparent 55%),{BG}}}
.grid{{position:absolute;inset:0;background-image:linear-gradient(#ffffff08 1px,transparent 1px),linear-gradient(90deg,#ffffff08 1px,transparent 1px);background-size:20px 20px}}
.logo{{font-weight:bold;letter-spacing:4px}}
.win{{position:absolute;background:{PANEL};border:1px solid #2e3947;border-radius:6px;box-shadow:0 10px 30px #0008}}
.wt{{height:22px;background:{PANEL2};border-radius:6px 6px 0 0;font-size:10px;color:#aab4c0;padding:5px 9px;border-bottom:1px solid #2e3947}}
.hl{{outline:2px solid {RED};outline-offset:2px;border-radius:4px;box-shadow:0 0 14px {RED}99}}
.btn{{display:inline-block;background:#2b3542;border:1px solid #3a4655;border-radius:4px;padding:4px 10px;font-size:10px;color:{LIGHT}}}
.arrow{{position:absolute;color:{RED};font-size:26px;font-weight:bold}}
.num{{position:absolute;width:20px;height:20px;border-radius:50%;background:{RED};color:#fff;font:bold 11px/20px 'DejaVu Sans';text-align:center;box-shadow:0 2px 8px #0008}}
.meter{{height:6px;border-radius:3px;background:linear-gradient(90deg,#3fae5b 0 55%,#d8b33a 55% 75%,#c9473f 75%);}}
.row{{display:flex;align-items:center;margin:8px 0;font-size:11px}}
.lab{{width:150px;text-align:right;color:#aab4c0;padding-right:12px}}
'''

def page(body):
    return f'<!DOCTYPE html><html><head><meta charset="utf-8"><style>{CSS}</style></head><body><div id="stage"><div class="grid"></div>{body}</div></body></html>'

def e(s): return html.escape(s)
def combo(v, w=190): return f'<span class="btn" style="min-width:{w}px;display:inline-flex;justify-content:space-between">{e(v)}<span>▾</span></span>'
def field(v, w=190): return f'<span class="btn" style="min-width:{w}px;background:#141a22">{e(v)}</span>'
def row(label, ctl, hl=''): return f'<div class="row"><div class="lab">{e(label)}</div><div class="{hl}">{ctl}</div></div>'
CHECK = f'<span style="display:inline-block;width:13px;height:13px;background:{BLUE};border-radius:3px;color:#fff;font-size:10px;line-height:13px;text-align:center">✓</span>'

def logo(x, y, h):
    return f'''<div style="position:absolute;left:{x}px;top:{y}px;display:flex;align-items:center;gap:14px">
<div style="width:{h}px;height:{h}px">{ICON}</div>
<div><div class="logo" style="font-size:{int(h*0.46)}px;line-height:1">CLIPATRON</div>
<div style="font-size:{int(h*0.16)}px;color:#aab4c0;letter-spacing:3px;margin-top:4px">BY DARTHPOTI</div></div></div>'''

def p1(t):
    badges = ''.join(f'<span style="border:1px solid #3a4655;background:#1a212bcc;border-radius:12px;padding:4px 10px;font-size:11px;margin:0 4px;">{e(b)}</span>' for b in (t['b1'], t['b2'], t['b3'], t['b4']))
    return page(f'''{logo(118, 46, 96)}
<div style="position:absolute;top:166px;width:100%;text-align:center;font-size:15px">{e(t['tag'])}</div>
<div style="position:absolute;top:202px;width:100%;text-align:center">{badges}</div>''')

def news(t, ver):
    items = ''.join(f'<div style="margin:9px 0;font-size:15px"><span style="color:{RED};font-weight:bold">✚</span>&nbsp; {e(x)}</div>' for x in (t['n1'], t['n2'], t['n3']))
    return page(f'''<div style="position:absolute;left:44px;top:58px;width:140px;height:140px">{ICON}</div>
<div style="position:absolute;left:214px;top:40px">
 <div style="color:{RED};font-size:14px;letter-spacing:3px;font-weight:bold">{e(t['news'])}</div>
 <div class="logo" style="font-size:{34 if len(ver) > 6 else 48}px;line-height:58px;white-space:nowrap">v{ver}</div>
 {items}
</div>''')

def p2(t):
    return page(f'''
<div class="win" style="left:22px;top:30px;width:250px;height:200px">
 <div class="wt">{e(t['mixer'])}</div>
 <div style="padding:12px 12px 0">
  <div style="display:flex;justify-content:space-between;font-size:11px"><b>{e(t['mic'])}</b><span class="hl" style="padding:0 4px">⚙</span></div>
  <div class="meter" style="margin:8px 0 14px"></div>
  <div style="display:flex;justify-content:space-between;font-size:11px;color:#aab4c0"><span>{e(t['desk'])}</span><span>⚙</span></div>
  <div class="meter" style="margin:8px 0;width:60%"></div>
 </div>
 <div class="win" style="left:150px;top:58px;width:118px;font-size:11px;padding:4px 0">
  <div style="padding:4px 10px;color:#aab4c0">{e(t['hide'])}</div>
  <div style="padding:4px 10px;background:{BLUE};color:#fff">{e(t['filt'])}</div>
  <div style="padding:4px 10px;color:#aab4c0">{e(t['props'])}</div>
 </div>
</div>
<div class="num" style="left:160px;top:44px">1</div>
<div class="arrow" style="left:282px;top:104px">➜</div>
<div class="win" style="left:318px;top:30px;width:222px;height:200px">
 <div class="wt">{e(t['afilt'])} — {e(t['mic'])}</div>
 <div style="position:absolute;left:10px;bottom:10px"><span class="btn hl" style="font-size:13px;padding:1px 9px">+</span></div>
 <div class="win" style="left:28px;top:70px;width:184px;font-size:10.5px;padding:4px 0">
  <div style="padding:4px 10px;color:#aab4c0">{e(t['f1'])}</div>
  <div style="padding:5px 10px;background:{BLUE};color:#fff;font-weight:bold">Clipatron by DarthPoti</div>
  <div style="padding:4px 10px;color:#aab4c0">{e(t['f2'])}</div>
  <div style="padding:4px 10px;color:#aab4c0">{e(t['f3'])}</div>
 </div>
</div>
<div class="num" style="left:362px;top:203px">2</div>
<div class="num" style="left:500px;top:100px">3</div>''')

def p3(t):
    opts = ''.join(f'<div style="padding:5px 10px;{"background:"+BLUE+";color:#fff;font-weight:bold" if i == 2 else "color:#aab4c0"}">{e(o)}</div>' for i, o in enumerate((t['d1'], t['d2'], t['d3'])))
    slider = f'<div style="display:flex;align-items:center;gap:8px"><div style="width:120px;height:4px;background:#3a4655;border-radius:2px;position:relative"><div style="width:45%;height:4px;background:{BLUE};border-radius:2px"></div><div style="position:absolute;left:42%;top:-5px;width:14px;height:14px;border-radius:50%;background:{LIGHT}"></div></div><span class="btn">60 s</span></div>'
    return page(f'''
<div class="win" style="left:30px;top:16px;width:500px;height:228px">
 <div class="wt">Clipatron by DarthPoti</div>
 <div style="padding:8px 14px">
  {row(t['dest'], combo(t['d3'], 220), 'hl')}
  <div style="height:86px"></div>
  {row(t['dur'], slider)}
  <div class="row"><div class="lab"></div><div style="color:{GREEN};font-size:11px">✓ {e(t['buf'])}</div></div>
 </div>
 <div class="win" style="left:176px;top:62px;width:226px;font-size:10.5px;padding:4px 0">{opts}</div>
</div>''')

def p4(t):
    return page(f'''
<div class="win" style="left:20px;top:28px;width:250px;height:204px">
 <div class="wt">{e(t['tw'])}</div>
 <div style="padding:16px 14px;text-align:center">
  <span class="btn hl" style="padding:7px 16px;font-size:12px">{e(t['conn'])}</span>
  <div style="margin-top:46px;font-size:11px;color:{GREEN}">✓ {e(t['ok'])} <b>{e(t['you'])}</b></div>
 </div>
</div>
<div class="num" style="left:52px;top:60px">1</div>
<div class="num" style="left:136px;top:176px">3</div>
<div class="arrow" style="left:282px;top:104px">➜</div>
<div class="win" style="left:320px;top:28px;width:220px;height:204px">
 <div class="wt">🌐 {e(t['act'])}</div>
 <div style="padding:14px;text-align:center">
  <div style="width:40px;height:40px;margin:0 auto;border-radius:8px;background:{PURPLE};color:#fff;font-size:22px;line-height:40px">🔒</div>
  <div style="font-size:11px;color:#aab4c0;margin-top:10px">{e(t['code'])}</div>
  <div style="font:bold 22px 'DejaVu Sans Mono';letter-spacing:4px;margin:4px 0 12px">ABCD-EFGH</div>
  <span class="btn hl" style="background:{PURPLE};border-color:{PURPLE};padding:6px 16px;font-size:12px">{e(t['auth'])}</span>
 </div>
</div>
<div class="num" style="left:504px;top:186px">2</div>''')

def p5(t):
    return page(f'''
<div class="win" style="left:20px;top:40px;width:330px;height:150px">
 <div class="wt">☑ {e(t['trig'])}</div>
 <div style="padding:22px 10px">{row(t['word'], field(t['ex'], 200), 'hl')}</div>
</div>
<div style="position:absolute;left:378px;top:34px;width:150px;height:70px;background:{LIGHT};color:{BG};border-radius:16px;font:bold 26px/70px 'DejaVu Sans';text-align:center">🎙 {e(t['say'])}</div>
<div style="position:absolute;left:420px;top:100px;width:0;height:0;border-left:12px solid transparent;border-right:12px solid transparent;border-top:16px solid {LIGHT}"></div>
<div style="position:absolute;left:370px;top:150px;width:170px;padding:10px;border:2px solid {GREEN};border-radius:8px;font-size:12px;text-align:center">✓ {e(t['saved'])}<div style="font:10px 'DejaVu Sans Mono';color:#aab4c0;margin-top:4px">Clipatron … .mkv</div></div>''')

def p6(t):
    box = f'<span class="hl" style="display:inline-block;width:13px;height:13px;border:1px solid #6b7889;border-radius:3px;background:#141a22;vertical-align:-2px"></span>'
    def grp(title, sub):
        return f'''<div style="margin:10px 0 4px;font-size:12px;font-weight:bold">{box}&nbsp; {e(title)}</div>
  <div style="margin-left:24px;font-size:10.5px;color:#aab4c0">{e(sub)} · <span style="color:{RED}">{e(t['off'])}</span></div>'''
    return page(f'''
<div class="win" style="left:30px;top:14px;width:500px;height:232px">
 <div class="wt">Clipatron by DarthPoti</div>
 <div style="padding:6px 14px">
  {grp(t['voz'], t['learn'])}
  <div style="border-top:1px solid #2e3947;margin:12px 0 4px"></div>
  {grp(t['chat'], t['spikes'])}
  <div style="margin-left:24px">{row(t['canal'], field(t['you'], 160))}</div>
  <div style="border-top:1px solid #2e3947;margin:8px 0"></div>
  {row(t['sens'], combo(t['media'], 120))}
 </div>
</div>
<div class="num" style="left:14px;top:50px">1</div>
<div class="num" style="left:14px;top:102px">2</div>''')

def p7(t):
    return page(f'''
<div style="position:absolute;top:22px;width:100%;text-align:center;font-weight:bold;font-size:30px;letter-spacing:4px;color:{GREEN}">{e(t['done'])}</div>
<div class="win" style="left:30px;top:84px;width:240px;height:120px">
 <div class="wt">📁 {e(t['folder'])}</div>
 <div style="padding:10px;font:10px 'DejaVu Sans Mono';line-height:18px;color:#cfd6de">🎞 Clipatron 21-14-03 - palabra.mkv<br>🎞 Clipatron 21-42-51 - palabra.mkv<br>📄 Clipatron-registro.csv</div>
</div>
<div class="win" style="left:290px;top:84px;width:240px;height:120px">
 <div class="wt" style="color:#d6c8ff">🟣 {e(t['panel'])}</div>
 <div style="padding:12px;display:flex;gap:10px">
  <div style="width:84px;height:50px;border-radius:4px;background:linear-gradient(135deg,{PURPLE},{RED})"></div>
  <div style="width:84px;height:50px;border-radius:4px;background:linear-gradient(135deg,{BLUE},{PURPLE})"></div>
 </div>
</div>
<div style="position:absolute;top:220px;width:100%;text-align:center;font-size:12px;color:#aab4c0">⌨ {e(t['hk'])}</div>''')

if __name__ == '__main__':
    ver = sys.argv[1] if len(sys.argv) > 1 else '1.0.1'
    for lang, t in T.items():
        pages = {'paso-1': p1(t), 'paso-2': p2(t), 'paso-3': p3(t), 'paso-4': p4(t),
                 'paso-5': p5(t), 'paso-6': p6(t), 'paso-7': p7(t), 'novedades': news(t, ver)}
        for name, h in pages.items():
            with open(os.path.join(OUT, f'{lang}-{name}.html'), 'w', encoding='utf-8') as f:
                f.write(h)
