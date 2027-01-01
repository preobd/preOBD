// JSON import while another client talks: a command landing inside the file
// spoils it, the device refuses it whole, and the page sends it once more.
// Never SAVEs. The first input needs an alarm with an upper limit.
//   NODE_PATH=<dir with playwright-core> node import_check.js <ble name>
const { openBle } = require('./webapp_ble.js');
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };
(async () => {
  const b = await openBle(process.argv[2]), p = b.page;
  const idle = () => p.waitForFunction(() => !settling && !cmdPending && !cmdQueue.length && configWriteDepth === 0 && !document.getElementById('importFile').disabled, null, { timeout: 40000 });
  const cfg = () => p.evaluate(() => JSON.stringify([originalConfig.inputs, originalConfig.rules]));
  if (await p.evaluate(() => hasUnsaved())) throw new Error('unsaved changes on the board: save or discard them first');
  const before = await cfg(), was = await p.evaluate(() => originalConfig.inputs[0].alarm.max);
  const file = await p.evaluate(m => { const c = structuredClone(originalConfig); c.inputs[0].alarm.max = m; for (const r of c.rules) if (r.input === c.inputs[0].pin) r.limitHi = m; return JSON.stringify(c); }, was + 9);
  // Another client's command goes out after the 10th write of the file, `times` files long
  const run = async times => {
    await p.evaluate(times => { const real = txChar; let n = -1, left = times;
      txChar = new Proxy(real, { get: (t, k) => k === 'writeValueWithoutResponse' ? async d => {
        if (/^JSON IMPORT/.test(new TextDecoder().decode(d))) n = 0; else if (n >= 0) n++;
        await t.writeValueWithoutResponse(d);
        if (n === 10 && left-- > 0) await t.writeValueWithoutResponse(ENCODER.encode('BUS CAN JSON\n'));
      } : typeof t[k] === 'function' ? t[k].bind(t) : t[k] }); window.realTx = real; }, times);
    const from = await p.evaluate(() => output.innerText.length), t = Date.now();
    await p.setInputFiles('#importFile', { name: 'c.json', mimeType: 'application/json', buffer: Buffer.from(file) });
    await p.waitForTimeout(500); await idle();
    const ms = Date.now() - t;
    await p.evaluate(() => { txChar = realTx; });
    return { ms, max: await p.evaluate(() => originalConfig.inputs[0].alarm.max), text: await p.evaluate(f => output.innerText.slice(f), from), mode: await p.evaluate(() => readDeviceMode()) };
  };
  const discard = async () => { if (await p.isVisible('#unsavedBar')) { await p.click('#btnDiscard'); await p.waitForTimeout(500); await idle(); } };

  let r = await run(1);
  ok('spoiled once: sent again and imported, ' + r.ms + ' ms', r.max === was + 9 && r.mode === 'RUN' && r.ms < 9000, [r.ms, r.max, r.mode, r.text.slice(-300)]);
  await discard();
  r = await run(2);
  ok('spoiled twice: says so, back in RUN, ' + r.ms + ' ms', r.max === was && /Import failed/.test(r.text) && r.mode === 'RUN' && r.ms < 9000, [r.ms, r.max, r.mode, r.text.slice(-300)]);
  ok('board as it was', await cfg() === before);
  ok('no page errors', !b.errors.length, b.errors);
  await b.close(); console.log(fails + ' failure(s)'); process.exit(fails ? 1 : 0);
})().catch(e => { console.error(String(e)); process.exit(2); });
