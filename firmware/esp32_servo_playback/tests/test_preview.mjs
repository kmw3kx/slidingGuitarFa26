import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const file = process.argv[2];
assert.ok(file, 'Provide the generated preview HTML path');
const html = fs.readFileSync(file, 'utf8');
const scripts = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m => m[1]);
const real = [...fs.readFileSync(new URL('../main/setup_page.html', import.meta.url), 'utf8').matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m => m[1]);
assert.equal(scripts.length, 3);
assert.deepEqual(scripts.slice(1).map(s=>s.replaceAll('\r\n','\n')),real.map(s=>s.replaceAll('\r\n','\n')));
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
    classList:{add(){},remove(){},toggle(){}}, setAttribute(){},addEventListener(t,f){this.handlers[t]=f;},
    setPointerCapture(){},hasPointerCapture(){return false;},releasePointerCapture(){},closest(){return details;}
  }]));
  elements['blues-bpm'].value='60'; // HTML input default in the simulated DOM.
  const document = {hidden:false,getElementById(id){assert.ok(elements[id],id);return elements[id];},
    querySelector(){return {firstChild:{textContent:''}};},addEventListener(){}};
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
assert.deepEqual((await ui.state()).notes,[580,1740,-1,-1]);
await e['note-1-go'].onclick();await ui.advance(3000);assert.equal((await ui.state()).position_counts,580);
await e['note-2-go'].onclick();await ui.advance(100);await e['stop'].onclick();
const stopped=(await ui.state()).position_counts;await ui.advance(2000);
assert.equal((await ui.state()).position_counts,stopped,'Stop cancels simulated motion');
assert.equal(e['enable-motor'].checked,false);
e['enable-motor'].checked=true;e['enable-motor'].onchange();
await e['calibrate'].onclick();await ui.advance(6000);
assert.equal((await ui.state()).position_counts,2327,'calibration finishes at the far endpoint');
assert.equal((await ui.state()).centering,false);
assert.deepEqual((await ui.state()).notes,[580,1740,-1,-1],'calibration preserves notes');
const reloaded=demo();await flush();assert.deepEqual((await reloaded.state()).notes,[580,1740,-1,-1]);
assert.ok(reloaded.e['note-1-go'].disabled,'reload leaves motion disabled');
const blocked=await ui.context.fetch('https://example.com/unexpected');assert.equal(blocked.status,404);
await e['ping'].onclick();assert.match(e['ping-result'].textContent,/PONG/);
e['demo-reset'].onclick();await flush();assert.deepEqual((await ui.state()).notes,[-1,-1,-1,-1]);
e['enable-motor'].checked=true;e['enable-motor'].onchange();
await moveTo(580);await e['note-1-save'].onclick();
await moveTo(1740);await e['note-2-save'].onclick();
await moveTo(2000);await e['note-3-save'].onclick();
assert.deepEqual((await ui.state()).notes,[580,1740,2000,-1]);
assert.ok(e['play-blues'].disabled);assert.match(e['blues-message'].textContent,/Save ♭III/);
await moveTo(900);await e['note-4-save'].onclick();
assert.deepEqual((await ui.state()).notes,[580,1740,2000,900]);
assert.equal(e['play-blues'].disabled,false);
const fourReloaded=demo();await flush();
assert.deepEqual((await fourReloaded.state()).notes,[580,1740,2000,900]);
e['blues-bpm'].value='60';await e['play-blues'].onclick();
assert.ok((await ui.state()).blues_active);
// Keep the simulated phone present through more than two complete choruses.
let entered=0,lastBar=0;
for(let elapsed=0;elapsed<115000 && entered<25;elapsed+=100) {
  await vm.runInContext('renewBlues(playback)',ui.context);
  await ui.advance(100);
  const looping=await ui.state();assert.ok(looping.blues_active);
  if(looping.blues_bar!==lastBar) {
    lastBar=looping.blues_bar;++entered;
    assert.equal(lastBar,(entered-1)%12+1);
    assert.equal(looping.target,looping.notes[[0,1,0,3,1,1,0,0,2,1,0,2][lastBar-1]]);
  }
}
assert.equal(entered,25);assert.equal((await ui.state()).blues_bar,1);
await ui.refresh();assert.match(e['blues-message'].textContent,/Looping.*Bar 1 of 12.*I$/);
await e['stop'].onclick();assert.equal((await ui.state()).blues_active,false,'Stop cancels a repeated chorus');
await ui.advance(3000);assert.equal((await ui.state()).blues_active,false,'stopped loop stays stopped');
e['enable-motor'].checked=true;e['enable-motor'].onchange();await ui.refresh();
await e['play-blues'].onclick();assert.ok((await ui.state()).blues_active);
await ui.advance(1600);assert.equal((await ui.state()).blues_active,false,'demo also expires without contact renewals');
await e['stop'].onclick(); await ui.advance(600); await ui.refresh();
e['enable-motor'].checked=true; e['enable-motor'].onchange();
await e['midi-enable'].onclick();
assert.equal((await ui.state()).midi_enabled,true,'preview can enter MIDI mode');
e['midi-panel'].open=true; await e['midi-panel'].handlers.toggle();
assert.match(e['midi-health'].textContent,/Ready.*MIDI movement enabled/);
assert.ok(e['note-1-go'].disabled && e['play-blues'].disabled);
await e['phone-mode'].onclick();
assert.equal((await ui.state()).midi_enabled,false,'Phone returns to stopped phone control');
console.log('Offline preview passed: actual page preserved; four-chord storage; Stop; far-end calibration; persistence; reset; no network fallback.');
