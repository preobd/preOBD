// A reply that never comes must not block the page. Another client's cut-off
// line runs into ours, as when the board drops bytes during a flash write: the
// board then answers a command nobody sent.
//   NODE_PATH=<dir with playwright-core> node lost_reply_check.js <ble name>
const { openBle } = require('./webapp_ble.js');
let fails = 0;
const ok = (n, c, x = '') => { console.log((c ? 'ok   ' : 'FAIL ') + n + (c ? '' : '  ' + JSON.stringify(x))); if (!c) fails++; };
(async () => {
  const b = await openBle(process.argv[2]), p = b.page;
  await p.evaluate(() => {
    // The stray bytes go out right before our command, with no line end
    window.garbleNext = async (cmd, stray = 'SYSTEM DU') => {
      const real = txChar; let done = false;
      txChar = new Proxy(real, { get: (t, k) => k === 'writeValueWithoutResponse' ? async d => {
        if (!done) { done = true; await t.writeValueWithoutResponse(ENCODER.encode(stray)); }
        return t.writeValueWithoutResponse(d); } : typeof t[k] === 'function' ? t[k].bind(t) : t[k] });
      const at = Date.now();
      const r = await Promise.race([sendQueued(cmd).then(x => 'answered: ' + x.trim().slice(0, 60), e => 'failed: ' + e.message), sleep(30000).then(() => 'STUCK')]);
      txChar = real;
      return [r, Date.now() - at];
    };
  });
  const read = await p.evaluate(() => garbleNext('VERSION'));
  ok('a read is sent again and answered', /^answered: VERSION/.test(read[0]), read);
  const other = await p.evaluate(() => garbleNext('INFO 9'));
  ok('any other command fails with a message', /No answer/.test(other[0]), other);
  console.log('     after', read[1], 'and', other[1], 'ms');
  ok('the next command works', await p.evaluate(() => Promise.race([sendQueued('VERSION').then(r => /Firmware/.test(r)), sleep(8000).then(() => false)])));
  ok('no page errors', !b.errors.length, b.errors);
  await b.close(); console.log(fails + ' failure(s)'); process.exit(fails ? 1 : 0);
})().catch(e => { console.error(String(e)); process.exit(2); });
