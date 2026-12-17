'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const html = fs.readFileSync(path.join(__dirname, '../main/setup_page.html'), 'utf8');
const scripts = [...html.matchAll(/<script\b[^>]*>([\s\S]*?)<\/script>/gi)].map(match => match[1]);

// Unlike a permissive DOM fake, the real browser cannot find elements below a running script.
for (const match of html.matchAll(/<script\b[^>]*>([\s\S]*?)<\/script>/gi)) {
  const prefix = html.slice(0, match.index);
  for (const lookup of match[1].matchAll(/document\.getElementById\('([^']+)'\)/g))
    assert.ok(prefix.includes('id="' + lookup[1] + '"'), 'Element must precede its script: ' + lookup[1]);
}

function deferred() {
  let resolve;
  const promise = new Promise(done => { resolve = done; });
  return {promise, resolve};
}

async function page() {
  const elements = new Map();
  function element(id) {
    if (!elements.has(id)) elements.set(id, {
      id, checked: false, disabled: false, hidden: false, open: true,
      value: id === 'blues-bpm' ? '60' : ['backing-mode', 'excitation-mode'].includes(id) ? 'off' : id === 'servo-a' ? '1450' : id === 'servo-b' ? '1550' : '35',
      textContent: '', dataset: {}, style: {}, listeners: {},
      classList: {add() {}, remove() {}, toggle() {}},
      addEventListener(type, callback) { this.listeners[type] = callback; },
      setAttribute() {}, removeAttribute() {}, hasPointerCapture() { return false; },
      getBoundingClientRect() { return {left: 0, top: 0, right: 100, bottom: 100}; },
    });
    return elements.get(id);
  }
  const state = {midi_enabled: false, running: false, faulted: false, busy: false,
    cooldown_ms: 0, encoder_ok: true, calibrated: true, max_counts: 2300, position_counts: 1000,
    target: 1000, encoder_a: 0, encoder_b: 1, mode: 'ready', auto_calibration: false,
    boot_calibration_ms: 0, notes: [1000, 1200, 1400, 1600], blues_active: false,
    recoverable: false, clock_us: 1000000, blues_start_us: 0, blues_bar_us: 0};
  const calls = [], gates = new Map();
  const document = {hidden: false, getElementById: element,
    addEventListener() {}, querySelectorAll() { return []; }};
  const context = vm.createContext({document, window: {addEventListener() {}},
    performance: {now: () => 1000}, console, AbortController, Event,
    setInterval: () => 1, clearInterval() {}, setTimeout: () => 1, clearTimeout() {},
    fetch: async (url, options = {}) => {
      calls.push({url, method: options.method || 'GET', headers: options.headers});
      if (url === '/midi/enable') state.midi_enabled = true;
      if (url === '/servo/arm') { state.running=false; state.busy=true; state.midi_enabled=false; state.blues_active=false; state.servo_test_armed=true; }
      if (url === '/servo/test') { state.servo_test_armed=false; state.servo_test_active=true; }
      if (url === '/motor/stop') { state.servo_test_armed=false; state.servo_test_active=false; state.midi_enabled = false; state.running = false; state.busy = false; state.blues_active = false; }
      if (gates.has(url)) await gates.get(url).promise;
      if (url === '/blues/start') state.blues_active = true;
      const data = url === '/motor/state' ? state :
        url === '/music/state' ? {available:true,active:state.blues_active,clock_us:1000000,bar_us:2000000,start_us:3500000} :
        url === '/strum/pair/settings' ? {servos:Array.from({length:6},()=>({valid:true,start_us:1200,end_us:1500,angle_zero_us:500,angle_180_us:2500}))} : (url === '/motor/arm' || url === '/servo/arm') ? {ticket: '0000002a'}
        : url === '/midi/state' ? {initialized: true, status: 1, motion_enabled: state.midi_enabled,
          motion_message: 'Test status', frame_errors: 17, parity_errors: 2,
          breaks: 3, fifo_overflows: 4, buffer_full: 5, rx_read_errors: 6, tx_write_errors: 7,
          rx_preview: '224 104 7', other_channels: 8, motion_accepted: 9, motion_ignored: 10,
          rx_valid: true, rx_value: 1000, target_valid: true, target_counts: 1000, rx_age_ms: 10,
          tx_valid: true, tx_value: 1000, position_counts: 1000, calibrated: true, max_counts: 2300,
          tx_age_ms: 10, rx_messages: 1, rx_bytes: 3, tx_messages: 1, uart_errors: 44}
        : url === '/version' ? '1.0.21' : url === '/url' ? '' : 'OK';
      const text = typeof data === 'string' ? data : JSON.stringify(data);
      return {ok: true, status: 200, text: async () => text, json: async () => data};
    }});
  for (const script of scripts) vm.runInContext(script, context);
  for (let i = 0; i < 20; ++i) await Promise.resolve();
  const execute = code => vm.runInContext(code, context);
  execute('enableMotor.checked = true; updateMotorButtons();');
  assert.equal(element('midi-enable').disabled, false);
  return {context, execute, calls, gates, element, state};
}

(async () => {
  let p = await page();
  {
    const b=await page(), e=b.element;
    b.state.servo_available=true;
    await b.execute('refreshMotorState()');
    for(const [id,v] of Object.entries({pattern:2,bpm:60,order:2,delay:30,alignment:50,beats:2,duration:250,offset:0,volume:30}))
      e('music-'+id).value=String(v);
    e('blues-bpm').value='120';
    e('blues-pattern').appendChild=node=>{e('blues-pattern').editor=node;};
    vm.runInContext(fs.readFileSync(path.join(__dirname,'../main/music_panel.js'),'utf8'),b.context);
    b.execute('excitationMode.value="pattern"; excitationMode.onchange()');
    await new Promise(r=>setImmediate(r));
    assert.equal(e('blues-pattern').editor,e('pattern-editor'));
    assert.equal(e('blues-confirm').hidden,false);
    assert.equal(e('play-blues').disabled,true);
    assert.match(e('blues-message').textContent,/Confirm/);
    b.execute('servoConfirmed.checked=true;servoConfirmed.onchange()');
    assert.equal(e('play-blues').disabled,false);
    await b.execute('playBlues.onclick()');
    const req=b.calls.find(c=>c.url==='/blues/start');
    assert.equal(req.headers['X-Blues-BPM'],'120');
    assert.equal(req.headers['X-Excitation-Mode'],'pattern');
    assert.equal(req.headers['X-Servo-Confirmed'],'1');
    assert.match(req.headers['X-Blues-Pattern'],/^63,2,250,500,2,2,30,50,/);
    assert.equal(b.calls.some(c=>c.url==='/music/start'),false);
    assert.equal(b.context.window.bluesTimingToken(),'0000002a');
    await b.execute('stop.onclick()');
    assert.equal(b.context.window.bluesTimingToken(),null);
    // Switch away from the one-channel bench path without reusing its confirmation.
    await b.execute('refreshMotorState()');
    b.execute('enableMotor.checked=true;updateMotorButtons()');
    e('standalone-pattern').appendChild=()=>{};
    b.execute('excitationMode.value="servo"; excitationMode.onchange(); servoConfirmed.checked=true; servoConfirmed.onchange()');
    assert.match(e('play-blues').textContent,/one servo only/);
    e('music-beats').value='4';
    e('music-pattern').dispatchEvent=event=>e('music-pattern').listeners[event.type]();
    b.calls.length=0;
    e('blues-alternate').onclick();
    await new Promise(r=>setImmediate(r));
    assert.equal(e('excitation-mode').value,'pattern');
    assert.equal(e('servo-confirmed').checked,false);
    assert.equal(e('play-blues').disabled,true);
    assert.match(e('play-blues').textContent,/alternate 1–3–5/);
    assert.equal(b.calls.some(c=>c.method==='POST'),false);
    b.execute('servoConfirmed.checked=true; servoConfirmed.onchange()');
    assert.equal(e('play-blues').disabled,false);
    await b.execute('playBlues.onclick()');
    const alternate=b.calls.find(c=>c.url==='/blues/start');
    assert.equal(alternate.headers['X-Excitation-Mode'],'pattern');
    assert.match(alternate.headers['X-Blues-Pattern'],/^63,1,250,500,2,/);
    assert.equal(alternate.headers['X-Servo-A'],undefined);
    assert.equal(e('blues-alternate').disabled,true);
    await b.execute('stop.onclick()');
  }
  await p.execute('midiEnable.onclick()');
  assert.deepEqual(p.calls.filter(call => call.method === 'POST').map(call => call.url), ['/motor/stop', '/motor/arm', '/midi/enable']);
  assert.equal(p.element('forward').disabled, true);
  assert.equal(p.element('note-1-go').disabled, true);
  assert.equal(p.element('midi-enable').disabled, true);
  await p.element('midi-panel').listeners.toggle();
  assert.match(p.element('midi-health').textContent, /MIDI movement enabled/);
  assert.match(p.element('midi-errors').textContent, /framing: 17/);
  assert.match(p.element('midi-errors').textContent, /TX write: 7/);
  assert.match(p.element('midi-bytes').textContent, /decimal.*224 104 7/);
  assert.equal(p.element('midi-rx').textContent, '1000 encoder counts');
  assert.equal(p.element('midi-tx').textContent, '1000 encoder counts');
  const postsBeforeHide = p.calls.filter(call => call.method === 'POST').length;
  p.execute('leavePage()');
  assert.equal(p.calls.filter(call => call.method === 'POST').length, postsBeforeHide);
  assert.equal(p.state.midi_enabled, true);
  await p.execute('phoneMode.onclick()');
  assert.equal(p.state.midi_enabled, false);
  assert.equal(p.element('enable-motor').checked, false);

  // Stop while waiting for an arm response must cancel the later enable request.
  p = await page();
  let gate = deferred(); p.gates.set('/motor/arm', gate);
  let pendingEnable = p.execute('midiEnable.onclick()');
  await p.execute('stop.onclick()');
  gate.resolve(); await pendingEnable;
  assert.equal(p.calls.filter(call => call.url === '/midi/enable').length, 0);

  // Stop while the enable response is delayed must leave the server disabled.
  p = await page();
  gate = deferred(); p.gates.set('/midi/enable', gate);
  pendingEnable = p.execute('midiEnable.onclick()');
  for (let i = 0; i < 60; ++i) await Promise.resolve();
  assert.equal(p.state.midi_enabled, true);
  await p.execute('stop.onclick()');
  gate.resolve(); await pendingEnable;
  assert.equal(p.state.midi_enabled, false);
  assert.ok(p.calls.filter(call => call.url === '/motor/stop').length >= 2);
  p = await page();
  p.state.running = p.state.busy = p.state.blues_active = true;
  await p.execute('refreshMotorState()');
  assert.equal(p.element('midi-enable').disabled, false);
  await p.execute('midiEnable.onclick()');
  assert.equal(p.state.midi_enabled, true);
  assert.equal(p.state.running, false);
  assert.equal(p.state.blues_active, false);
  assert.equal(p.calls.filter(call => call.method === 'POST')[0].url, '/motor/stop');
  p = await page();
  assert.equal(p.element('excitation-mode').value, 'off');
  p.state.servo_available = true;
  await p.execute('refreshMotorState()');
  p.execute('excitationMode.value = "servo"; excitationMode.onchange()');
  assert.equal(p.element('servo-test').disabled, true, 'motor enable does not arm the servo test');
  p.execute('enableServoTest.checked = true; enableServoTest.onchange()');
  assert.equal(p.element('servo-test').disabled, false);
  assert.equal(p.element('play-blues').disabled, true);
  p.execute('servoConfirmed.checked = true; servoConfirmed.onchange()');
  assert.equal(p.element('play-blues').disabled, false);
  p.execute('servoA.value = "499"; servoA.oninput()');
  assert.equal(p.element('servo-confirmed').checked, false);
  assert.equal(p.element('servo-test').disabled, true);
  p.execute('servoA.value = "1450"; servoA.oninput(); servoConfirmed.checked = true; servoConfirmed.onchange()');
  await p.execute('playBlues.onclick()');
  const request = p.calls.find(c => c.url === '/blues/start');
  assert.equal(request.headers['X-Excitation-Mode'], 'servo');
  assert.equal(request.headers['X-Servo-A'], '1450');
  assert.equal(request.headers['X-Servo-B'], '1550');
  assert.equal(request.headers['X-Servo-Confirmed'], '1');
  p = await page(); p.state.servo_available = true; await p.execute('refreshMotorState()');
  p.execute('excitationMode.value = "servo"; excitationMode.onchange()');
  p.execute('enableServoTest.checked = true; enableServoTest.onchange()');
  gate = deferred(); p.gates.set('/servo/arm', gate);
  const pendingTest = p.execute('servoTest.onclick()');
  await p.execute('stop.onclick()'); gate.resolve(); await pendingTest;
  assert.equal(p.calls.filter(c => c.url === '/servo/test').length, 0);
  p = await page();
  p.execute('excitationMode.value = "ebow"; excitationMode.onchange()');
  assert.equal(p.element('play-blues').disabled, false);
  assert.match(p.element('excitation-status').textContent, /manually powered/);
  // The independent panel works with motor enable off, missing encoder and a slide fault.
  p = await page();
  Object.assign(p.state, {servo_available:true, encoder_ok:false, calibrated:false, faulted:true,
    error:'Encoder unavailable', busy:true, boot_calibration_ms:4000});
  p.execute('enableMotor.checked = false');
  await p.execute('refreshMotorState()');
  assert.equal(p.element('servo-settings').hidden, false);
  assert.equal(p.element('servo-test').disabled, true);
  assert.match(p.element('servo-test-status').textContent, /Servo is clear/);
  p.execute('enableServoTest.checked = true; enableServoTest.onchange()');
  assert.equal(p.element('servo-test').disabled, false, 'slide and encoder faults cannot block a servo-only test');
  assert.equal(p.element('calibrate').disabled, true);
  assert.equal(p.element('forward').disabled, true);
  await p.execute('servoTest.onclick()');
  const bench = p.calls.find(c=>c.url==='/servo/test');
  assert.equal(bench.headers['X-Servo-Ticket'], '0000002a');
  assert.equal(bench.headers['X-Motor-Ticket'], undefined);
  assert.equal(p.calls.filter(c=>c.url==='/motor/arm').length, 0);
  assert.equal(p.element('enable-motor').checked, false);
  assert.equal(p.element('servo-test').disabled, true, 'repeat waits until the one-shot finishes');
  assert.match(p.element('servo-test-status').textContent, /test running/);
  p.state.servo_test_active=false; p.state.busy=false;
  await p.execute('refreshMotorState()');
  assert.equal(p.element('servo-test').disabled, false);
  p.state.servo_available=false; await p.execute('refreshMotorState()');
  assert.equal(p.element('servo-test').disabled, true);
  assert.match(p.element('servo-test-status').textContent, /Servo unavailable/);
  p.state.servo_available=true; await p.execute('refreshMotorState()');
  p.execute('servoB.value = servoA.value; servoB.oninput()');
  assert.equal(p.element('servo-test').disabled, true);
  assert.match(p.element('servo-test-status').textContent, /two different/);
  p.execute('servoB.value = "1550"; servoB.oninput(); document.hidden = true; updateMotorButtons()');
  assert.equal(p.element('servo-test').disabled, true);
  p.execute('document.hidden = false; updateMotorButtons()');
  await p.execute('stop.onclick()');
  assert.equal(p.element('enable-servo-test').checked, false);
  // A delayed start response after Stop cannot leave bench output active.
  p = await page(); p.state.servo_available=true; await p.execute('refreshMotorState()');
  p.execute('enableServoTest.checked = true; enableServoTest.onchange()');
  gate = deferred(); p.gates.set('/servo/test', gate);
  const startingTest = p.execute('servoTest.onclick()');
  for (let i=0;i<60;++i) await Promise.resolve();
  assert.equal(p.state.servo_test_active, true);
  await p.execute('stop.onclick()'); gate.resolve(); await startingTest;
  assert.equal(p.state.servo_test_active, false);
  console.log('Servo phone tests passed: independent bench controls with missing encoder/slide faults, readiness reasons, endpoint validation and Stop during delayed arm/start.');
  console.log('MIDI phone tests passed: enable, exclusive controls, diagnostics, Stop and delayed-response cancellation.');
})().catch(error => { console.error(error); process.exitCode = 1; });
