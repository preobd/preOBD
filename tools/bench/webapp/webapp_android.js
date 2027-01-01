// Opens webapp/index.html in Chrome on an Android phone (USB debugging on,
// screen unlocked) over real Web Bluetooth, in a tab of its own: other tabs are
// never attached to. The page reaches the phone through `adb reverse`.
//
//   const { openAndroid } = require('./webapp_android.js');
//   const b = await openAndroid('preOBD-10B4', { files: { 'firmware.ota': path } });
//   b.run(js), b.wait(js, ms), b.click(sel), b.shot(png), b.dialogs, b.close()
const http = require('http'), fs = require('fs'), path = require('path');
const { execFileSync } = require('child_process');
const ADB = process.env.ADB || path.join(process.env.HOME, 'Library/Android/sdk/platform-tools/adb');
const adb = (...a) => execFileSync(ADB, a).toString();
const sleep = ms => new Promise(r => setTimeout(r, ms));

exports.openAndroid = async (name, { files = {} } = {}) => {
  const root = path.resolve(__dirname, '../../../webapp');
  const server = http.createServer((q, r) => {
    const n = path.basename(q.url.split('?')[0]) || 'index.html', f = files[n] || path.join(root, n);
    if (!fs.existsSync(f) || n === 'sw.js') { r.writeHead(404); return r.end(); }
    r.writeHead(200, { 'Content-Type': n.endsWith('.html') ? 'text/html' : 'application/octet-stream', 'Cache-Control': 'no-store' });
    r.end(fs.readFileSync(f));
  }).listen(0, '127.0.0.1');
  await new Promise(r => server.once('listening', r));
  const port = server.address().port;
  adb('reverse', `tcp:${port}`, `tcp:${port}`);
  const url = `http://localhost:${port}/`;
  adb('shell', 'am', 'start', '-a', 'android.intent.action.VIEW', '-d', url, 'com.android.chrome');   // in front, or Bluetooth is refused
  const dt = +adb('forward', 'tcp:0', 'localabstract:chrome_devtools_remote').trim();
  let tab;
  for (let i = 0; !tab && i < 40; i++) {
    await sleep(250);
    const tabs = await fetch(`http://127.0.0.1:${dt}/json/list`).then(r => r.json()).catch(() => []);   // Chrome may still be starting
    tab = tabs.find(t => t.url.startsWith(url));
  }
  if (!tab) throw new Error('the tab did not open: is the phone unlocked?');
  const ws = new WebSocket(tab.webSocketDebuggerUrl.replace(/ws:\/\/[^/]*/, `ws://127.0.0.1:${dt}`));
  await new Promise((res, rej) => { ws.onopen = res; ws.onerror = () => rej(new Error('DevTools refused')); });
  const b = { dialogs: [], errors: [], prompts: [], answer: true, chosen: null };
  let id = 0; const waiting = new Map();
  const cdp = (method, params = {}) => new Promise((res, rej) => { waiting.set(++id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
  b.cdp = cdp;
  ws.onmessage = m => {
    const d = JSON.parse(m.data), p = d.params;
    if (d.id) { const w = waiting.get(d.id); waiting.delete(d.id); return d.error ? w.rej(new Error(d.error.message)) : w.res(d.result); }
    if (d.method === 'Page.javascriptDialogOpening') { b.dialogs.push(p.message); cdp('Page.handleJavaScriptDialog', { accept: b.answer }); }
    if (d.method === 'Runtime.exceptionThrown') b.errors.push(p.exceptionDetails.exception?.description || p.exceptionDetails.text);
    if (d.method === 'DeviceAccess.deviceRequestPrompted') {
      b.prompts.push(p.devices.map(x => x.name));
      const dev = p.devices.find(x => name instanceof RegExp ? name.test(x.name) : x.name.includes(name));
      if (dev && b.chosen !== p.id) { b.chosen = p.id; cdp('DeviceAccess.selectPrompt', { id: p.id, deviceId: dev.id }).catch(e => b.errors.push('select: ' + e.message)); }
    }
  };
  b.run = async js => {
    const r = await cdp('Runtime.evaluate', { expression: js, awaitPromise: true, returnByValue: true, userGesture: true });
    if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description || r.exceptionDetails.text);
    return r.result.value;
  };
  b.wait = async (js, ms = 20000) => { for (const end = Date.now() + ms; ;) { if (await b.run(js)) return; if (Date.now() > end) throw new Error('timed out: ' + js); await sleep(100); } };
  b.click = sel => b.run(`document.querySelector(${JSON.stringify(sel)}).click()`);
  b.shot = async f => fs.writeFileSync(f, Buffer.from((await cdp('Page.captureScreenshot', { format: 'png' })).data, 'base64'));
  // A tab left open keeps the phone connected, so close it on a kill too
  let closed = false;
  b.close = async () => {
    if (closed) return;
    closed = true;
    await b.run('disconnect()').catch(() => {});
    await sleep(500);
    await fetch(`http://127.0.0.1:${dt}/json/close/${tab.id}`).catch(() => {});
    ws.close(); adb('forward', '--remove', `tcp:${dt}`); adb('reverse', '--remove', `tcp:${port}`); server.close();
  };
  exports.closeOpen = b.close;
  for (const sig of ['SIGTERM', 'SIGINT']) process.once(sig, () => b.close().finally(() => process.exit(2)));
  try {
    await cdp('Page.enable'); await cdp('Runtime.enable');
    await cdp('DeviceAccess.enable').catch(e => b.errors.push('DeviceAccess: ' + e.message));
    await b.wait('document.readyState === "complete" && typeof connect === "function"');
    await b.run('navigator.wakeLock.request("screen").then(l => { window.__lock = l; }, () => {})');
    b.connect = async () => {
      await b.run('connect(), 0');
      await b.wait('originalConfig && !cmdPending && !cmdQueue.length', 60000);
    };
    await b.connect();
  } catch (e) {
    const log = await b.run('output.innerText').catch(() => '');
    await b.close(); throw new Error([e.message, log, JSON.stringify(b.prompts), JSON.stringify(b.errors)].join('\n'));
  }
  return b;
};
