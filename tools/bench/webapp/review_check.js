// Forms left open, lost restart/install commands and half-applied CAN settings.
// Nothing is saved on the board (SAVE is held back) and no install is sent.
// The first input needs an alarm with an upper limit; CAN1 must be on (ENABLE)
// with CAN input off.
//   NODE_PATH=<dir with playwright-core> node review_check.js <ble name> [forms|link]
const { openBle } = require('./webapp_ble.js');
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };
(async () => {
  const part = process.argv[3];
  const b = await openBle(process.argv[2]), p = b.page;
  const idle = async () => { await p.waitForTimeout(400); await p.waitForFunction(() => !applying && !settling && !cmdPending && !cmdQueue.length && configWriteDepth === 0 && !canUi.busy, null, { timeout: 25000 }); };
  const cfg = () => p.evaluate(() => JSON.stringify([originalConfig.inputs, originalConfig.rules, originalConfig.system.buses]));
  const max = () => p.evaluate(() => originalConfig.inputs[0].alarm.max);
  const mode = () => p.evaluate(() => readDeviceMode());
  const discard = async () => { await p.click('#btnDiscard'); await idle(); };
  if (await p.evaluate(() => hasUnsaved())) throw new Error('unsaved changes on the board: save or discard them first');
  const before = await cfg(), was = await max();

  if (part !== 'link') {
    const rule = await p.evaluate(() => originalConfig.rules.find(r => r.input === originalConfig.inputs[0].pin).id);
    const hi = await p.evaluate(id => originalConfig.rules.find(r => r.id === id).condition === 'OUTSIDE' ? '#ruHi' : '#ruLo', rule);
    const edit = () => p.locator('#inputsTbody [data-action=edit]').first().click();
    await edit();
    await p.evaluate(id => openRuleForm(id), rule); await p.fill(hi, String(was + 10));
    await p.click('#ctlForm [data-apply=only]'); await idle();
    await p.fill('#edObdPid', '0x0F'); await p.click('#inputEditor [data-apply=only]'); await idle();
    ok('an input form left open keeps the new alarm limit', await max() === was + 10, await max());
    await discard();

    await p.evaluate(id => openRuleForm(id), rule);
    await edit(); await p.fill('#edAlarmMax', String(was + 5)); await p.click('#inputEditor [data-apply=only]'); await idle();
    await p.fill('#ruHyst', '1').catch(() => {});
    if (await p.isVisible('#ctlForm [data-apply=only]')) { await p.click('#ctlForm [data-apply=only]'); await idle(); }
    ok('a rule form left open does too', await max() === was + 5, await max());
    await discard();

    // CAN bus settings, SAVE held back
    await p.evaluate(() => { window.realSend = sendChecked; window.noSave = 'ok'; sendChecked = c => c !== 'SAVE' ? realSend(c) : noSave === 'ok' ? Promise.resolve('') : Promise.reject(new Error('ERROR: save failed')); });
    const bus = async () => { await p.click('#btnCanBus'); await p.selectOption('#canBusSel', '0'); await p.selectOption('#canModeSel', 'NORMAL'); await p.click('#canForm [data-can=bus-save]'); await idle(); await idle(); };
    const can = () => p.evaluate(() => outputTransports(Object.keys(OUTPUT_FORMATS).find(f => OUTPUT_FORMATS[f].on.includes('can') && !['OBD', 'HALTECH'].includes(f))).includes('CAN1'));
    const had = await can();
    await bus();
    ok('Outputs knows at once that CAN input took the bus', had && !(await can()), { had });
    await p.evaluate(() => { ownUnsaved = true; updateUnsavedBar(); }); await discard();
    ok('discarded', await cfg() === before);
    // As over built-in Bluetooth, where no status frame says "unsaved"
    await p.evaluate(() => { noSave = 'fail'; noteDeviceUnsaved = () => {}; });
    await bus();
    ok('a CAN save that fails leaves the unsaved bar', await p.isVisible('#unsavedBar'));
    await p.evaluate(() => { ownUnsaved = true; updateUnsavedBar(); }); await discard();
    ok('board as it was', await cfg() === before);
  }

  if (part !== 'forms') {
    // A restart the board never gets: stray bytes run into the command
    await p.evaluate(() => { const real = txChar; txChar = new Proxy(real, { get: (t, k) => k === 'writeValueWithoutResponse' ? async d => {
      if (/^SYSTEM REBOOT/.test(new TextDecoder().decode(d))) { await t.writeValueWithoutResponse(ENCODER.encode('XX')); txChar = real; }
      return t.writeValueWithoutResponse(d); } : typeof t[k] === 'function' ? t[k].bind(t) : t[k] }); });
    await p.evaluate(() => restartDevice()); await p.waitForTimeout(500); await idle();
    ok('a lost restart says so', /Restart failed/.test(await p.evaluate(() => output.innerText)));
    ok('... and the board is back in RUN', await mode() === 'RUN', await mode());

    // An install whose command gets no answer; it is never sent
    const install = async busy => p.evaluate(async busy => {
      const s = sendChecked, q = sendQueued, a = updAsk, info = upd.info, sent = [];
      sendChecked = c => { sent.push(c); return c === 'SYSTEM UPDATE INSTALL' ? Promise.resolve('') : s(c); };
      sendQueued = (c, o) => c.endsWith('INSTALL CONFIRM') ? Promise.reject(new Error('No answer from the device')) : q(c, o);
      updAsk = async (j, op) => busy ? { op, state: 0xFF, code: UPD_CODE.BUSY } : { op, state: 0, code: UPD_CODE.OK };
      upd.info = { state: 'BACKUP_READY', running: info?.running, staged: { version: '9', build: 1, sha: 'x' } };
      await updInstall();
      sendChecked = s; sendQueued = q; updAsk = a;
      const error = upd.error; upd.error = ''; upd.info = info; renderUpdate();
      return { error, sent, mode: await readDeviceMode() };
    }, busy);
    const lost = await install(false);
    ok('an install without an answer puts the board back in RUN', lost.mode === 'RUN' && /No answer/.test(lost.error), lost);
    const held = await install(true);   // takes 35 s: a device that left is held 30 s
    ok('an update another device holds is refused before anything is sent', !held.sent.length && /nother device/.test(held.error), held);
    await p.evaluate(() => sendChecked('RUN'));

    // The link goes while the page waits for the restart
    await p.evaluate(() => { setSettingsBusy(true); beginRestart(); disconnect(); });
    await p.waitForFunction(() => !txChar); await p.evaluate(() => { originalConfig = null; });
    await b.connect();
    ok('Settings buttons work after reconnecting', await p.isEnabled('#btnRestart') && await p.isEnabled('#btnSettingsSave'));

    // And a real one
    const t = Date.now(); await p.evaluate(() => restartDevice());
    await p.waitForFunction(() => !restarting && !cmdPending && !cmdQueue.length, null, { timeout: 25000 }); await idle();
    ok('a real restart comes back in ' + (Date.now() - t) + ' ms', await mode() === 'RUN' && await cfg() === before && await p.isEnabled('#btnRestart'));
  }
  ok('no page errors', !b.errors.length, b.errors);
  await b.close(); console.log(fails + ' failure(s)'); process.exit(fails ? 1 : 0);
})().catch(e => { console.error(String(e)); process.exit(2); });
