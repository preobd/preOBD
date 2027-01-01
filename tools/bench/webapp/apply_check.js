// Apply only / Apply & save and the unsaved bar, on a real board: inputs and
// rules, a refusal, Discard, and that what was saved survives a reload.
//   NODE_PATH=<dir with playwright-core> node apply_check.js <ble name> <free analog pin> [shot dir]
// It SAVEs a test input and takes it off again: start with nothing unsaved.
const { openBle } = require('./webapp_ble.js');
const [, , name, pin, dir] = process.argv;
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };
(async () => {
  const b = await openBle(name), p = b.page;
  const idle = async () => { await p.waitForTimeout(250); await p.waitForFunction(() => !applying && !settling && !cmdPending && !cmdQueue.length && configWriteDepth === 0, null, { timeout: 25000 }); };
  const bar = () => p.isVisible('#unsavedBar');
  const cfg = () => p.evaluate(() => JSON.stringify([originalConfig.inputs, originalConfig.rules, originalConfig.actions]));
  const reload = async () => { await p.evaluate(() => fetchInitialState()); await idle(); };
  const discard = async () => { await p.click('#btnDiscard'); await idle(); };
  const shot = async n => { if (dir) await p.screenshot({ path: `${dir}/${n}.png` }); };
  const max = () => p.evaluate(() => originalConfig.inputs[0].alarm.max);
  if (await bar()) throw new Error('the board has unsaved changes; save or discard them first');
  const before = await cfg(), was = await max();

  // Edit an input, apply only
  await p.locator('#inputsTbody [data-action=edit]').first().click();
  ok('edit: Apply only / Apply & save', (await p.locator('#inputEditor .editor-actions').innerText()).replace(/\s+/g, ' ').trim() === 'Apply only Apply & save Cancel', await p.locator('#inputEditor .editor-actions').innerText());
  await p.fill('#edAlarmMax', String(was + 7)); await shot('apply_form');
  await p.click('#inputEditor [data-apply=only]'); await idle();
  ok('live on the board', await max() === was + 7 && !(await p.isVisible('#inputEditor')), await max());
  ok('the bar shows, the row is marked', await bar() && /unsaved/i.test(await p.locator('#inputsTbody tr').first().innerText()));
  ok('the rule that holds the alarm follows', await p.evaluate(m => originalConfig.rules.some(r => r.limitHi === m), was + 7));
  await p.waitForTimeout(3000); ok('and the board agrees', await bar() && await p.evaluate(() => deviceUnsaved === true));
  await shot('apply_bar');
  b.answer = false; b.sent.length = 0; await p.click('#btnDiscard'); await p.waitForTimeout(400);
  ok('Discard asks first', !b.sent.length && await bar()); b.answer = true;
  await discard(); ok('Discard puts it back', await cfg() === before && !(await bar()));

  // A refused new input
  await p.click('#btnAddInput'); ok('add: Add only / Add & save', /Add only\s+Add & save/.test(await p.locator('#inputEditor .editor-actions').innerText()));
  await p.fill('#edPin', '0'); await p.click('#inputEditor [data-apply=save]'); await idle();
  ok('a refusal shows in the open form, nothing added', await p.isVisible('#inputEditor .form-error') && await cfg() === before, await p.locator('#inputEditor .form-error').innerText());
  console.log('     ' + (await p.locator('#inputEditor .form-error').innerText()).slice(0, 110));
  await shot('apply_refused');

  // Add & save, then prove it was saved: change it, discard, it is still there
  let flash = false; const poll = setInterval(async () => { if (await bar().catch(() => false)) flash = true; }, 100);
  await p.fill('#edPin', pin); await p.click('#inputEditor [data-apply=save]'); await idle(); await p.waitForTimeout(3000); clearInterval(poll);
  const has = () => p.evaluate(() => originalConfig.inputs.length);
  const count = JSON.parse(before)[0].length;
  ok('Add & save: added, bar never shown', await has() === count + 1 && !flash && !(await bar()), [await has(), flash]);
  await p.locator('#inputsTbody [data-action=remove]').last().click(); await idle();
  ok('Remove: gone, bar shows', await has() === count && await bar());
  await discard(); ok('Discard brings the saved one back', await has() === count + 1 && !(await bar()));
  await p.locator('#inputsTbody [data-action=remove]').last().click(); await idle();
  await p.click('#btnSave'); await idle(); await p.waitForTimeout(2500);
  ok('Save to device: bar gone, as it was', !(await bar()) && await cfg() === before);

  // A rule
  if (await p.isVisible('#ctlAddBtn')) {
    await p.click('#ctlTabRules'); await p.click('#ctlAddBtn');
    await p.selectOption('#ruInput', { index: 1 }).catch(() => {}); await p.selectOption('#ruSev', 'INFO'); await p.selectOption('#ruCond', 'ABOVE'); await p.fill('#ruLo', '9999');
    await p.click('#ctlForm [data-apply=only]'); await idle();
    ok('Add only: a rule', await p.evaluate(() => originalConfig.rules.some(r => r.limitLo === 9999)) && await bar(), await p.evaluate(() => output.innerText.slice(-300)));
    await discard(); ok('discarded', await cfg() === before && !(await bar()));
  }

  // An action the board refuses (no pin is driven)
  if (await p.isVisible('#ctlAddBtn')) {
    await p.click('#ctlTabActions'); await p.click('#ctlAddBtn'); await p.fill('#acPin', '0'); await p.click('#acTrigManual');
    await p.click('#ctlForm [data-apply=save]'); await idle();
    ok('a refused action says so in its form', await p.isVisible('#ctlForm .form-error') && await cfg() === before);
    await p.locator('#ctlForm button', { hasText: 'Cancel' }).click();
  }

  // Import: live, not saved, no question about saving
  const file = await p.evaluate(m => { const c = structuredClone(originalConfig); c.inputs[0].alarm.max = m; for (const r of c.rules) if (r.input === c.inputs[0].pin) r.limitHi = m; return JSON.stringify(c); }, was + 9);
  const asked = b.dialogs.length;
  await p.setInputFiles('#importFile', { name: 'c.json', mimeType: 'application/json', buffer: Buffer.from(file) }); await p.waitForTimeout(3000); await idle();
  ok('import: live, bar shows, one question', await max() === was + 9 && await bar() && b.dialogs.length === asked + 1, [await max(), await bar(), b.dialogs.slice(asked)]);
  await discard(); ok('import discarded', await cfg() === before && !(await bar()));

  // CAN bus settings, unchanged: only the SAVE
  if (await p.isVisible('#btnCanBus')) {
    await p.click('#btnCanBus');
    const go = p.locator('#canForm [data-can=bus-save]'); const label = await go.innerText();
    const off = await p.locator('#canBusSel').inputValue() === '255';
    if (off) { await go.click(); await idle(); }
    ok('CAN bus settings: Apply & save', label === 'Apply & save' && (!off || (!(await p.isVisible('#canForm')) && !(await bar()))), label);
  }

  // Two batches at once take turns
  const two = await p.evaluate(() => Promise.all([1, 2].map(() => withConfigMode(async () => { await sendChecked('SYSTEM UNITS TEMP CELSIUS'); await sleep(300); await sendChecked('SYSTEM UNITS TEMP CELSIUS'); }).then(() => 'ok', e => e.message))));
  ok('two batches at once both work', two.join() === 'ok,ok', two);
  await reload(); ok('the board is as it was', await cfg() === before && !(await bar()));
  await p.setViewportSize({ width: 390, height: 850 }); await p.locator('#inputsTbody [data-action=edit]').first().click(); await p.fill('#edAlarmMax', String(was + 7));
  await p.click('#inputEditor [data-apply=only]'); await idle(); await shot('apply_phone');
  ok('fits a phone', await p.evaluate(() => document.documentElement.scrollWidth <= innerWidth)); await discard();
  ok('no page errors', !b.errors.length && await cfg() === before, b.errors);
  await b.close(); console.log(fails + ' failure(s)'); process.exit(fails ? 1 : 0);
})().catch(e => { console.error(String(e)); process.exit(2); });
