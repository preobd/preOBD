// The webapp's Outputs panel against a real board: add, interval, off and on,
// a refusal, remove, routes, and a Revert that puts everything back. It never
// SAVEs, but it reverts to the saved configuration: start with nothing unsaved.
//   NODE_PATH=<dir with playwright-core> node outputs_check.js <ble name | usb port> [screenshot.png]
const target = process.argv[2], shot = process.argv[3];
const usb = target.startsWith('/dev/');
const open = usb ? require('./webapp_usb.js').open : require('./webapp_ble.js').openBle;
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };
(async () => {
  const b = await open(target), p = b.page;
  const idle = async () => { await p.waitForTimeout(250); await p.waitForFunction(() => !outUi.busy && !cmdPending && !cmdQueue.length, null, { timeout: 20000 }); };
  const outs = () => p.evaluate(() => originalConfig.system.outputs);
  const notice = () => p.locator('#outputsNotice').innerText();
  const masks = () => p.evaluate(() => JSON.stringify([originalConfig, localConfig].map(c => c.inputs.map(i => i.routeMask))));
  if (await p.evaluate(() => hasUnsaved())) throw new Error('the board has unsaved changes; save or revert them first');
  // PREOBD needs a bus CAN input isn't on. Where that is CAN1, borrow CAN3
  // (not saved, so the Revert at the end turns it off again; the firmware frees
  // its pins only at a reboot, so `pins` isn't compared).
  const spare = await p.evaluate(() => originalConfig.system.buses.can.find(c => c.bus === 0).input) ? 'CAN3' : 'CAN1';
  const cfg = () => p.evaluate(() => JSON.stringify([{ ...originalConfig.system, pins: 0 }, originalConfig.inputs, originalConfig.rules, originalConfig.actions]));
  const whole = await cfg();
  if (spare === 'CAN3') {
    await p.click('#btnOutputAdd');
    await p.selectOption('#outFormat', 'PREOBD');
    ok('no usable bus: says so, nothing to add', /not used by CAN input/.test(await p.locator('#outHint').innerText()) && !(await p.isEnabled('#btnOutputCreate')));
    await p.click('#btnOutputCancel');
    await p.evaluate(async () => { await withConfigMode(() => sendChecked('BUS CAN CAN3 ENABLE')); await fetchInitialState(); });
  }
  const before = JSON.stringify(await outs()), beforeMasks = await masks();
  ok('every output has a row', await p.locator('#outputsWrap tbody tr button[data-out=del]').count() === (await outs()).length);
  ok('running state is known', await p.evaluate(() => outUi.running?.size === originalConfig.system.outputs.length));
  if (shot) await p.locator('#outputsPanel').screenshot({ path: shot });

  // Add: only transports this device has on
  await p.click('#btnOutputAdd');
  await p.selectOption('#outFormat', 'PREOBD');
  ok('CAN output offers only the bus that is on', (await p.$$eval('#outTransport option', o => o.map(x => x.value))).join() === spare);
  ok('it has an interval', await p.isVisible('#outInterval'));
  await p.selectOption('#outFormat', 'OBD');
  ok('OBD-II has none', !(await p.isVisible('#outInterval')));
  await p.selectOption('#outFormat', 'PREOBD');
  await p.fill('#outInterval', '5');
  await p.click('#btnOutputCreate'); await idle();
  ok('too short is refused, with the range', /20-60000/.test(await notice()) && JSON.stringify(await outs()) === before, await notice());
  ok('the form stays open to correct it', await p.isVisible('#btnOutputCreate') && await p.isEnabled('#btnOutputCreate'));
  await p.fill('#outInterval', '500');
  if (shot) await p.locator('#outputsPanel').screenshot({ path: shot.replace('.png', '_add.png') });
  await p.click('#btnOutputCreate'); await idle();
  const added = (await outs()).find(o => o.format === 'PREOBD');
  ok('added and running', added?.interval === 500 && await p.evaluate(id => outUi.running.get(id), added.id), [added, await notice()]);
  ok('routed to every input', await p.evaluate(id => localConfig.inputs.every(i => i.routeMask & (1 << id)), added.id));
  ok('form closed, error cleared', !(await p.isVisible('#outputForm')) && !(await p.isVisible('#outputsNotice')));
  await p.waitForTimeout(usb ? 0 : 2500);
  ok('marked unsaved', usb || await p.evaluate(() => hasUnsaved()));

  // Interval, off, on
  const box = p.locator(`input.out-interval[data-id="${added.id}"]`);
  await box.fill('750'); await box.press('Tab'); await idle();
  ok('interval changed', (await outs()).find(o => o.id === added.id).interval === 750);
  await p.locator(`input.out-interval[data-id="${added.id}"]`).fill('3'); await p.locator(`input.out-interval[data-id="${added.id}"]`).press('Tab'); await idle();
  ok('a bad one is refused and put back', /Interval must be/.test(await notice()) && await box.inputValue() === '750', await notice());
  await p.click(`button[data-out=off][data-id="${added.id}"]`); await idle();
  ok('off', (await outs()).find(o => o.id === added.id).enabled === false);
  await p.click(`button[data-out=on][data-id="${added.id}"]`); await idle();
  ok('on', (await outs()).find(o => o.id === added.id).enabled === true);

  // An input being edited blocks it; an edit not applied yet survives it
  const sel = '#inputsTbody button[data-action=edit]';
  await p.locator(sel).first().click();
  b.sent.length = 0;
  await p.click(`button[data-out=off][data-id="${added.id}"]`); await p.waitForTimeout(300);
  ok('waits for the open input editor', /editing first/.test(b.dialogs.at(-1)) && !b.sent.length, b.sent);
  const first = (await outs())[0].id;
  await p.locator(`.edRoute[data-id="${first}"]`).click();
  await p.evaluate(() => saveEditorLocal());
  const wanted = await p.evaluate(id => (localConfig.inputs[0].routeMask >> id) & 1, first);
  await p.click(`button[data-out=del][data-id="${added.id}"]`); await idle();
  ok('removed', !(await outs()).some(o => o.id === added.id) && /Remove/.test(b.dialogs.at(-1)));
  ok('its routes are gone', await p.evaluate(id => originalConfig.inputs.every(i => !(i.routeMask & (1 << id))), added.id));
  ok('the pending route edit is kept', await p.evaluate(([id, w]) => ((localConfig.inputs[0].routeMask >> id) & 1) === w &&
    ((originalConfig.inputs[0].routeMask >> id) & 1) !== w, [first, wanted]));

  await p.click('#btnRevert'); await p.waitForTimeout(500);
  await p.waitForFunction(() => !document.getElementById('btnRevert').disabled, null, { timeout: 20000 }); await idle();
  ok('back as it was', JSON.stringify(await outs()) === before && await masks() === beforeMasks);
  ok('and so is the rest of the configuration', await cfg() === whole);
  await p.click('#btnSettingsToggle'); await p.click('#btnOutputsToggle');
  ok('collapsed panels hide their buttons', !(await p.isVisible('#btnRestart')) && !(await p.isVisible('#btnOutputAdd')));
  ok('no page errors', !b.errors.length, b.errors);
  await b.close();
  console.log(fails + ' failure(s)');
  process.exit(fails ? 1 : 0);
})().catch(e => { console.error(String(e)); process.exit(2); });
