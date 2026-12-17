"""Local UI preview: serves current source files with simulated device responses.
No ESP32 connection, flash, serial access, or hardware commands. Standard library only.
"""
import argparse
import json
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
TICKET = '1234abcd'
LOCK = threading.RLock()

SHELL = '''<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>SlideGuitar UI preview</title>
<style>body{margin:0;background:#dce3e7;font:15px system-ui;color:#172b37}header{padding:12px 18px;background:#fff;border-bottom:1px solid #bdc9cf;display:flex;gap:12px;align-items:center;flex-wrap:wrap}header small{display:block;color:#455b68}button,select{font:inherit;padding:8px;border:1px solid #82949f;border-radius:6px;background:white;cursor:pointer}main{display:flex;justify-content:center;padding:12px}iframe{width:390px;height:calc(100vh - 120px);border:1px solid #aebdc5;background:white;border-radius:10px;max-width:100%}</style></head>
<body><header><div><strong>LOCAL UI PREVIEW — simulated hardware</strong><small>Edit main/setup_page.html or main/strum_panel.js, then Refresh. Nothing connects to the ESP32.</small></div>
<button id="refresh">Refresh</button><button id="phone">Phone width</button><button id="wide">Wide view</button>
<select id="scenario" aria-label="Simulated state"><option value="ready">Ready / taught string</option><option value="untaught">No calibration yet</option><option value="servo_fault">PCA9685 unavailable</option><option value="slide_fault">Slide encoder fault</option></select></header>
<main><iframe id="ui" src="/ui" title="Current instrument UI"></iframe></main>
<script>const frame=document.getElementById('ui');document.getElementById('refresh').onclick=()=>frame.contentWindow.location.reload();document.getElementById('phone').onclick=()=>frame.style.width='390px';document.getElementById('wide').onclick=()=>frame.style.width='100%';document.getElementById('scenario').onchange=async e=>{await fetch('/__preview/scenario',{method:'POST',headers:{'X-Preview-Scenario':e.target.value}});frame.contentWindow.location.reload();};</script></body></html>'''


