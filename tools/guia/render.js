// Clipatron by DarthPoti - renderiza las imagenes de la guia (1120x520)
const { chromium } = require('playwright');
const fs = require('fs'), path = require('path');
(async () => {
  const dir = __dirname, out = process.argv[2] || path.join(dir, 'out');
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 560, height: 260 }, deviceScaleFactor: 2 });
  for (const f of fs.readdirSync(dir).filter(f => f.endsWith('.html'))) {
    const [lang, ...rest] = f.replace('.html', '').split('-');
    await p.goto('file://' + path.join(dir, f));
    await p.waitForTimeout(150);
    fs.mkdirSync(path.join(out, lang), { recursive: true });
    await p.locator('#stage').screenshot({ path: path.join(out, lang, rest.join('-') + '.png') });
  }
  await b.close();
})();
