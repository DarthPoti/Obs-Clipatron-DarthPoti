// Clipatron by DarthPoti - renderiza la cabecera y el icono (Playwright)
const { chromium } = require('playwright');
const path = require('path');
(async () => {
  const here = __dirname, out = path.join(here, '..', '..', 'assets');
  const b = await chromium.launch();
  for (const [html, png, w, h] of [['social.html', 'clipatron-social-preview-1280x640.png', 1280, 640],
                                   ['icono.html', 'clipatron-icono-256.png', 256, 256]]) {
    const p = await b.newPage({ viewport: { width: w, height: h } });
    await p.goto('file://' + path.join(here, html));
    await p.locator('#s').screenshot({ path: path.join(out, png), omitBackground: true });
  }
  await b.close();
})();
