// Opens webapp/index.html in Chrome over the real Web Bluetooth link and
// presses Connect itself: the device chooser is answered through Chrome's
// DevTools protocol. This is the whole path a user has (Chrome, macOS, the
// nRF52840, the board), so it needs a window and a board advertising as `name`.
//
//   const { openBle } = require('./webapp_ble.js');
//   const b = await openBle('preOBD-10B4');   // b.page, b.sent, b.dialogs
//   (a RegExp for an exact name: /^preOBD$/ is the ESP32-S3, not preOBD-10B4)
const { chromium } = require('playwright-core');
const http = require('http');
const fs = require('fs');
const path = require('path');

exports.openBle = async (name, { viewport = { width: 1100, height: 1000 } } = {}) => {
  const root = path.resolve(__dirname, '../../../webapp');
  const server = http.createServer((q, r) => {   // Web Bluetooth needs a secure origin: localhost is one
    const f = path.join(root, path.basename(q.url.split('?')[0]) || 'index.html');
    if (!fs.existsSync(f) || q.url.startsWith('/sw.js')) { r.writeHead(404); return r.end(); }
    r.writeHead(200, { 'Content-Type': f.endsWith('.html') ? 'text/html' : 'application/octet-stream' });
    r.end(fs.readFileSync(f));
  }).listen(0, '127.0.0.1');
  await new Promise(r => server.once('listening', r));
  const browser = await chromium.launch({ channel: 'chrome', headless: false });
  const page = await browser.newPage({ viewport });
  const b = { page, sent: [], dialogs: [], errors: [], answer: true };
  page.on('pageerror', e => b.errors.push(String(e)));
  page.on('dialog', d => { b.dialogs.push(d.message()); return b.answer ? d.accept() : d.dismiss(); });
  await page.exposeFunction('__sent', c => { b.sent.push(c); });
  await page.goto(`http://localhost:${server.address().port}/`);
  await page.evaluate(() => { const o = appendCmd; appendCmd = t => { __sent(t); o(t); }; });

  const cdp = await page.context().newCDPSession(page);
  await cdp.send('DeviceAccess.enable');
  let chosen = false;
  cdp.on('DeviceAccess.deviceRequestPrompted', async e => {   // sent again as devices turn up
    const d = e.devices.find(x => name instanceof RegExp ? name.test(x.name) : x.name.includes(name));
    if (!d || chosen) return;
    chosen = true;
    await cdp.send('DeviceAccess.selectPrompt', { id: e.id, deviceId: d.id });
  });
  b.connect = async () => {
    chosen = false;
    await page.click('#btnConnect');
    await page.waitForFunction(() => originalConfig && !cmdPending && !cmdQueue.length, null, { timeout: 40000 });
  };
  b.close = async () => { await page.evaluate(() => disconnect()).catch(() => {}); await browser.close(); server.close(); };
  try { await b.connect(); }
  catch (e) { b.log = await page.evaluate(() => output.innerText); await b.close(); throw new Error(e.message.split('\n')[0] + '\n' + b.log); }
  return b;
};
