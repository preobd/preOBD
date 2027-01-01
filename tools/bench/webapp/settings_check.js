// The webapp's Settings panel over the real link (#575): another client's
// unsaved change, save, restart with the link up, and everything put back.
//   NODE_PATH=<dir with playwright-core> node settings_check.js <ble name> <usb port>
// It SAVEs and restores the board's speed unit: start with nothing unsaved.
const { openBle } = require('./webapp_ble.js');
const { execFileSync } = require('child_process');
let fails=0; const ok=(n,c,x='')=>{ console.log((c?'ok   ':'FAIL ')+n+(c?'':'  '+JSON.stringify(x))); if(!c)fails++; };
const badge=p=>p.evaluate(()=>[...document.querySelectorAll('.unsaved-badge')].some(e=>e.style.display!=='none'));
const idle=p=>p.waitForFunction(()=>!cmdPending&&!cmdQueue.length&&!restarting&&!document.getElementById('btnSettingsSave').disabled,null,{timeout:25000});
const usb=c=>execFileSync('python3',['-c',`
import serial,time
s=serial.Serial('${process.argv[3]}',115200,timeout=.1)
for c in ${JSON.stringify(c)}: s.write((c+"\\r\\n").encode()); time.sleep(.5)
`]);
(async()=>{
 const b=await openBle(process.argv[2]),p=b.page; const before=await p.evaluate(()=>JSON.stringify(originalConfig.system.display)+JSON.stringify(originalConfig.system.constants));
 if (await badge(p)) throw new Error('the board has unsaved changes; save or revert them first');
 const sea=await p.inputValue('#setSeaLevel'), speed=await p.inputValue('#setSPEED'), other=speed==='KPH'?'MPH':'KPH';
 usb(['CONFIG','SYSTEM SEA_LEVEL 1000','RUN']);           // another client, over USB, not saved
 await p.waitForFunction(()=>document.getElementById('setSeaLevel').value==='1000',null,{timeout:15000});
 ok('another client\'s change shows up, marked unsaved',await badge(p));
 usb(['CONFIG','SYSTEM SEA_LEVEL '+sea,'RUN']);
 await p.waitForFunction(()=>![...document.querySelectorAll('.unsaved-badge')].some(e=>e.style.display!=='none'),null,{timeout:15000}); ok('put back: badge clears by itself',true);
 await p.waitForFunction(s=>document.getElementById('setSeaLevel').value===s,sea,{timeout:15000}); await idle(p);
 await p.selectOption('#setSPEED',other); await p.click('#btnSettingsSave'); await p.waitForTimeout(500); await idle(p);
 await p.waitForTimeout(2500); ok('saved, badge off',!(await badge(p))&&await p.inputValue('#setSPEED')===other);
 const t=Date.now(); await p.click('#btnRestart'); await p.waitForFunction(()=>restarting,null,{timeout:8000});
 await idle(p); console.log('     restart to reloaded',Date.now()-t,'ms; link still up:',await p.evaluate(()=>device.gatt.connected));
 ok('restarted and persisted',await p.evaluate(()=>originalConfig.firmware.timestamp<40)&&await p.inputValue('#setSPEED')===other,await p.evaluate(()=>originalConfig.firmware.timestamp));
 await p.waitForTimeout(3000); await idle(p);
 await p.selectOption('#setSPEED',speed); await p.click('#btnSettingsSave'); await p.waitForTimeout(500); await idle(p);
 ok('restored exactly',await p.evaluate(()=>JSON.stringify(originalConfig.system.display)+JSON.stringify(originalConfig.system.constants))===before);
 ok('no page errors',!b.errors.length,b.errors);
 await b.close(); console.log(fails+' failure(s)'); process.exit(fails?1:0);
})().catch(e=>{console.error(String(e));process.exit(2)});
