// The webapp in Chrome on an Android phone, over its own Bluetooth: a setting,
// an output, and a firmware sent while commands run; then the install.
//   node android_check.js <ble name> <firmware.ota> config|send|install [shot.png]
// `config` SAVEs a changed unit and puts it back: start with nothing unsaved.
// `send` leaves the firmware staged; `install` REPLACES the board's firmware.
const phone = require('./webapp_android.js'), { openAndroid } = phone;
const [name, file, what, shot] = process.argv.slice(2);
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };
(async () => {
  const b = await openAndroid(name, { files: { 'firmware.ota': file } }), T = Date.now();
  const sec = () => ((Date.now() - T) / 1000).toFixed(0) + ' s';
  const val = (sel, v) => b.run(`(() => { const e = document.querySelector(${JSON.stringify(sel)}); e.value = ${JSON.stringify(v)}; e.dispatchEvent(new Event('change', { bubbles: true })); })()`);
  const idle = async () => { await new Promise(r => setTimeout(r, 300)); await b.wait('!outUi.busy && !cmdPending && !cmdQueue.length && !document.getElementById("btnSettingsSave").disabled', 30000); };
  const cfg = () => b.run('JSON.stringify([originalConfig.system, originalConfig.inputs, originalConfig.rules, originalConfig.actions])');
  const before = await cfg();
  if (await b.run('hasUnsaved()')) throw new Error('the board has unsaved changes; save or revert them first');
  if (what === 'config') {
    ok('the page fits the screen', await b.run('document.documentElement.scrollWidth <= innerWidth'));
    const was = await b.run('document.getElementById("setSPEED").value'), other = was === 'KPH' ? 'MPH' : 'KPH';
    await val('#setSPEED', other); await b.click('#btnSettingsSave'); await idle();
    ok('setting saved', await cfg() !== before && await b.run(`document.getElementById("setSPEED").value === "${other}" && !hasUnsaved()`));
    await val('#setSPEED', was); await b.click('#btnSettingsSave'); await idle();
    ok('and put back', await cfg() === before);
    await b.click('#btnOutputAdd'); await val('#outFormat', 'PREOBD'); await val('#outInterval', '500'); await b.click('#btnOutputCreate'); await idle();
    const id = await b.run('originalConfig.system.outputs.find(o => o.format === "PREOBD")?.id ?? -1');
    ok('output added and running', id >= 0 && await b.run(`outUi.running.get(${id})`), await b.run('outUi.error'));
    if (shot) await b.shot(shot);
    const r = await b.run(`(async () => {   // a write that fails must not leave the page waiting for a reply
      const real = txChar; txChar = { writeValueWithoutResponse: () => Promise.reject(new Error('x')), writeValue: () => Promise.reject(new Error('x')) };
      const first = sendQueued('VERSION').then(() => 'answered', e => e.message), next = sendQueued('VERSION');
      const got = await first; txChar = real; return [got, /Firmware:/.test(await next)];
    })()`);
    ok('a command that cannot be sent fails, and the next one works', /could not be sent/.test(r[0]) && r[1], r);
    if (id >= 0) { await b.click(`button[data-out=del][data-id="${id}"]`); await idle(); }
    await b.click('#btnRevert'); await new Promise(r => setTimeout(r, 1500)); await idle();
    ok('output removed, everything as it was', await cfg() === before && !await b.run('hasUnsaved()'));
  } else if (what === 'send') {
    if (await b.run('!!upd.info.staged')) { await b.click('#btnUpdDiscard'); await b.wait('upd.info && !upd.info.staged && !cmdPending', 10000); }
    await b.run(`(async () => { const d = new DataTransfer(); d.items.add(new File([await (await fetch('firmware.ota')).arrayBuffer()], 'firmware.ota'));
      const f = document.getElementById('updFile'); f.files = d.files; f.dispatchEvent(new Event('change')); })()`);
    await b.run(`window.__n = { sent: 0, good: 0, bad: [] }; window.__t = setInterval(async () => { if (window.__n.sent > window.__n.good + window.__n.bad.length) return;
      window.__n.sent++; try { const r = await sendQueued('VERSION', { quiet: true }); if (/Firmware: [\\s\\S]*Active Inputs/.test(r)) window.__n.good++; else window.__n.bad.push(r); } catch (e) { window.__n.bad.push(e.message); } }, 400), 0`);
    await b.click('#btnUpdSend');
    let last = -10, held = false;
    while (await b.run('!!upd.job') && Date.now() - T < 200000) {
      if (!held && await b.run('/earlier transfer/.test(upd.text)')) { held = true; console.log(`     ${sec()}: waiting for an earlier transfer`); }
      const p = await b.run('upd.pct'); if (p !== null && p >= last + 20) { last = p; console.log(`     ${sec()}: ${await b.run('upd.text')}`); }
      await new Promise(r => setTimeout(r, 300));
    }
    await b.run('clearInterval(window.__t)'); await b.wait('upd.info && !cmdPending && !cmdQueue.length', 10000)
      .catch(async () => ok('commands still answered afterwards', false, await b.run('({ n: { sent: __n.sent, good: __n.good, bad: __n.bad.slice(0, 2) }, waitingFor: inflight, queued: cmdQueue.length, partialReply: rxBuffer.slice(-300), log: output.innerText.slice(-300) })')));
    const n = await b.run('window.__n');
    ok('firmware sent and ready', await b.run('upd.info?.state === "BACKUP_READY"'), await b.run('[upd.error, upd.text, upd.info]'));
    ok(`every command during it was answered (${n.good} of ${n.sent})`, n.sent > 5 && n.good === n.sent, n.bad.slice(0, 2));
    if (shot) await b.shot(shot);
  } else {
    const want = await b.run('updName(upd.info.staged)');
    await b.click('#btnUpdInstall');
    let last = '';
    while (Date.now() - T < 200000) {
      const t = await b.run('upd.text'); if (t !== last) { last = t; if (t) console.log(`     ${sec()}: ${t}`); }
      if (!await b.run('!!upd.job')) break;
      await new Promise(r => setTimeout(r, 300));
    }
    ok('updated', await b.run('upd.done') === `Updated to ${want}.`, await b.run('[upd.error, upd.info]'));
    ok('the configuration is the same', await cfg() === before);
    if (shot) { await b.run('document.getElementById("updatePanel").scrollIntoView()'); await b.shot(shot); }
  }
  ok('no page errors', !b.errors.length, b.errors);
  await b.close();
  console.log(fails + ' failure(s)');
  process.exit(fails ? 1 : 0);
})().catch(async e => { console.error(e.message); await phone.closeOpen?.(); process.exit(2); });
