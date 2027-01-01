// The webapp's Restart button on an ESP32-S3, whose built-in Bluetooth goes
// down with the board (behind an nRF52840 the link stays up: settings_check.js).
//   NODE_PATH=<dir with playwright-core> node esp32_restart_check.js <usb port> [backup.json]
// The page needs the console on ESP32_BT, saved. This SAVEs that and leaves it so
// (undo: CONFIG, CONSOLE TRANSPORT NONE SECONDARY, SAVE). It holds the USB port
// open throughout, since opening it resets the board.
const { openBle } = require('./webapp_ble.js');
const { spawn } = require('child_process');
const fs = require('fs'), path = require('path');
const sleep = ms => new Promise(r => setTimeout(r, ms));
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };

const pipe = spawn('python3', [path.join(__dirname, 'serial_pipe.py'), process.argv[2], '--esp32']);
let log = '', part = '';
pipe.stdout.on('data', d => {
  part += d;
  for (let i; (i = part.indexOf('\n')) !== -1; part = part.slice(i + 1)) {
    const l = part.slice(0, i);
    if (l !== 'UP' && l !== 'DOWN') log += Buffer.from(l, 'base64').toString('latin1');
  }
});
const until = async (re, from, ms) => {
  for (const t = Date.now(); Date.now() - t < ms; await sleep(50)) if (re.test(log.slice(from))) return log.slice(from);
  throw new Error('USB: no ' + re + ' in: ' + log.slice(from).slice(-400));
};
const usb = async (cmd, re = /preOBD> /, ms = 6000) => {
  const from = log.length; pipe.stdin.write(Buffer.from(cmd + '\r\n').toString('base64') + '\n');
  const r = await until(re, from, ms); await sleep(200);
  if (/ERROR:/.test(r)) throw new Error(cmd + ': ' + r);
  return log.slice(from);
};
const booted = from => until(/Starting in RUN mode/, from, 15000);
const dump = async () => { const r = await usb('SYSTEM DUMP JSON', /\n\}\s+preOBD> /, 9000); return JSON.parse(r.slice(r.indexOf('{'), r.lastIndexOf('}') + 1)); };

(async () => {
  await booted(0); await sleep(1000);
  const before = await dump();
  if (before.firmware.unsaved) throw new Error('the board has unsaved changes; save or revert them first');
  if (process.argv[3]) fs.writeFileSync(process.argv[3], JSON.stringify(before, null, 2), { flag: 'wx' });
  let b;
  try {
    await usb('CONFIG'); await usb('CONSOLE TRANSPORT ESP32_BT SECONDARY'); await usb('SAVE'); await usb('RUN');
    b = await openBle(/^preOBD$/); const p = b.page;
    ok('connected and loaded', await p.evaluate(() => mode === 'hm10' && !!originalConfig));

    b.answer = false; b.sent.length = 0;
    await p.click('#btnRestart'); await sleep(1500);
    ok('Cancel sends nothing', !b.sent.length && await p.evaluate(() => device.gatt.connected), b.sent);

    b.answer = true; const from = log.length, t = Date.now();
    await p.click('#btnRestart');
    await booted(from); console.log('     board back in', Date.now() - t, 'ms');
    await p.waitForFunction(() => !device.gatt.connected && !txChar, null, { timeout: 15000 })
      .then(() => ok('the page notices the lost link', true), () => ok('the page notices the lost link', false));
    console.log('     page disconnected after', Date.now() - t, 'ms');
    await sleep(1000);
    const said = await p.evaluate(() => output.innerText.slice(-200));
    ok('it says so, with no error', /Disconnected\./.test(said) && !/failed/i.test(said), said);

    await p.evaluate(() => { originalConfig = null; });   // connect() waits for a fresh one
    await b.connect();
    const a = await p.evaluate(() => ({ up: originalConfig.firmware.timestamp, stuck: restarting || document.getElementById('btnRestart').disabled || document.getElementById('btnSettingsSave').disabled }));
    ok('Connect works again, on a board that did restart', a.up < (Date.now() - t) / 1000 + 5, a);
    ok('the Settings panel is usable', !a.stuck, a);
    ok('no page errors', !b.errors.length, b.errors);
    ok('the board calls it a reboot', /Last reset: software reboot/.test(await usb('VERSION')), log.slice(-600));
  } catch (e) { ok('ran to the end', false, e.message); }
  finally {
    if (b) await b.close();
  }
  console.log(fails + ' failure(s)'); pipe.kill(); process.exit(fails ? 1 : 0);
})().catch(e => { console.error(String(e)); pipe.kill(); process.exit(2); });
