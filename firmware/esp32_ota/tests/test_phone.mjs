import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const html = fs.readFileSync(new URL('../main/setup_page.html', import.meta.url), 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(m => m[1]);
assert.equal(new Set(ids).size, ids.length, 'all element ids are unique');
assert.match(html, /aria-labelledby="notes-title"[\s\S]*?<\/section>\s*<section class="card" aria-labelledby="motor-title">/, 'chords immediately precede motor controls');
assert.ok(html.indexOf('id="enable-motor"') < html.indexOf('id="note-1-go"'), 'enable control precedes chord buttons');
assert.match(html, /<details class="card" id="tuning-settings">/, 'save controls are outside the main playing area');
assert.match(html, /\.stop-dock \{ position: fixed;/, 'Stop remains visible while scrolling');
assert.equal(ids.filter(id=>id==='stop').length,1);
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
    if(url==='/version')return response('1.0.14');
    if(url==='/url')return response('');
    if(url==='/motor/state'){if(fixture.failState)throw Error('Disconnected');return response(JSON.stringify(state));}
    if(url==='/motor/arm'){if(fixture.armWait)await fixture.armWait;return response('{"ticket":"1234abcd"}');}
    if(url==='/motor/stop'){state.running=false;state.busy=false;state.blues_active=false;return response('OK');}
    if(url==='/motor/recover'){state.faulted=false;state.recoverable=false;state.error='';return response('OK');}
    if(url==='/blues/start'){state.blues_active=true;state.busy=true;state.blues_bar=0;return response('OK');}
    if(url==='/blues/keepalive')return response('OK');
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
const state={running:false,faulted:false,busy:false,cooldown_ms:0,encoder_ok:true,encoder_a:0,encoder_b:0,position_counts:580,calibrated:false,max_counts:2327,target:1163,mode:'ready',error:'',auto_calibration:true,boot_calibration_ms:0,centering:false,notes:[-1,-1,-1],recoverable:false,blues_active:false,blues_bar:0,blues_bpm:60};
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
assert.deepEqual(state.notes,[580,1740,-1]);
state.mode="finding_max";state.calibrated=false;state.busy=true;state.target=2327;await ui.refresh();
assert.ok(e['note-1-go'].disabled && e['note-1-save'].disabled);
assert.match(e['calibration-message'].textContent,/measuring travel/);
state.mode='ready';state.calibrated=true;state.busy=false;state.position_counts=2327;await ui.refresh();
assert.match(e['calibration-message'].textContent,/finishes at the far limit/);
assert.equal(e['note-1-go'].disabled,false,'chords available immediately after successful calibration');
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
await e['stop'].onclick();release();await moving;
assert.equal(ui.calls.filter(c=>c.url==='/notes/move').length,before,'Stop cancels delayed arming');
ui.fixture.armWait=null;e['enable-motor'].checked=true;e['enable-motor'].onchange();await ui.refresh();
ui.fixture.armWait=new Promise(r=>{release=r;});const hiddenMove=e['note-1-go'].onclick();await flush();
ui.document.hidden=true;ui.hooks.pagehide();await flush();release();await hiddenMove;
assert.equal(ui.calls.filter(c=>c.url==='/notes/move').length,before,'page exit cancels delayed arming');
ui.document.hidden=false;ui.fixture.armWait=null;ui.fixture.failState=true;await ui.refresh();
assert.ok(e['note-1-go'].disabled && e['note-1-save'].disabled && !e['enable-motor'].checked);
ui.fixture.failState=false;state.max_counts=2327;state.calibrated=true;await ui.refresh();
state.position_counts=2000;await e['note-3-save'].onclick();assert.equal(state.notes[2],2000);
e['enable-motor'].checked=true;e['enable-motor'].onchange();e['blues-bpm'].value='60';
assert.equal(e['play-blues'].disabled,false);await e['play-blues'].onclick();
assert.ok(state.blues_active && e['note-3-go'].disabled && e['note-3-save'].disabled);
state.blues_bar=2;await ui.refresh();assert.match(e['blues-message'].textContent,/Bar 2 of 12.*IV$/);
state.blues_bar=12;await ui.refresh();assert.match(e['blues-message'].textContent,/Bar 12 of 12.*V$/);
state.blues_bar=1;await ui.refresh();assert.match(e['blues-message'].textContent,/Looping.*Bar 1 of 12.*I$/);
assert.ok(state.blues_active && e['play-blues'].disabled,'wrap stays active without another Play request');
assert.ok(ui.calls.some(c=>c.url==='/blues/keepalive'));
await e['stop'].onclick();assert.equal(state.blues_active,false);assert.equal(ui.run('playback'),null);
e['enable-motor'].checked=true;e['enable-motor'].onchange();await ui.refresh();
ui.fixture.armWait=new Promise(r=>{release=r;});
const playing=e['play-blues'].onclick();await flush();
const started=ui.calls.filter(c=>c.url==='/blues/start').length;
await e['stop'].onclick();release();await playing;
assert.equal(ui.calls.filter(c=>c.url==='/blues/start').length,started,'Stop cancels delayed playback start');
ui.fixture.armWait=null;state.calibrated=false;state.faulted=true;state.recoverable=true;state.busy=false;state.fault_position_valid=true;state.fault_position=1200;state.target=1163;await ui.refresh();
assert.equal(e['recovery-panel'].hidden,false);
assert.match(e['fault-detail'].textContent,/Stopped at 1200.*target 1163.*difference 37/);
assert.match(e['chord-readiness'].textContent,/Clear the motion fault/);
assert.equal(e['recover'].disabled,false);assert.ok(e['note-1-go'].disabled);
const movementPosts=ui.calls.filter(c=>/\/arm|\/move|\/start|\/hold/.test(c.url)).length;
await e['recover'].onclick();assert.equal(state.calibrated,false);assert.equal(state.faulted,false);
assert.equal(ui.calls.filter(c=>/\/arm|\/move|\/start|\/hold/.test(c.url)).length,movementPosts,'Recovery never sends a movement command');
assert.ok(!e['enable-motor'].checked && e['note-1-go'].disabled);
assert.equal(e['recovery-panel'].hidden,true);
assert.match(e['chord-readiness'].textContent,/Enable controls.*Calibrate travel/);
assert.match(e['calibration-message'].textContent,/Calibration needed/);
const beforeEnabling=ui.calls.filter(c=>c.options.method==='POST').length;
e['enable-motor'].checked=true;e['enable-motor'].onchange();
assert.equal(e['calibrate'].disabled,false,'recovery leads to an available calibration action');
assert.equal(e['note-1-go'].disabled,true,'clearing fault does not pretend calibration succeeded');
assert.equal(ui.calls.filter(c=>c.options.method==='POST').length,beforeEnabling,'enabling controls never starts movement');
// A measured positioning miss retains calibration and needs no full-travel reset.
state.calibrated=true;state.faulted=true;state.recoverable=true;state.position_counts=1160;
state.fault_position=1160;state.target=1201;state.error='Stopped more than 30 counts from target.';
await ui.refresh();
assert.match(e['chord-readiness'].textContent,/Clear the positioning error/);
assert.match(e['recovery-hint'].textContent,/Calibration and saved chords are kept/);
assert.match(e['calibration-message'].textContent,/Calibration is still valid/);
const beforeClear=ui.calls.filter(c=>/\/arm|\/move|\/start|\/hold/.test(c.url)).length;
const savedNotes=[...state.notes];
await e['recover'].onclick();
assert.equal(state.calibrated,true);assert.equal(state.faulted,false);assert.deepEqual(state.notes,savedNotes);
assert.ok(!e['enable-motor'].checked && e['note-1-go'].disabled);
assert.equal(ui.calls.filter(c=>/\/arm|\/move|\/start|\/hold/.test(c.url)).length,beforeClear,'clearing a miss never retries automatically');
e['enable-motor'].checked=true;e['enable-motor'].onchange();
assert.equal(e['note-1-go'].disabled,false,'retry enabled without recalibration');
assert.equal(e['play-blues'].disabled,false,'blues may be explicitly restarted without recalibration');
await e['note-1-go'].onclick();assert.equal(state.target,state.notes[0]);
state.running=false;state.busy=false;state.position_counts=-17;await ui.refresh();
assert.equal(e['note-1-save'].disabled,false);assert.match(e['note-1-save'].textContent,/save endpoint 0/);
state.position_counts=-100;await ui.refresh();assert.ok(e['note-1-save'].disabled);
console.log('Phone: save/replace, range guards, reload, endpoint calibration, recovery instructions, errors and cancellation checks passed.');
