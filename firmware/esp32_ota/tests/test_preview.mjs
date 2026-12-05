import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const file = process.argv[2];
assert.ok(file, 'Provide the generated preview HTML path');
const html = fs.readFileSync(file, 'utf8');
const scripts = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m => m[1]);
const real = fs.readFileSync(new URL('../main/setup_page.html', import.meta.url), 'utf8').match(/<script>([\s\S]*?)<\/script>/)[1];
assert.equal(scripts.length, 2);
assert.ok(scripts[1].replaceAll('\r\n', '\n') === real.replaceAll('\r\n', '\n'), 'production phone script is unchanged in preview');
assert.ok(html.includes('OFFLINE DEMO') && html.includes('five checks on the real instrument'));
const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(m => m[1]);
assert.equal(new Set(ids).size, ids.length, 'unique ids');
const storage = new Map();
const flush = async () => { for(let i=0;i<5;i++)await new Promise(r=>setImmediate(r)); };
function demo() {
  let now = 0;
  const intervals = [], hooks = {};
  const details = {hidden: false};
  const elements = Object.fromEntries(ids.map(id => [id, {
    id, disabled: true, checked: false, value: '', textContent: '', dataset: {}, handlers: {},
    classList:{add(){},remove(){}}, addEventListener(t,f){this.handlers[t]=f;},
    setPointerCapture(){},hasPointerCapture(){return false;},releasePointerCapture(){},closest(){return details;}
  }]));
  const document = {hidden:false,getElementById(id){assert.ok(elements[id],id);return elements[id];},
    querySelector(){return {textContent:''};},addEventListener(){}};
  const context = vm.createContext({document,Response,Headers,DOMException,AbortController,
    performance:{now:()=>now},setTimeout:()=>1,clearTimeout(){},
    setInterval(fn,ms){intervals.push({fn,ms});},addEventListener(type,fn){hooks[type]=fn;},
    localStorage:{getItem:key=>storage.get(key)||null,setItem:(key,v)=>storage.set(key,v)},
    fetch(){throw Error('Real network access is prohibited in this test');}
  });
  context.window = context;
  for(const script of scripts)vm.runInContext(script,context);
  hooks.DOMContentLoaded();
  return {e:elements,details,context,
    refresh:()=>vm.runInContext('refreshMotorState()',context),
    state:async()=>JSON.parse(await (await context.fetch('/motor/state')).text()),
    advance:async ms=>{for(let i=0;i<ms;i+=50){now+=50;for(const timer of intervals)if(now%timer.ms===0)timer.fn();await flush();}}
  };
}
const ui=demo();await flush();const e=ui.e;
assert.ok(ui.details.hidden, 'real update settings hidden');
assert.equal((await ui.state()).running,false, 'opening the demo does not start motion');
assert.ok(e['note-1-go'].disabled);
e['enable-motor'].checked=true;e['enable-motor'].onchange();
async function moveTo(n){e['target-position'].value=String(n);await e['position-form'].onsubmit({preventDefault(){}});await ui.advance(3000);}
await moveTo(580);await e['note-1-save'].onclick();
await moveTo(1740);await e['note-2-save'].onclick();
assert.deepEqual((await ui.state()).notes,[580,1740]);
await e['note-1-go'].onclick();await ui.advance(3000);assert.equal((await ui.state()).position_counts,580);
await e['note-2-go'].onclick();await ui.advance(100);await e['stop-notes'].onclick();
const stopped=(await ui.state()).position_counts;await ui.advance(2000);
assert.equal((await ui.state()).position_counts,stopped,'Stop cancels simulated motion');
assert.equal(e['enable-motor'].checked,false);
e['enable-motor'].checked=true;e['enable-motor'].onchange();
await e['calibrate'].onclick();await ui.advance(6000);
assert.equal((await ui.state()).position_counts,1163,'calibration returns to center');
assert.equal((await ui.state()).centering,false);
assert.deepEqual((await ui.state()).notes,[580,1740],'calibration preserves notes');
const reloaded=demo();await flush();assert.deepEqual((await reloaded.state()).notes,[580,1740]);
assert.ok(reloaded.e['note-1-go'].disabled,'reload leaves motion disabled');
const blocked=await ui.context.fetch('https://example.com/unexpected');assert.equal(blocked.status,404);
await e['ping'].onclick();assert.match(e['ping-result'].textContent,/PONG/);
e['demo-reset'].onclick();await flush();assert.deepEqual((await ui.state()).notes,[-1,-1]);
console.log('Offline preview passed: actual page preserved; two-note workflow; Stop; centering; persistence; reset; no network fallback.');
