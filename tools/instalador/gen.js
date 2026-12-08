// Clipatron by DarthPoti - imagenes del instalador (mismo diseno que Censortron)
// Uso: node gen.js  -> ../../installer/{instalador-bienvenida,instalador-cabecera}.bmp + clipatron.ico
const { chromium } = require('playwright');
const fs = require('fs'), path = require('path'), { execFileSync } = require('child_process');
const svg = fs.readFileSync(path.join(__dirname, '../../assets/clipatron-icono.svg'), 'utf8');
const font = "'DejaVu Sans Condensed','DejaVu Sans',sans-serif";
const welcome = `<body style="margin:0;width:164px;height:314px;background:#11161d;position:relative;overflow:hidden;font-family:${font}">
<div style="position:absolute;left:30px;top:50px;width:104px;height:104px">${svg}</div>
<div style="position:absolute;top:200px;width:100%;text-align:center;color:#e6ebf0;font-weight:bold;font-size:20px;letter-spacing:2px">CLIPATRON</div>
<div style="position:absolute;top:234px;width:100%;text-align:center;color:#7d8896;font-size:8px;letter-spacing:3px">BY DARTHPOTI</div>
<div style="position:absolute;bottom:0;left:0;width:82px;height:8px;background:#e0505e"></div>
<div style="position:absolute;bottom:0;left:82px;width:82px;height:8px;background:#9147ff"></div></body>`;
const header = `<body style="margin:0;width:150px;height:57px;background:#fff;position:relative;overflow:hidden;font-family:${font}">
<div style="position:absolute;left:8px;top:13px;width:31px;height:31px">${svg}</div>
<div style="position:absolute;left:45px;top:16px;color:#11161d;font-weight:bold;font-size:14px;letter-spacing:1px">CLIPATRON</div>
<div style="position:absolute;left:46px;top:35px;color:#7d8896;font-size:5.5px;letter-spacing:0.6px;white-space:nowrap">// OBS PLUGIN · BY DARTHPOTI</div></body>`;
(async () => {
  const b = await chromium.launch();
  const out = path.join(__dirname, '../../installer');
  for (const [name, html, w, h] of [['instalador-bienvenida', welcome, 164, 314], ['instalador-cabecera', header, 150, 57]]) {
    const p = await b.newPage({ viewport: { width: w, height: h }, deviceScaleFactor: 1 });
    await p.setContent('<!DOCTYPE html><meta charset="utf-8">' + html);
    await p.screenshot({ path: `/tmp/${name}.png` });
    await p.close();
  }
  const p = await b.newPage({ viewport: { width: 256, height: 256 }, deviceScaleFactor: 1 });
  await p.setContent(`<body style="margin:0;background:transparent"><div style="width:256px;height:256px">${svg}</div></body>`);
  await p.screenshot({ path: '/tmp/icono-256.png', omitBackground: true });
  await b.close();
  execFileSync('python3', ['-I', '-c', `
from PIL import Image
for n in ('instalador-bienvenida','instalador-cabecera'):
    Image.open('/tmp/'+n+'.png').convert('RGB').save('${out}/'+n+'.bmp')
Image.open('/tmp/icono-256.png').save('${out}/clipatron.ico', sizes=[(16,16),(32,32),(48,48),(64,64),(128,128),(256,256)])
`]);
})();
