// Opens webapp/index.html in Chrome with its BLE characteristics piped to a
// real board over USB, so the page's own command queue runs against real
// firmware. It does not test Bluetooth: MTU, the nRF52840 and a second client
// need a phone or a laptop with the real link.
//
//   npm i playwright-core                  (anywhere; point NODE_PATH at it)
//   const { open } = require('./webapp_usb.js');
//   const b = await open('/dev/cu.usbmodemXXXX');   // b.page, b.sent, b.dialogs
//
// Status frames are made up here: mode and uptime follow the board, and the
// unsaved flag is whatever setUnsaved() was last given. status:false connects
// without the characteristic, as an HM-10 does.
const { chromium } = require('playwright-core');
const { spawn } = require('child_process');
const path = require('path');

exports.open = async (port, { status = true, viewport = { width: 1100, height: 1400 } } = {}) => {
  const pipe = spawn('python3', [path.join(__dirname, 'serial_pipe.py'), port]);
  const browser = await chromium.launch({ channel: 'chrome' });
  const page = await browser.newPage({ viewport });
  const b = { page, sent: [], dialogs: [], errors: [], answer: true, restarts: 0 };
  let mode = 'RUN', since = Date.now(), unsaved = 0, line = '', up;
  const isUp = new Promise(r => { up = r; });
  page.on('pageerror', e => b.errors.push(String(e)));
  page.on('dialog', d => { b.dialogs.push(d.message()); return b.answer ? d.accept() : d.dismiss(); });

  await page.exposeFunction('__write', b64 => {
    pipe.stdin.write(b64 + '\n');
    line += Buffer.from(b64, 'base64').toString();
    for (let i; (i = line.indexOf('\n')) !== -1; line = line.slice(i + 1)) {
      const cmd = line.slice(0, i).trim();
      b.sent.push(cmd);
      if (cmd === 'CONFIG' || cmd === 'RUN') mode = cmd;
    }
  });
  await page.exposeFunction('__status', () => {
    const f = Buffer.alloc(40);
    f.writeUInt32LE(0x704F4244, 0);
    f[4] = 2; f[5] = mode === 'CONFIG' ? 0 : 1;
    f.writeUInt32LE(Math.floor((Date.now() - since) / 1000) + (b.restarts ? 0 : 1000), 8);
    f.write('bench', 16);
    f[32] = 1; f[33] = unsaved ? 4 : 0;
    return f.toString('base64');
  });
  let buf = '';
  pipe.stdout.on('data', d => {
    buf += d;
    for (let i; (i = buf.indexOf('\n')) !== -1; buf = buf.slice(i + 1)) {
      const l = buf.slice(0, i);
      if (l === 'UP') { up(); since = Date.now(); }
      else if (l === 'DOWN') { b.restarts++; mode = 'RUN'; since = Date.now(); }
      else page.evaluate(x => window.__rx && window.__rx(x), l).catch(() => {});
    }
  });
  await isUp;
  await page.goto('file://' + path.resolve(__dirname, '../../../webapp/index.html'));
  await page.evaluate(withStatus => {
    const enc = v => btoa(String.fromCharCode(...new Uint8Array(v.buffer || v, v.byteOffset || 0, v.byteLength)));
    const view = x => { const a = Uint8Array.from(atob(x), c => c.charCodeAt(0)); return new DataView(a.buffer); };
    window.__rx = x => onRxData({ target: { value: view(x) } });
    txChar = { writeValueWithoutResponse: v => __write(enc(v)) };
    device = { name: 'bench', gatt: { connected: true, disconnect() {} } };
    if (withStatus) {
      statusChar = { readValue: async () => view(await __status()) };
      framedMode = true;
    }
    setConnected(true);
    window.__tick = async () => applySystemStatus(view(await __status()));
  }, status);
  // Status frames flow only while the board is up, as on the real link
  const timer = status && setInterval(() => {
    if (!b.restarts || Date.now() - since > 1500) page.evaluate(() => window.__tick()).catch(() => {});
  }, 500);
  await page.evaluate(() => fetchInitialState());
  b.setUnsaved = v => { unsaved = v; };
  b.close = async () => { clearInterval(timer); await browser.close(); pipe.kill(); };
  return b;
};
