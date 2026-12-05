/* Offline preview only. Replaces every fetch; never contacts hardware. */
(() => {
  'use strict';
  const storageKey = 'slideguitar-offline-preview-v1';
  let saved = {notes: [-1, -1], auto: false};
  try {
    const value = JSON.parse(localStorage.getItem(storageKey));
    if (value && Array.isArray(value.notes) && value.notes.length === 2 &&
        value.notes.every(n => Number.isInteger(n) && n >= -1 && n <= 2327)) {
      saved = {notes: value.notes, auto: value.auto === true};
    }
  } catch (_) { /* Storage can be unavailable for local files. */ }
  const state = {
    running: false, faulted: false, busy: false, cooldown_ms: 0,
    encoder_ok: true, encoder_a: 0, encoder_b: 0, position_counts: 1163,
    calibrated: true, max_counts: 2327, target: 1163, mode: 'ready', error: '',
    auto_calibration: saved.auto, boot_calibration_ms: 0, centering: false,
    notes: [...saved.notes]
  };
  let motion = null, sequence = [], arm = '', ticketCounter = 0, lease = 0;
  const persist = () => {
    try {
      localStorage.setItem(storageKey, JSON.stringify({notes: state.notes, auto: state.auto_calibration}));
      document.getElementById('demo-storage').textContent = 'Demo notes are saved in this browser only.';
    } catch (_) {
      document.getElementById('demo-storage').textContent = 'Browser storage unavailable; demo notes will reset when the page closes.';
    }
  };
  const stop = () => {
    motion = null; sequence = []; arm = ''; state.running = false;
    state.busy = false; state.centering = false; state.mode = 'ready';
  };
  const startTarget = (target, mode = 'moving_to_target', centering = false) => {
    state.target = target; state.busy = true; state.running = true;
    state.mode = mode; state.centering = centering; motion = {target};
  };
  const nextLeg = () => {
    const leg = sequence.shift();
    if (!leg) { stop(); return; }
    if (leg.centering) state.calibrated = true;
    startTarget(leg.target, leg.mode, !!leg.centering);
  };
  const calibrate = () => {
    stop(); state.faulted = false; state.error = ''; state.calibrated = false;
    state.auto_calibration = true; persist();
    sequence = [
      {target: 0, mode: 'finding_zero'},
      {target: 2327, mode: 'finding_max'},
      {target: 1163, mode: 'moving_to_target', centering: true}
    ];
    nextLeg();
  };
  setInterval(() => {
    if (!motion) return;
    if ('direction' in motion) {
      if (performance.now() > lease) { stop(); return; }
      state.position_counts = Math.max(0, Math.min(2327, state.position_counts + motion.direction * 55));
    } else {
      const delta = motion.target - state.position_counts;
      state.position_counts += Math.sign(delta) * Math.min(55, Math.abs(delta));
      if (state.position_counts === motion.target) nextLeg();
    }
    state.encoder_a = state.position_counts & 1;
    state.encoder_b = (state.position_counts >> 1) & 1;
  }, 50);
  const response = (body, status = 200) => new Response(typeof body === 'string' ? body : JSON.stringify(body), {
    status, headers: {'Content-Type': typeof body === 'string' ? 'text/plain' : 'application/json'}
  });
  const idle = () => !state.running && !state.busy && !state.faulted;
  const requireTicket = headers => {
    const valid = arm && headers.get('X-Motor-Ticket') === arm;
    arm = ''; return valid;
  };
  window.fetch = async (path, options = {}) => {
    if (options.signal && options.signal.aborted) throw new DOMException('Aborted', 'AbortError');
    const method = (options.method || 'GET').toUpperCase();
    const headers = new Headers(options.headers || {});
    // Deliberately no fallback to the browser's real fetch, for any URL.
    if (method === 'GET') {
      if (path === '/version') return response('__DEMO_VERSION__ — OFFLINE DEMO');
      if (path === '/ping') return response('PONG');
      if (path === '/url') return response('https://example.invalid:8443/esp32_ota.bin');
      if (path === '/motor/state') return response(state);
      return response('Offline preview: request not available.', 404);
    }
    if (method !== 'POST' || headers.get('X-Setup-Request') !== '1') return response('Invalid demo request.', 400);
    if (path === '/motor/stop') { stop(); return response('Stopped.'); }
    if (path === '/url') return response('Firmware downloads are unavailable in this offline demo.', 409);
    if (path === '/motor/arm') {
      if (!idle()) return response('Wait for motion to finish.', 409);
      arm = (++ticketCounter).toString(16).padStart(8, '0');
      return response({ticket: arm});
    }
    if (path === '/motor/hold') {
      const direction = Number(headers.get('X-Motor-Direction'));
      if (!arm || headers.get('X-Motor-Ticket') !== arm || ![1,-1].includes(direction)) return response('Hold cancelled.', 409);
      motion = {direction}; lease = performance.now() + 350;
      state.running = true; return response('Hold accepted.');
    }
    if (path === '/calibration/disable') {
      stop(); state.auto_calibration = false; persist(); return response('Startup calibration disabled.');
    }
    if (path === '/calibration/start') {
      if (!idle() || !requireTicket(headers)) return response('Enable the controls and try again.', 409);
      calibrate(); return response('Demo calibration started.');
    }
    if (path === '/notes/save') {
      const slot = Number(headers.get('X-Note-Slot'));
      if (!idle() || !state.calibrated || ![1,2].includes(slot)) return response('Calibrate and stop before saving.', 409);
      state.notes[slot - 1] = state.position_counts; arm = ''; persist();
      return response({slot, position: state.position_counts});
    }
    if (path === '/notes/move' || path === '/position') {
      if (!idle() || !state.calibrated || !requireTicket(headers)) return response('Calibrate and enable the controls first.', 409);
      const slot = Number(headers.get('X-Note-Slot'));
      if (path === '/notes/move' && ![1,2].includes(slot)) return response('Invalid note.', 400);
      const target = path === '/notes/move' ? state.notes[slot - 1] : Number(headers.get('X-Target-Position'));
      if (!Number.isInteger(target) || target < 0 || target > state.max_counts) return response('Position outside the calibrated range.', 400);
      startTarget(target); return response('Demo move accepted.');
    }
    return response('Offline preview: request not available.', 404);
  };
  window.addEventListener('DOMContentLoaded', () => {
    document.querySelector('body > p.hint').textContent = 'Offline preview of the actual phone controls. No Wi-Fi connection or ESP32 needed.';
    const settings = document.getElementById('settings').closest('details');
    settings.hidden = true;
    document.getElementById('demo-reset').onclick = () => {
      stop(); state.position_counts = 1163; state.target = 1163;
      state.calibrated = true; state.notes = [-1,-1]; state.auto_calibration = false;
      state.faulted = false; state.error = ''; persist();
      document.getElementById('enable-motor').checked = false;
      refreshMotorState();
      document.getElementById('notes-message').textContent = 'Demo reset. Both notes are empty.';
    };
    persist();
  });
})();
