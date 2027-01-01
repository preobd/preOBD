// The webapp's Firmware update panel over the real link: bad files, cancel, a
// dropped connection that resumes, declining the install; then the install.
//   NODE_PATH=<dir with playwright-core> node update_check.js <ble name> <firmware.ota> send
//   NODE_PATH=... node update_check.js <ble name> <firmware.ota> install [shot.png]
//   NODE_PATH=... node update_check.js <ble name> <firmware.ota> install-drop
// `install-drop` sends and installs, dropping the link while the board is off
// and again while the new firmware is being checked.
// `send` leaves the firmware staged for `install`, which REPLACES the board's
// firmware: use a build of the env the board runs. Never SAVEs.
const fs = require('fs');
const { openBle } = require('./webapp_ble.js');
const [name, file, what, shot] = process.argv.slice(2);
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };
(async () => {
  const b = await openBle(name), p = b.page, img = fs.readFileSync(file);
  const text = () => p.locator('#updText').innerText(), notice = () => p.locator('#updNotice').innerText();
  const pick = buffer => p.setInputFiles('#updFile', { name: 'firmware.ota', mimeType: 'application/octet-stream', buffer });
  const send = async buf => { await pick(buf); await p.click('#btnUpdSend'); };
  const done = ms => p.waitForFunction(() => !upd.job && !cmdPending, null, { timeout: ms });
  const at = pct => p.waitForFunction(x => upd.pct >= x, pct, { timeout: 60000, polling: 50 });
  if (what === 'send') {
    ok('panel shows what is running', /^Running [\d.]+ \(build \d+\)\.$/.test((await text()).trim()), await text());
    const bad = Buffer.from(img); bad[5000] ^= 1;
    for (const [n, buf, re] of [['not firmware', Buffer.from('hello, this is not firmware at all'.repeat(9)), /not a firmware.ota/],
                                ['cut short', img.subarray(0, 90000), /incomplete/], ['damaged', bad, /damaged/]]) {
      await send(buf); await done(5000);
      ok(n + ' file refused', re.test(await notice()), await notice());
    }
    const other = Buffer.from(img); other[5] = 0x7e;   // another board's id: only the device can tell
    await send(other); await done(15000);
    ok('another board\'s file refused by the device', /different board/.test(await notice()), await notice());

    await send(img); await at(8); await p.click('#btnUpdCancel'); await done(10000);
    ok('cancelled, nothing left on the device', /Cancelled/.test(await notice()) && !/RECEIVING|STAGED|READY/.test(await p.evaluate(() => upd.info.state)), await p.evaluate(() => upd.info));

    const t0 = Date.now();
    await send(img); await at(35);
    const before = await p.evaluate(() => { const x = upd.pct; device.gatt.disconnect(); return x; });
    await p.waitForFunction(() => !upd.ctrl); 
    ok('says it is reconnecting', /Reconnecting/.test(await text()) && await p.isVisible('#updatePanel'), await text());
    const least = await p.evaluate(() => new Promise(res => { const i = setInterval(() => { if (upd.ctrl && /Sending/.test(upd.text)) { clearInterval(i); res(upd.pct); } }, 20); }));
    ok('carries on from where it stopped', least >= before - 3, [before, least]);
    await done(110000);
    ok('ready to install', /ready to install/.test(await text()) && await p.isVisible('#btnUpdInstall'), [await text(), await notice()]);
    console.log('     sent in', ((Date.now() - t0) / 1000).toFixed(0), 's with the drop');
    ok('the page loaded again after the drop', await p.evaluate(() => !!originalConfig && !cmdPending));
    b.answer = false; b.sent.length = 0;
    await p.click('#btnUpdInstall'); await done(10000);
    ok('declining sends no CONFIRM and returns to RUN', !b.sent.some(c => /CONFIRM/.test(c)) && b.sent.at(-1) === 'RUN', b.sent);
    ok('the question names the outage', /[Rr]elays/.test(b.dialogs.at(-1)) && /Install [\d.]+ \(build/.test(b.dialogs.at(-1)), b.dialogs.at(-1));
    console.log('     ' + b.dialogs.at(-1).replace(/\n/g, '\n     '));
  } else {
    const drops = [];
    if (what === 'install-drop') { await send(img); await done(150000); if (await notice()) console.log('     ' + await notice()); }
    ok('a staged firmware is offered after a fresh connect', await p.isVisible('#btnUpdInstall'), await text());
    if (shot) await p.locator('#updatePanel').screenshot({ path: shot });
    const cfg = () => p.evaluate(() => JSON.stringify([originalConfig.system, originalConfig.inputs, originalConfig.rules, originalConfig.actions]));
    const before = await cfg(), want = await p.evaluate(() => updName(upd.info.staged)), t0 = Date.now();
    await p.click('#btnUpdInstall');
    let last = '';
    while (await p.evaluate(() => !!upd.job)) {
      const t = await text(); if (t !== last) { last = t; console.log('     ' + ((Date.now() - t0) / 1000).toFixed(0) + ' s: ' + t); }
      if (what === 'install-drop') {
        const n = /^Installing/.test(t) && Date.now() - t0 > 6000 ? 0 : /Checking it/.test(t) ? 1 : -1;
        if (n >= 0 && !drops[n] && await p.evaluate(() => !!upd.ctrl)) {
          drops[n] = true;
          await p.evaluate(() => device.gatt.disconnect());
          console.log('     ' + ((Date.now() - t0) / 1000).toFixed(0) + ' s: link dropped');
        }
      }
      await p.waitForTimeout(200);
      if (Date.now() - t0 > 200000) break;
    }
    ok('updated', (await text()).startsWith('Updated to ' + want), [await text(), await notice()]);
    ok('confirmed', await p.evaluate(() => upd.info?.state === 'CONFIRMED' && !upd.info.staged), await p.evaluate(() => upd.info));
    if (what === 'install-drop') {
      ok('both drops happened', drops[0] && drops[1], drops);
      await p.waitForFunction(() => !cmdPending && !cmdQueue.length, null, { timeout: 20000 });
      ok('commands work again', /Firmware:/.test(await p.evaluate(() => sendQueued('VERSION'))));
    }
    ok('the configuration is the same', await cfg() === before);
    if (shot) await p.locator('#updatePanel').screenshot({ path: shot.replace('.png', '_done.png') });
  }
  ok('no page errors', !b.errors.length, b.errors);
  await b.close();
  console.log(fails + ' failure(s)');
  process.exit(fails ? 1 : 0);
})().catch(e => { console.error(String(e)); process.exit(2); });
