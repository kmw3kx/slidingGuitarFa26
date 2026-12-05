import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const html = fs.readFileSync(new URL('../main/setup_page.html', import.meta.url), 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(m => m[1]);
assert.equal(new Set(ids).size, ids.length, 'all element ids are unique');
const flush = async () => { for (let i=0;i<4;i++) await new Promise(r => setImmediate(r)); };
function page(state) {
  const elements = Object.fromEntries(ids.map(id => [id, {id, disabled: true, checked: false, value: '', textContent: '', dataset: {}, handlers: {}, classList: {add(){},remove(){}},
    addEventListener(type, fn){this.handlers[type]=fn;},setPointerCapture(){},hasPointerCapture(){return false;},releasePointerCapture(){}}]));
  const document = {hidden:false,getElementById(id){assert.ok(elements[id], 'missing element '+id);return elements[id];},addEventListener(){}};
  const calls=[];const hooks={};const window={addEventListener(type,fn){hooks[type]=fn;}};
  const fixture = {state,failState:false,failSave:false,armWait:null};
  const response = (text,ok=true)=>({ok,text:async()=>text});
  const fetch = async (url,options={}) => {
    calls.push({url,options});
    if(url==='/version')return response('1.0.7');
    if(url==='/url')return response('');
    if(url==='/motor/state'){if(fixture.failState)throw Error('Disconnected');return response(JSON.stringify(state));}
    if(url==='/motor/arm'){if(fixture.armWait)await fixture.armWait;return response('{"ticket":"1234abcd"}');}
    if(url==='/motor/stop'){state.running=false;state.busy=false;return response('OK');}
    if(url==='/notes/save'){
      if(fixture.failSave)return response('Storage failed',false);
      const slot=Number(options.headers['X-Note-Slot']);state.notes[slot-1]=state.position_counts;
      return response(JSON.stringify({slot,position:state.position_counts}));
    }
    if(url==='/notes/move'){
      const slot=Number(options.headers['X-Note-Slot']);
      state.target=state.notes[slot-1];state.running=true;state.busy=true;
      return response('OK');
    }
    throw Error('Unexpected request '+url);
  };
  const context=vm.createContext({document,window,fetch,AbortController,performance,setTimeout:()=>1,clearTimeout(){},setInterval(){}});
  vm.runInContext(script,context);
  return {elements,calls,fixture,hooks,document,run:code=>vm.runInContext(code,context),refresh:()=>vm.runInContext('refreshMotorState()',context)};
}
const state={running:false,faulted:false,busy:false,cooldown_ms:0,encoder_ok:true,encoder_a:0,encoder_b:0,position_counts:580,calibrated:false,max_counts:2327,target:1163,mode:'ready',error:'',auto_calibration:true,boot_calibration_ms:0,centering:false,notes:[-1,-1]};
const ui=page(state);await flush();const e=ui.elements;
assert.equal(ui.calls.filter(c=>c.options.method==='POST').length,0,'loading page never moves or saves');
assert.ok(e['note-1-go'].disabled && e['note-1-save'].disabled,'uncalibrated notes disabled');
state.calibrated=true;await ui.refresh();assert.equal(e['note-1-save'].disabled,false);
assert.equal(e['note-1-go'].disabled,true,'empty note cannot move');
await e['note-1-save'].onclick();assert.equal(state.notes[0],580);assert.match(e['notes-message'].textContent,/saved at 580/);
assert.ok(e['note-1-go'].disabled,'saving does not enable motor');
e['enable-motor'].checked=true;e['enable-motor'].onchange();
assert.equal(e['note-1-go'].disabled,false);assert.equal(e['note-2-go'].disabled,true);
await e['note-1-go'].onclick();const move=ui.calls.find(c=>c.url==='/notes/move');
assert.equal(move.options.headers['X-Note-Slot'],'1');assert.equal(move.options.headers['X-Motor-Ticket'],'1234abcd');
assert.ok(e['note-1-save'].disabled && e['note-2-go'].disabled,'motion locks note changes');
state.running=false;state.busy=false;state.position_counts=1740;await ui.refresh();await e['note-2-save'].onclick();
assert.deepEqual(state.notes,[580,1740]);
state.centering=true;state.busy=true;state.target=1163;await ui.refresh();
assert.ok(e['note-1-go'].disabled && e['note-1-save'].disabled);
assert.match(e['calibration-message'].textContent,/Returning to the middle: 1163/);
state.centering=false;state.busy=false;state.position_counts=500;state.max_counts=850;await ui.refresh();
assert.ok(e['note-2-go'].disabled);assert.match(e['note-2-position'].textContent,/outside this calibration/);
assert.equal(state.notes[1],1740,'out-of-range preset is preserved, not silently rescaled');
await e['note-2-save'].onclick();assert.equal(state.notes[1],500);assert.equal(e['note-2-go'].disabled,false);
const restored=page(state);await flush();assert.match(restored.elements['note-2-position'].textContent,/500 counts/);
assert.ok(restored.elements['note-2-go'].disabled,'reloading never automatically arms motor');
ui.fixture.failSave=true;state.position_counts=600;await e['note-1-save'].onclick();
assert.equal(state.notes[0],580);assert.match(e['notes-message'].textContent,/Could not save/);ui.fixture.failSave=false;
let release;ui.fixture.armWait=new Promise(r=>{release=r;});
const moving=e['note-1-go'].onclick();await flush();const before=ui.calls.filter(c=>c.url==='/notes/move').length;
await e['note-2-go'].onclick();assert.equal(ui.calls.filter(c=>c.url==='/notes/move').length,before,'second tap cannot queue a move');
await e['stop-notes'].onclick();release();await moving;
assert.equal(ui.calls.filter(c=>c.url==='/notes/move').length,before,'Stop cancels delayed arming');
ui.fixture.armWait=null;e['enable-motor'].checked=true;e['enable-motor'].onchange();await ui.refresh();
ui.fixture.armWait=new Promise(r=>{release=r;});const hiddenMove=e['note-1-go'].onclick();await flush();
ui.document.hidden=true;ui.hooks.pagehide();await flush();release();await hiddenMove;
assert.equal(ui.calls.filter(c=>c.url==='/notes/move').length,before,'page exit cancels delayed arming');
ui.document.hidden=false;ui.fixture.armWait=null;ui.fixture.failState=true;await ui.refresh();
assert.ok(e['note-1-go'].disabled && e['note-1-save'].disabled && !e['enable-motor'].checked);
console.log('Phone: save/replace, range guards, reload, centering, errors and cancellation checks passed.');
