// The webapp in Chrome on an Android phone, over its own Bluetooth: a setting,
// an output, and a firmware sent while commands run; then the install.
//   node android_check.js <ble name> <firmware.ota> config|forms|send|install [shot.png]
//   node android_check.js =preOBD - esp32 [shot.png]   (= is the exact name)
// `config` SAVEs a changed unit and puts it back: start with nothing unsaved.
// `forms` needs a first input whose alarm has an upper limit; it SAVEs only what
// is saved already, and restarts the board.
// `esp32` is the built-in Bluetooth: no status frames, and a restart drops the
// link. It needs one input, and SAVEs a changed unit and puts it back.
// `send` leaves the firmware staged; `install` REPLACES the board's firmware.
const phone = require('./webapp_android.js'), { openAndroid } = phone;
const [name, file, what, shot] = process.argv.slice(2);
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };
(async () => {
  const b = await openAndroid(name[0] === '=' ? new RegExp(`^${name.slice(1)}$`) : name, { files: { 'firmware.ota': file } }), T = Date.now();
  const sec = () => ((Date.now() - T) / 1000).toFixed(0) + ' s';
  const val = (sel, v) => b.run(`(() => { const e = document.querySelector(${JSON.stringify(sel)}); e.value = ${JSON.stringify(v)}; e.dispatchEvent(new Event('change', { bubbles: true })); })()`);
  const idle = async () => { await new Promise(r => setTimeout(r, 300)); await b.wait('!outUi.busy && !applying && !settling && !restarting && configWriteDepth === 0 && !cmdPending && !cmdQueue.length && !document.getElementById("btnSettingsSave").disabled', 30000); };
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
    await b.click('#btnDiscard'); await new Promise(r => setTimeout(r, 1500)); await idle();
    ok('output removed, everything as it was', await cfg() === before && !await b.run('hasUnsaved()'));
  } else if (what === 'forms') {
    const max = () => b.run('originalConfig.inputs[0].alarm.max'), bar = () => b.run('getComputedStyle(document.getElementById("unsavedBar")).display !== "none"');
    const was = await max(), pause = ms => new Promise(r => setTimeout(r, ms));
    const edit = async (v, how) => { await b.click('#inputsTbody [data-action=edit]'); await val('#edAlarmMax', String(v)); await b.click(`#inputEditor [data-apply=${how}]`); await idle(); };
    const discard = async () => { await b.click('#btnDiscard'); await idle(); };
    await edit(was + 5, 'only');
    ok('Apply only: live, and the unsaved bar shows', await max() === was + 5 && await bar(), [await max(), await bar()]);
    await b.run('document.getElementById("inputsTbody").scrollIntoView({ block: "center" })'); await pause(300);
    ok('the bar stays in view and fits', await b.run('(() => { const r = document.getElementById("unsavedBar").getBoundingClientRect(); return r.top >= 0 && r.bottom <= innerHeight && r.left >= 0 && r.right <= innerWidth && document.documentElement.scrollWidth <= innerWidth; })()'));
    if (shot) await b.shot(shot);
    await discard();
    ok('Discard: as it was', await cfg() === before && !await bar());
    await edit(was, 'save');
    ok('Apply & save: no bar', await cfg() === before && !await bar());

    await b.run('openAddEditor()'); await val('#edPin', '0'); await b.click('#inputEditor [data-apply=only]'); await idle();
    ok('a refused input says so in its form', await b.run('/in use/.test(document.querySelector("#inputEditor .form-error").textContent)') && await cfg() === before);
    await b.run('closeEditor()'); if (await bar()) await discard();

    const rule = await b.run('originalConfig.rules.find(r => r.input === originalConfig.inputs[0].pin).id');
    await b.click('#inputsTbody [data-action=edit]');
    await b.run(`openRuleForm(${rule})`);
    await val(await b.run('document.getElementById("ruCond").value === "OUTSIDE" ? "#ruHi" : "#ruLo"'), String(was + 7));
    await b.click('#ctlForm [data-apply=only]'); await idle();
    await val('#edObdPid', '0x0F'); await b.click('#inputEditor [data-apply=only]'); await idle();
    ok('a form left open keeps the new alarm limit', await max() === was + 7, await max());
    await discard();

    // An import, then one another client talks into
    const imp = async spoil => {
      await b.run(`(() => { const c = structuredClone(originalConfig), m = ${was + 9}; c.inputs[0].alarm.max = m; for (const r of c.rules) if (r.input === c.inputs[0].pin) r.limitHi = m;
        if (${spoil}) { const real = txChar; let n = -1; txChar = new Proxy(real, { get: (t, k) => k === 'writeValueWithoutResponse' ? async d => {
          if (/^JSON IMPORT/.test(new TextDecoder().decode(d))) n = 0; else if (n >= 0) n++;
          await t.writeValueWithoutResponse(d);
          if (n === 10) { txChar = real; await t.writeValueWithoutResponse(ENCODER.encode('BUS CAN JSON\\n')); } } : typeof t[k] === 'function' ? t[k].bind(t) : t[k] }); }
        const d = new DataTransfer(); d.items.add(new File([JSON.stringify(c)], 'c.json')); const f = document.getElementById('importFile'); f.files = d.files; f.dispatchEvent(new Event('change', { bubbles: true })); })()`);
      const t = Date.now(); await pause(800); await b.wait('!document.getElementById("importFile").disabled', 40000); await idle();
      return Date.now() - t;
    };
    let ms = await imp(false); ok(`import: live, not saved (${ms} ms)`, await max() === was + 9 && await bar(), [await max(), await b.run('output.innerText.slice(-300)')]);
    await discard();
    ms = await imp(true); ok(`a spoiled import is sent again (${ms} ms)`, await max() === was + 9 && await b.run('/Sending it again/.test(output.innerText)'), [await max(), await b.run('output.innerText.slice(-300)')]);
    await discard();

    const t = Date.now(); await b.run('restartDevice()'); await pause(300);
    await b.wait('txChar && !restarting && !cmdPending && !cmdQueue.length', 30000); await idle();
    ok(`restart, and back in RUN (${Date.now() - t} ms)`, await b.run('readDeviceMode()') === 'RUN' && await cfg() === before && !await b.run('document.getElementById("btnRestart").disabled'));
    if (shot) { await b.run('scrollTo(0, 0)'); await pause(300); await b.shot(shot.replace('.png', '_top.png')); await b.run('document.getElementById("updatePanel").scrollIntoView({ block: "center" })'); await pause(300); await b.shot(shot.replace('.png', '_upd.png')); }
  } else if (what === 'esp32') {
    const pause = ms => new Promise(r => setTimeout(r, ms));
    const on = () => b.run('originalConfig.inputs[0].enabled'), bar = () => b.run('getComputedStyle(document.getElementById("unsavedBar")).display !== "none"');
    const en = await on(), discard = async () => { await b.click('#btnDiscard'); await idle(); };
    console.log('     ' + await b.run('document.getElementById("valBoard").textContent + ", " + document.getElementById("valFirmware").textContent'));
    ok('System Status fits the screen', await b.run('document.documentElement.scrollWidth <= innerWidth && document.getElementById("valBoard").offsetHeight > 0'));
    if (shot) await b.shot(shot);
    const was = await b.run('document.getElementById("setSPEED").value'), other = was === 'KPH' ? 'MPH' : 'KPH';
    await val('#setSPEED', other); await b.click('#btnSettingsSave'); await idle();
    ok('setting saved', await cfg() !== before && await b.run(`document.getElementById("setSPEED").value === "${other}"`) && !await bar());
    await val('#setSPEED', was); await b.click('#btnSettingsSave'); await idle();
    ok('and put back', await cfg() === before && !await bar());
    await b.click('#inputsTbody [data-action=edit]'); await b.run(`document.getElementById('edEnabled').checked = ${!en}`); await b.click('#inputEditor [data-apply=only]'); await idle();
    ok('Apply only: live, and the unsaved bar shows', await on() === !en && await bar(), [await on(), await bar()]);
    await discard(); ok('Discard: as it was', await cfg() === before && !await bar());
    await b.click('#inputsTbody [data-action=edit]'); await b.click('#inputEditor [data-apply=save]'); await idle();
    ok('Apply & save: no bar', await cfg() === before && !await bar());
    await b.run('openAddEditor()'); await val('#edPin', '99'); await b.click('#inputEditor [data-apply=only]'); await idle();
    ok('a refused input says so in its form', await b.run('/ERROR/.test(document.querySelector("#inputEditor .form-error").textContent)') && await cfg() === before, await b.run('document.querySelector("#inputEditor .form-error").textContent'));
    await b.run('closeEditor()'); if (await bar()) await discard();
    const t0 = Date.now();
    await b.run(`(() => { const c = structuredClone(originalConfig); c.inputs[0].enabled = ${!en}; const d = new DataTransfer(); d.items.add(new File([JSON.stringify(c)], 'c.json'));
      const f = document.getElementById('importFile'); f.files = d.files; f.dispatchEvent(new Event('change', { bubbles: true })); })()`);
    await pause(800); await b.wait('!document.getElementById("importFile").disabled', 40000); await idle();
    ok(`import: live, not saved (${Date.now() - t0} ms)`, await on() === !en && await bar(), [await on(), await b.run('output.innerText.slice(-300)')]);
    await discard(); ok('discarded', await cfg() === before);
    const t = Date.now(); await b.run('restartDevice(), 0');
    await b.wait('!txChar', 40000);
    ok(`restart: the page notices the lost link (${Date.now() - t} ms), with no error`, !await b.run('/Restart failed/.test(output.innerText)'));
    await pause(3000); await b.run('originalConfig = null, 0'); b.chosen = null;
    await b.connect();
    ok('Connect works again, and all is as it was', await cfg() === before && !await b.run('document.getElementById("btnRestart").disabled'));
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