class Device:
    def __init__(self):
        self.reset('ready')

    def reset(self, scenario):
        self.started = time.monotonic()
        self.music = dict(active=False,mask=0,bpm=120,beats_per_stroke=2,pattern=0,order=0,active_order=0,active_step=0,pick_duration_limit=500,steps=[0]*8,accents=0,delay_ms=30,active_delay_ms=30,last_group_mask=0,strokes=0,duration_ms=250,active_duration_ms=250,alignment_pct=0,active_alignment_pct=0,next_us=0,offset_ms=0,start_us=0,bar_us=4000000,message="Ready for musical plucking.")
        self.access_clients = set()
        self.access_owner = None
        self.access_until = 0
        taught = scenario != 'untaught'
        self.settings = dict(valid=taught, low=[1400, 1600] if taught else [0, 0], high=[0, 0],
                             profile=1, duration_ms=200, dwell_ms=250, pause_ms=500,
                             repeats=5, reverse=0, target=0, travel_min_us=500,
                             travel_max_us=2500, travel_saved=False)
        self.channel = 0
        self.settings['channel'] = 0
        self.servos = [self.settings]
        for channel in range(1, 6):
            self.servos.append(dict(self.settings, channel=channel, low=[0, 0], high=[0, 0], valid=False, travel_saved=False))
        self.servo = dict(channel=0, session=False, phase='off', command_us=0, stroke=0, count=0,
                          available=scenario != 'servo_fault', enabled=False, pending=False,
                          error=264 if scenario == 'servo_fault' else 0,
                          error_name='ESP_ERR_INVALID_RESPONSE' if scenario == 'servo_fault' else 'ESP_OK',
                          error_stage='PCA sleep register' if scenario == 'servo_fault' else 'none',
                          recovering=False, failures=1 if scenario == 'servo_fault' else 0,
                          retries=0, first_error=0, first_error_stage='none', remaining_ms=0, pair_mask=0, pair_ready=False, pair_commands=[0]*6)
        self.pair_plan = None
        self.chord = None
        self.servo.update(chord_active=False,chord_phase='idle',chord_message='Choose a saved chord.')
        self.motor = dict(running=False, faulted=scenario == 'slide_fault', busy=False,
                          direction=0, cooldown_ms=0, encoder_ok=True, position_counts=0,
                          encoder_a=0, encoder_b=1, calibrated=taught and scenario != 'slide_fault',
                          max_counts=2400 if taught else 0, target=0, mode='ready' if taught else 'uncalibrated',
                          error='Encoder stopped changing or did not report movement.' if scenario == 'slide_fault' else '',
                          auto_calibration=False, boot_calibration_ms=0, centering=False,
                          notes=[2200, 1300, 1000, 1800], recoverable=scenario == 'slide_fault',
                          midi_enabled=False, blues_active=False, blues_bar=0, blues_bpm=0,
                          blues_message='Simulated playback ready.', blues_start_us=0, blues_bar_us=0,
                          fault_mode='backing_off', fault_position_valid=False, fault_position=0,
                          servo_test_armed=False, servo_test_active=False, servo_strokes=0, excitation_mode=0)
        self.plan = []
        self.finish = None
        self.loop_values = None
        self.hold_until = 0
        self.lease_until = 0
        self.slide_done = 0
        self.jog_at = 0
        self.cooldown_until = 0

    def stop(self):
        self.music.update(active=False,message="Playback stopped.")
        if self.servo.get('chord_active'):
            self.servo.update(chord_active=False,chord_phase='stopped',chord_message='Sequence stopped.')
        self.chord = None
        self.cooldown_until = time.monotonic()+.5
        self.pair_plan = None
        self.servo.update(pair_mask=0, pair_ready=False, pair_commands=[0]*6)
        self.loop_values = None
        self.plan = []
        self.finish = None
        self.servo.update(session=False, enabled=False, phase='off', remaining_ms=0)
        self.motor.update(running=False, busy=False, direction=0, midi_enabled=False,
                          blues_active=False, servo_test_armed=False, servo_test_active=False)
        self.slide_done = self.jog_at = 0

    @staticmethod
    def pick_limit(steps, accents, bpm):
        if len(steps) != 8 or any(s < 0 or s > 63 for s in steps) or not any(steps) or not 0 <= accents <= 255 or not 40 <= bpm <= 120:
            return 0
        spacing = 8
        for step in range(8):
            for i in range(6):
                if steps[step] & (1 << i):
                    for distance in range(1,9):
                        if steps[(step+distance)%8] & (1 << i):
                            spacing = min(spacing,distance)
                            break
        return min(500,(240000000//bpm)*spacing//8//1000-24)

    def music_rank(self, channel, turn):
        descending = self.music['order'] == 1 or (self.music['order'] == 2 and turn % 2)
        return 5-channel if descending else channel

    def schedule_music(self, now, force=False):
        m = self.music
        if m['pattern'] == 3:
            m['next_us'] = m['start_us'] + m['strokes']*m['bar_us']//8 + m['offset_ms']*1000
            self.music_next = dict(delay=0,duration=m['duration_ms'],alignment=0)
            return
        alignment = m["alignment_pct"] if m["pattern"] == 2 else 0
        delay = m["delay_ms"]
        beat = m["start_us"] + m["strokes"]*m["bar_us"]*m["beats_per_stroke"]//4 + m["offset_ms"]*1000
        first = beat - 5*delay*1000*alignment//100
        def fits(first, delay):
            return m['pattern'] != 2 or not m['strokes'] or all(first+self.music_rank(i,m['strokes'])*delay*1000 >= self.music_ready_at[i] for i in range(6))
        if not fits(first,delay):
            for percent in range(99,-1,-1):
                delay = m['active_delay_ms'] + int((m['delay_ms']-m['active_delay_ms'])*percent/100)
                alignment = m['active_alignment_pct'] + int((m['alignment_pct']-m['active_alignment_pct'])*percent/100)
                first = beat - 5*delay*1000*alignment//100
                if fits(first,delay):
                    break
        if fits(first,delay) and (force or (now < m["next_us"] and first >= now+2000)):
            m["next_us"] = first
            self.music_next = dict(delay=delay, duration=m["duration_ms"], alignment=alignment)

    def tick(self):
        now = time.monotonic()
        self.motor['cooldown_ms'] = max(0,int((self.cooldown_until-now)*1000))
        if self.access_owner and now > self.access_until:
            self.stop()
            self.access_owner = None
        if (self.servo['session'] or (self.music['active'] and self.motor['blues_active'])) and now > self.lease_until:
            self.stop()
        if self.music["active"]:
            musical_now = int((now-self.started)*1e6)
            while musical_now >= self.music["next_us"]:
                self.music["active_delay_ms"] = self.music_next["delay"]
                self.music["active_duration_ms"] = self.music_next["duration"]
                self.music["active_alignment_pct"] = self.music_next["alignment"]
                self.music["active_order"] = int(bool(self.music_rank(0,self.music['strokes'])))
                self.music_ready_at = [self.music['next_us']+self.music_rank(i,self.music['strokes'])*self.music['active_delay_ms']*1000+self.music['active_duration_ms']*1000+24000 for i in range(6)]
                if self.music['pattern'] == 3:
                    self.music['active_step'] = self.music['strokes'] % 8
                    if self.music['accents'] & (1 << self.music['active_step']):
                        self.music['active_duration_ms'] = max(100,self.music['active_duration_ms']*3//4)
                self.music["strokes"] += 1
                self.schedule_music(musical_now, True)
            elapsed = 0 if self.music["strokes"] else -1
            event = self.music["strokes"]-1
            group = (21 if event % 2 == 0 else 42) if self.music["pattern"] == 1 else self.music["mask"]
            if self.music['pattern'] == 3:
                group = self.music['steps'][self.music['active_step']]
            self.music["last_group_mask"] = group if event >= 0 else 0
            self.music["message"] = ("Playing on beats 1 and 3." if self.music["beats_per_stroke"] == 2 else "Playing on beat 1 of each bar.") if elapsed >= 0 else "Preparing arms, then four-beat count-in."
            if elapsed >= 0 and self.music["pattern"] == 1:
                self.music["message"] = "Last stroke: servos " + ("1, 3 and 5." if group == 21 else "2, 4 and 6.")
            if elapsed >= 0 and self.music["pattern"] == 2:
                self.music["message"] = "Strumming 6 to 1." if self.music["active_order"] else "Strumming 1 to 6."
            if elapsed >= 0 and self.music['pattern'] == 3:
                self.music['message'] = 'Playing picking pattern.' if group else 'Rest.'
        if self.pair_plan:
            pair = self.pair_plan
            t = min(1, max(0, (now-pair['at'])/pair['duration']))
            eased = t if pair['preparing'] else t*t*(3-2*t)
            self.servo['pair_commands'] = [round(a+(b-a)*eased) for a,b in zip(pair['from'],pair['to'])]
            if pair['preparing']:
                self.servo['phase'] = 'positioning' if t < 1 else 'holding'
                self.servo['pair_ready'] = now >= pair['at']+pair['duration']+.5
                if now > pair['at']+30:
                    self.stop()
            else:
                self.servo['phase'] = 'sweeping' if t < 1 else 'settling'
                if now >= pair['at']+pair['duration']+.25:
                    if pair.get('continuous'):
                        pair['from'],pair['to'] = pair['to'],pair['from']
                        pair['at'] = now
                        self.servo.update(phase='sweeping',stroke=self.servo['stroke']+1)
                    else:
                        self.pair_plan = None
                        self.servo.update(phase='complete',enabled=False,pair_mask=0,pair_ready=False,command_us=0)
        while self.plan and now >= self.plan[0]['until']:
            step = self.plan.pop(0)
            self.servo['command_us'] = step['end']
        if self.plan:
            step = self.plan[0]
            t = min(1, max(0, (now-step['at']) / max(.001, step['until']-step['at'])))
            if step.get('smooth'):
                t = t*t*(3-2*t)
            self.servo.update(phase=step['phase'], stroke=step['stroke'],
                              command_us=round(step['start']+(step['end']-step['start'])*t))
        elif self.finish:
            if self.finish == 'continuous':
                self.stroke(self.loop_values, 0)
            elif self.finish == 'holding':
                self.servo['phase'] = 'holding'
                self.hold_until = now + 30
            else:
                self.servo.update(phase='complete', enabled=False)
                self.motor['servo_test_active'] = False
            if self.finish != 'continuous':
                self.finish = None
        if self.servo['phase'] == 'holding' and not self.pair_plan:
            self.servo['remaining_ms'] = max(0, int((self.hold_until-now)*1000))
            if now >= self.hold_until:
                self.servo.update(phase='complete', enabled=False)
        if self.slide_done and now >= self.slide_done:
            self.motor.update(position_counts=self.motor['target'], running=False, busy=False,
                              mode='ready', calibrated=True, max_counts=2400)
            self.slide_done = 0
        if self.chord:
            chord = self.chord
            stage = chord['stage']
            if stage == 'move' and not self.slide_done and not self.motor['running']:
                chord.update(stage='settle',due=now+.2)
                self.servo.update(chord_phase='rail settling',chord_message='Rail stopped. Waiting for a quiet position.')
            elif stage == 'settle' and now >= chord['due']:
                starts,ends = chord['starts'],chord['ends']
                self.pair_plan = dict(at=now,duration=.2,preparing=True,**{'from':starts,'to':starts},ends=ends,sweep=chord['duration'])
                self.servo.update(pair_mask=chord['mask'],pair_ready=False,pair_commands=starts,enabled=True,phase='positioning',count=1,stroke=0,chord_phase='preparing pair',chord_message='Moving both arms to their saved Start positions.')
                chord['stage'] = 'prepare'
            elif stage == 'prepare' and self.servo['pair_ready']:
                pair = self.pair_plan
                pair.update(at=now,duration=pair['sweep'],preparing=False,continuous=False,**{'from':pair['to'],'to':pair['ends']})
                self.servo.update(pair_ready=False,phase='sweeping',stroke=1,count=1,chord_phase='strumming',chord_message='Strumming the pair once.')
                chord['stage'] = 'sweep'
            elif stage == 'sweep' and not self.pair_plan:
                self.stop()
                self.servo.update(chord_phase='complete',chord_message='Chord reached. Paired strum complete.')
        if self.jog_at:
            dt = now-self.jog_at
            self.motor['position_counts'] = max(0, min(2400, self.motor['position_counts']+round(dt*700*self.motor['direction'])))
            self.jog_at = now
        self.motor.update(servo_available=self.servo['available'], servo_enabled=self.servo['enabled'],
                          servo_error=self.servo['error'], clock_us=int((now-self.started)*1e6))
        self.motor['busy'] = bool(self.slide_done or self.servo['session'] or self.motor['servo_test_active'] or self.motor['blues_active'])
        if self.motor['blues_active']:
            elapsed = self.motor['clock_us']-self.motor['blues_start_us']
            bar = max(0, elapsed//self.motor['blues_bar_us'])
            self.motor['blues_bar'] = int(bar%12)+1 if elapsed >= 0 else 0
            if elapsed >= 0:
                slot = [0,1,0,3,1,1,0,0,2,1,0,2][int(bar%12)]
                self.motor['target'] = self.motor['position_counts'] = self.motor['notes'][slot]

    def position(self, pulse, duration=200):
        now = time.monotonic()
        start = self.servo['command_us'] if self.servo['enabled'] else pulse
        self.servo['enabled'] = True
        self.plan = [dict(at=now, until=now+duration/1000, start=start, end=pulse, phase='positioning', stroke=0)]
        self.finish = 'holding'
        self.lease_until = now + 1.5

    def stroke(self, values, count):
        a, b, c, d, profile, duration, dwell, pause, repeats, reverse, target = values
        region = [a,b] if target == 0 else [c,d] if target == 1 else [a,b,c,d]
        start, end = sorted([min(region), max(region)], reverse=bool(reverse))
        now = time.monotonic()
        self.plan = []
        at = now
        self.loop_values = values if count == 0 else None
        for index in range(count or 2):
            seconds = duration/1000 if profile else .02
            self.plan.append(dict(at=at, until=at+seconds, start=start, end=end, phase='sweeping', stroke=index+1, smooth=profile == 2))
            at += seconds
            self.plan.append(dict(at=at, until=at+dwell/1000, start=end, end=end, phase='settling', stroke=index+1))
            at += dwell/1000
            if index < (count or 2)-1 or count == 0:
                self.plan.append(dict(at=at, until=at+pause/1000, start=end, end=end, phase='pause', stroke=index+1))
                at += pause/1000
            start, end = end, start
        self.finish = 'continuous' if count == 0 else 'complete'
        self.servo.update(enabled=True, count=count, stroke=1)
        self.lease_until = now+1.5

    def pair_settings(self):
        result = []
        for channel,s in enumerate(self.servos):
            region = s['low'] if s['target'] == 0 else s['high'] if s['target'] == 1 else s['low']+s['high']
            valid = all(s['travel_min_us'] <= p <= s['travel_max_us'] for p in region) and min(region) < max(region)
            start,end = sorted([min(region),max(region)],reverse=bool(s['reverse']))
            result.append(dict(channel=channel,valid=valid,start_us=start,end_us=end,
                               angle_zero_us=s.get('angle_zero_us',500),angle_180_us=s.get('angle_180_us',2500)))
        return result

    def calibration_snapshot(self):
        values = [1, *self.motor['notes']]
        for s in self.servos:
            values += [s['angle_zero_us'], s['angle_180_us']] if s.get('angles_saved') else [0, 0]
            values += [*s['low'], *s['high'], s['profile'], s['duration_ms'], s['dwell_ms'],
                       s['pause_ms'], s['repeats'], s['reverse'], s['target']] if s['valid'] else [0]*11
        data = ','.join(map(str, values))
        hash32 = 2166136261
        for ch in data:
            hash32 = ((hash32 ^ ord(ch))*16777619) & 0xffffffff
        return dict(data=data, revision=f'{hash32:08x}')

    def replace_calibration(self, headers):
        if not self.access_owner or headers.get('X-Control-Token') != self.access_owner:
            raise ValueError('Control expired.')
        if self.motor['busy'] or self.motor['running'] or self.motor['midi_enabled'] or self.servo['session'] or self.servo['enabled'] or self.music['active']:
            raise ValueError('Press Stop all motion, then retry.')
        if headers.get('X-Calibration-Revision') != self.calibration_snapshot()['revision']:
            raise ValueError('Saved calibration changed. Review it again.')
        action = headers.get('X-Calibration-Action')
        if action == 'reset-v1':
            values = [1]+[-1]*4+[0]*78
        elif action == 'restore-v1':
            values = [int(x) for x in headers['X-Calibration-Data'].split(',')]
        else:
            raise ValueError('Invalid action.')
        if len(values) != 83 or values[0] != 1:
            raise ValueError('Invalid configuration.')
        notes = values[1:5]
        maximum = self.motor['max_counts'] if self.motor['calibrated'] else 2147483647
        if any(n < -1 or n > maximum for n in notes):
            raise ValueError('Chord outside travel.')
        updated = []
        for i, s in enumerate(self.servos):
            row = values[5+i*13:18+i*13]
            zero, end, a, b, c, d, profile, duration, dwell, pause, repeats, reverse, target = row
            def pair(x, y):
                return 500 <= x <= 2500 and 500 <= y <= 2500 and x != y
            taught = any(row[2:])
            if (zero or end) and not pair(zero, end):
                raise ValueError('Invalid angle references.')
            if taught:
                if not (0 <= profile <= 2 and 20 <= duration <= 2000 and 100 <= dwell <= 2000 and
                        0 <= pause <= 5000 and 1 <= repeats <= 20 and 0 <= reverse <= 1 and 0 <= target <= 2 and
                        (pair(a,b) or (target == 1 and a == b == 0)) and
                        (pair(c,d) or (target == 0 and c == d == 0)) and
                        (max(a,b) < min(c,d) or max(c,d) < min(a,b))):
                    raise ValueError('Invalid arc.')
            updated.append(dict(s, valid=taught, low=[a,b], high=[c,d], profile=profile,
                duration_ms=duration if taught else 200, dwell_ms=dwell if taught else 250,
                pause_ms=pause if taught else 500, repeats=repeats if taught else 5, reverse=reverse,
                target=target, angles_saved=bool(zero), angle_zero_us=zero or 500, angle_180_us=end or 2500))
        self.servos = updated
        self.settings = updated[self.channel]
        self.motor['notes'] = notes
        return 'OK'

    def get(self, route, headers=None):
        self.tick()
        headers = headers or {}
        token = headers.get("X-Control-Token", "")
        if route == "/access/state":
            return dict(setup=True, paired=token in self.access_clients, owns_control=bool(token and token == self.access_owner), occupied=bool(self.access_owner))
        if route == "/access/code":
            return dict(code="1234abcd")
        if route == '/calibration/data':
            return self.calibration_snapshot()
        if route == '/version':
            return 'Preview'
        if route == '/ping':
            return 'PONG'
        if route == '/url':
            return ''
        if route == '/motor/state':
            return self.motor
        if route == '/music/state':
            return dict(self.music,clock_us=int((time.monotonic()-self.started)*1e6),available=self.servo["available"] and not self.servo["error"])
        if route == '/strum/state':
            return self.servo
        if route == '/strum/pair/settings':
            return dict(servos=self.pair_settings())
        if route == '/strum/settings':
            return self.settings
        if route == '/network/state':
            return dict(station_connected=False, setup_clients_max=2)
        if route == '/midi/state':
            state = dict.fromkeys(['frame_errors','parity_errors','breaks','fifo_overflows','buffer_full','rx_read_errors','tx_write_errors','other_channels','motion_accepted','motion_ignored','rx_messages','rx_bytes','tx_messages','uart_errors','rx_age_ms','tx_age_ms'],0)
            state.update(initialized=True, status=1, motion_enabled=self.motor['midi_enabled'],
                         motion_message='Simulated MIDI status; no Daisy connected.', rx_valid=False, tx_valid=False,
                         position_counts=self.motor['position_counts'], calibrated=self.motor['calibrated'], max_counts=2400)
            return state
        raise ValueError('This endpoint is not simulated.')

    def post(self, route, headers):
        self.tick()
        numbers = lambda name: [int(x) for x in headers[name].split(',')]
        token = headers.get('X-Control-Token', '')
        if route == '/access/session':
            token = token if token in self.access_clients else format(len(self.access_clients)+1, '032x')
            self.access_clients.add(token)
            return dict(token=token)
        if route in ('/access/claim','/access/keepalive','/access/release'):
            if token not in self.access_clients:
                raise ValueError('Browser session expired. Reload the page.')
            if route == '/access/release':
                if self.access_owner == token:
                    self.stop()
                    self.access_owner = None
            else:
                if self.access_owner and self.access_owner != token:
                    raise ValueError('Another browser has control.')
                if route == '/access/keepalive' and self.access_owner != token:
                    raise ValueError('Control lease ended.')
                if self.access_owner != token:
                    self.stop()
                self.access_owner = token
                self.access_until = time.monotonic()+3
            return self.get('/access/state', headers)
        if route == '/calibration/data':
            return self.replace_calibration(headers)
        if route.startswith('/strum/') and route != '/strum/select' and headers.get('X-Servo-Channel') != str(self.channel):
            raise ValueError('Servo selection changed. Reload the controls.')
        if route == '/__preview/scenario':
            scenario = headers.get('X-Preview-Scenario', 'ready')
            if scenario not in ('ready','untaught','servo_fault','slide_fault'):
                raise ValueError('Unknown preview scenario')
            self.reset(scenario)
        elif route == '/strum/select':
            channel = int(headers.get('X-Servo-Channel', '-1'))
            if channel not in range(6):
                raise ValueError('Select servo 1 through 6')
            self.stop()
            self.channel = channel
            self.settings = self.servos[channel]
            self.servo['channel'] = channel
            return self.settings
        elif route == '/motor/stop':
            self.stop()
            self.access_owner = None
        elif route.endswith('/arm') and route in ('/strum/arm','/motor/arm','/servo/arm'):
            if route == '/motor/arm':
                if time.monotonic() < self.cooldown_until or self.motor['busy'] or self.motor['faulted']:
                    raise ValueError('Rail cooldown or motion prevents arming.')
                return dict(ticket=TICKET)
            self.stop()
            if route == '/strum/arm':
                if not self.servo['available']:
                    raise ValueError('Simulated PCA9685 is unavailable. Use Retry or change the preview scenario.')
                self.servo['session'] = True
                self.lease_until = time.monotonic()+1.5
            if route == '/servo/arm':
                self.motor['servo_test_armed'] = True
            return dict(ticket=TICKET)
        elif route in ('/strum/keepalive','/blues/keepalive'):
            self.lease_until = time.monotonic()+1.5
        elif route == '/music/alignment':
            alignment = int(headers.get('X-Music-Alignment', '-1'))
            if not self.music['active'] or self.music['pattern'] != 2 or headers.get('X-Strum-Ticket') != TICKET or not 0 <= alignment <= 100:
                raise ValueError('No active sequential playback or invalid alignment.')
            self.music['alignment_pct'] = alignment
            self.schedule_music(int((time.monotonic()-self.started)*1e6))
        elif route == '/music/duration':
            duration_ms = int(headers.get('X-Music-Duration', '-1'))
            if not self.music['active'] or headers.get('X-Strum-Ticket') != TICKET or not 100 <= duration_ms <= 500:
                raise ValueError('No active playback or invalid sweep time.')
            if self.music['pattern'] == 3 and duration_ms > self.music['pick_duration_limit']:
                raise ValueError('Shorten sweep time before the next repeated note.')
            self.music['duration_ms'] = duration_ms
            self.schedule_music(int((time.monotonic()-self.started)*1e6))
        elif route == '/music/delay':
            delay_ms = int(headers.get('X-Music-Delay', '-1'))
            if not self.music['active'] or self.music['pattern'] != 2 or headers.get('X-Strum-Ticket') != TICKET or not 0 <= delay_ms <= 80:
                raise ValueError('No active sequential playback or invalid delay.')
            self.music['delay_ms'] = delay_ms
            self.schedule_music(int((time.monotonic()-self.started)*1e6))
        elif route == '/music/start' or (route == '/blues/start' and headers.get('X-Excitation-Mode') == 'pattern'):
            combined = route == '/blues/start'
            if combined:
                if headers.get('X-Servo-Confirmed') != '1' or not self.servo['available']:
                    raise ValueError('Check the servo driver and confirm the selected arcs.')
                bpm = int(headers['X-Blues-BPM'])
                mask,pattern,duration,encoded_offset,beats,order,delay_ms,alignment,accents,*steps = numbers('X-Blues-Pattern')
                if len(steps) != 8:
                    raise ValueError('Expected eight steps.')
            else:
                mask,bpm,duration,encoded_offset = numbers('X-Music-Config')
                beats = int(headers.get('X-Music-Beats', '4'))
                pattern = int(headers.get('X-Music-Pattern', '0'))
                order = int(headers.get('X-Music-Order', '0'))
                alignment = int(headers.get('X-Music-Alignment', '0'))
                delay_ms = int(headers.get('X-Music-Delay', '30'))
                steps = numbers('X-Music-Steps') if pattern == 3 else [0]*8
                accents = int(headers.get('X-Music-Accents','0')) if pattern == 3 else 0
            if order not in (0,1,2):
                raise ValueError('Choose a string order.')
            if not 0 <= alignment <= 100:
                raise ValueError('Choose alignment from 0 to 100%.')
            if not 0 <= delay_ms <= 80:
                raise ValueError('Choose a string delay from 0 to 80 ms.')
            if pattern not in (0,1,2,3) or (pattern in (1,2) and mask != 63):
                raise ValueError('This pattern requires all six servos.')
            if beats not in (2,4):
                raise ValueError('Choose two or four beats per stroke.')
            if not (combined or self.servo['session']) or not 1 <= mask <= 63 or not 40 <= bpm <= 120 or not 100 <= duration <= 500 or not 0 <= encoded_offset <= 1000:
                raise ValueError('Invalid musical playback settings.')
            if any(not s['valid'] for i,s in enumerate(self.pair_settings()) if mask & (1 << i)):
                raise ValueError('Save each selected arc first.')
            pick_limit = self.pick_limit(steps,accents,bpm) if pattern == 3 else 500
            used = 0
            for step in steps:
                used |= step
            if pattern == 3 and (not pick_limit or used != mask or duration > pick_limit):
                raise ValueError('Choose valid picking steps and a shorter sweep.')
            period = int(240e6/bpm)
            self.music.update(active=True,mask=mask,bpm=bpm,beats_per_stroke=beats,pattern=pattern,order=order,active_order=0,active_step=0,pick_duration_limit=pick_limit,steps=steps,accents=accents,alignment_pct=alignment,active_alignment_pct=alignment if pattern==2 else 0,delay_ms=delay_ms,active_delay_ms=delay_ms,last_group_mask=0,duration_ms=duration,active_duration_ms=duration,offset_ms=encoded_offset-500,strokes=0,bar_us=period,start_us=int((time.monotonic()-self.started)*1e6)+period+period//4)
            if combined:
                self.motor.update(blues_active=True, blues_bpm=bpm, blues_bar=0,
                                  blues_bar_us=period, blues_start_us=self.music['start_us'])
                self.lease_until = time.monotonic()+1.5
            self.music_ready_at = [0]*6
            self.schedule_music(int((time.monotonic()-self.started)*1e6), True)
            self.servo.update(enabled=True)
        elif route == '/strum/chord':
            mask,duration = numbers('X-Pair-Config')
            slot = int(headers['X-Note-Slot'])-1
            saved = self.pair_settings()
            if self.servo['session'] or not self.motor['calibrated'] or self.motor['faulted'] or self.motor['busy'] or slot not in range(4):
                raise ValueError('Calibrate the rail and wait for it to stop first.')
            target = self.motor['notes'][slot]
            if (not 1 <= mask <= 63 or mask.bit_count() != 2) or not 20 <= duration <= 2000 or not 0 <= target <= self.motor['max_counts'] or any(not s['valid'] for i,s in enumerate(saved) if mask & (1 << i)):
                raise ValueError('Save the selected chord and both servo arcs first.')
            starts = [s['start_us'] if mask & (1 << i) else 0 for i,s in enumerate(saved)]
            ends = [s['end_us'] if mask & (1 << i) else 0 for i,s in enumerate(saved)]
            self.chord = dict(stage='move',mask=mask,duration=duration/1000,starts=starts,ends=ends)
            self.motor.update(running=True,busy=True,target=target,mode='moving_to_target')
            self.slide_done = time.monotonic()+.8
            self.servo.update(session=True,chord_active=True,chord_phase='moving rail',chord_message='Moving to the saved chord. Servo outputs are off.')
            self.lease_until = time.monotonic()+1.5
            return dict(ticket=TICKET)
        elif route == '/strum/pair/prepare':
            mask,duration = numbers('X-Pair-Config')
            saved = self.pair_settings()
            if not self.servo['session'] or (not 1 <= mask <= 63 or mask.bit_count() != 2) or not 20 <= duration <= 2000 or any(not s['valid'] for i,s in enumerate(saved) if mask & (1 << i)):
                raise ValueError('Save both arcs and enable servo controls first.')
            now = time.monotonic()
            starts = [s['start_us'] if mask & (1 << i) else 0 for i,s in enumerate(saved)]
            ends = [s['end_us'] if mask & (1 << i) else 0 for i,s in enumerate(saved)]
            self.plan = []
            self.finish = None
            self.loop_values = None
            self.pair_plan = dict(at=now,duration=.2,preparing=True,**{'from':starts,'to':starts},ends=ends,sweep=duration/1000)
            self.servo.update(pair_mask=mask,pair_ready=False,pair_commands=starts,enabled=True,phase='positioning',count=1,stroke=0)
            self.lease_until = now+1.5
        elif route == '/strum/pair/start':
            if not self.pair_plan or not self.servo['pair_ready']:
                raise ValueError('Prepare both and wait for settling first.')
            count = int(headers.get('X-Strum-Count','1'))
            if count not in (0,1):
                raise ValueError('Use one sweep or zero for continuous.')
            pair = self.pair_plan
            pair.update(at=time.monotonic(),duration=pair['sweep'],preparing=False,continuous=count == 0,**{'from':pair['to'],'to':pair['ends']})
            self.servo.update(pair_ready=False,phase='sweeping',stroke=1,count=count)
            self.lease_until = time.monotonic()+1.5
        elif route == '/strum/position':
            pulse, duration, profile = numbers('X-Strum-Position')
            if not self.settings['travel_min_us'] <= pulse <= self.settings['travel_max_us']:
                raise ValueError('Target outside saved travel')
            self.position(pulse, duration)
        elif route == '/strum/nudge':
            amount, positive, explore = numbers('X-Strum-Nudge')
            pulse = self.servo['command_us'] + (amount if positive else -amount)
            if amount not in (5,25) or not 500 <= pulse <= 2500 or (not explore and not self.settings['travel_min_us'] <= pulse <= self.settings['travel_max_us']):
                raise ValueError('Nudge outside allowed travel')
            self.position(pulse)
        elif route == '/strum/angles':
            zero, half_turn = numbers('X-Servo-Angles')
            if not (500 <= zero <= 2500 and 500 <= half_turn <= 2500 and zero != half_turn):
                raise ValueError('Invalid angle references')
            self.stop()
            self.settings.update(angle_zero_us=zero, angle_180_us=half_turn, angles_saved=True)
            return self.settings
        elif route == '/strum/travel':
            low, high = numbers('X-Servo-Travel')
            if not 500 <= low < high <= 2500:
                raise ValueError('Invalid travel limits')
            self.stop()
            self.settings.update(travel_min_us=low, travel_max_us=high, travel_saved=True)
            return self.settings
        elif route in ('/strum/save','/strum/start'):
            values = numbers('X-Strum-Config')
            if len(values) != 11:
                raise ValueError('Expected 11 settings')
            if route.endswith('/save'):
                self.stop()
                self.settings.update(low=values[:2], high=values[2:4], valid=True)
                for key, value in zip(['profile','duration_ms','dwell_ms','pause_ms','repeats','reverse','target'],values[4:]):
                    self.settings[key] = value
                return self.settings
            count = int(headers['X-Strum-Count'])
            if not 0 <= count <= 20:
                raise ValueError('Use 1–20 strokes or zero for continuous')
            self.stroke(values, count)
        elif route == '/servo/retry':
            self.stop()
            self.servo.update(available=True, error=0, error_name='ESP_OK', error_stage='none')
        elif route == '/calibration/disable':
            self.stop()
            self.motor['auto_calibration'] = False
        elif route == '/motor/recover':
            self.stop()
            self.motor.update(faulted=False, error='', recoverable=False, mode='uncalibrated', calibrated=False)
        elif route == '/calibration/start':
            self.stop()
            self.motor.update(auto_calibration=True, mode='finding_max', busy=True, target=0)
            self.slide_done = time.monotonic()+2
        elif route == '/motor/hold':
            self.motor.update(running=True, direction=int(headers['X-Motor-Direction']))
            self.jog_at = time.monotonic()
        elif route in ('/position','/notes/move'):
            target = int(headers['X-Target-Position']) if route == '/position' else self.motor['notes'][int(headers['X-Note-Slot'])-1]
            self.motor.update(target=target, busy=True, mode='moving_to_target')
            self.slide_done = time.monotonic()+.5
        elif route == '/notes/save':
            self.motor['notes'][int(headers['X-Note-Slot'])-1] = self.motor['position_counts']
            return dict(notes=self.motor['notes'])
        elif route == '/midi/enable':
            self.motor['midi_enabled'] = True
        elif route == '/blues/start':
            bpm = int(headers['X-Blues-BPM'])
            self.motor.update(blues_active=True, blues_bpm=bpm, blues_bar=0,
                              blues_bar_us=int(240e6/bpm), blues_start_us=self.motor['clock_us']+int(240e6/bpm))
        elif route == '/servo/test':
            self.motor.update(servo_test_armed=False, servo_test_active=True)
            self.position(int(headers['X-Servo-B']), 1000)
            self.finish = 'complete'
        else:
            raise ValueError('This action is not simulated. Firmware updates are unavailable in the preview.')
        return 'OK'


DEVICE = Device()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, value, content_type='application/json', status=200):
        if isinstance(value, (dict, list)):
            value = json.dumps(value)
        body = value.encode('utf-8')
        self.send_response(status)
        self.send_header('Content-Type', content_type+'; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Security-Policy', "default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; connect-src 'self'; frame-ancestors 'self'; form-action 'self'; base-uri 'self'")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass

    def do_GET(self):
        route = urlsplit(self.path).path
        if route == '/':
            return self.reply(SHELL, 'text/html')
        if route in ('/ui','/setup_page.html'):
            return self.reply((ROOT/'main/setup_page.html').read_text(encoding='utf-8'), 'text/html')
        if route == '/access.js':
            return self.reply((ROOT/'main/shared_access.js').read_text(encoding='utf-8'), 'text/javascript')
        if route == '/calibration.js':
            return self.reply((ROOT/'main/calibration_panel.js').read_text(encoding='utf-8'), 'text/javascript')
        if route == '/music.js':
            return self.reply((ROOT/'main/music_panel.js').read_text(encoding='utf-8'), 'text/javascript')
        if route == '/strum.js':
            return self.reply((ROOT/'main/strum_panel.js').read_text(encoding='utf-8'), 'text/javascript')
        with LOCK:
            try:
                self.reply(DEVICE.get(route, self.headers))
            except ValueError as error:
                self.reply(str(error), 'text/plain', 404)

    def do_POST(self):
        # No network proxy, file write, serial port or firmware-upload path exists here.
        with LOCK:
            try:
                self.reply(DEVICE.post(urlsplit(self.path).path, self.headers))
            except (ValueError, KeyError, IndexError, TypeError) as error:
                self.reply(str(error), 'text/plain', 400)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8765)
    args = parser.parse_args()
    server = ThreadingHTTPServer(('127.0.0.1', args.port), Handler)
    print(f'UI preview: http://127.0.0.1:{server.server_port}', flush=True)
    print('Simulated hardware only. Edit the source files, then refresh. Ctrl+C stops the preview.', flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == '__main__':
    main()
