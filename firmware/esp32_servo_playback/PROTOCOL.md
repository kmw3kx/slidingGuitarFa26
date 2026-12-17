## Combined blues in 1.0.57-dev

POST /blues/start with the motor ticket, blues BPM, X-Excitation-Mode set to pattern and X-Servo-Confirmed set to 1. X-Blues-Pattern carries 17 unsigned decimal fields in order, separated by commas. These are the servo mask, pattern, sweep ms, offset ms plus 500, beats, order, delay ms, alignment percent, accent mask and eight step masks. The ESP32 reads saved arcs for selected channels. Use /blues/keepalive for the entire session. For timing edits pass the active blues ticket as X-Strum-Ticket to the existing /music/delay, /music/alignment or /music/duration endpoint. Observe /music/state for events and /motor/state for chord changes. The legacy single-servo stroke counter excludes scheduled pattern events.

## Rail drive in 1.0.55-dev

Optional X-Slide on /motor/arm carries three decimal values separated by commas. The fields are drive limit (10-80), musical flag (0 or 1), and chord slot (1-4, or 0 for the loop). The ticket snapshots this selection. The loop chooses slots from the progression. The note request still supplies the actual destination. Omission uses fixed 80% drive.

Optional X-Calibration-Percent on /calibration/start selects 10-80 for both legs. Omission uses 80. The boot_cal byte stores 0 when disabled, 1 for legacy enabled at 80%, or the requested percentage. The motor state includes calibration_percent. Starting a calibration enables startup calibration. Firmware updates disable startup calibration.

## Manual jogging in 1.0.54-dev

Every POST to /motor/hold requires X-Jog-Percent (decimal 10 through 100), X-Motor-Direction and X-Motor-Ticket. The initial request fixes direction and duty. A changed value cannot renew the lease. Release and re-arm for a different setting. Reload older control pages after upgrading.

## 1.0.48 picking mode

`X-Music-Pattern: 3` selects eight straight half-beat steps per four-beat bar. Require `X-Music-Steps` with eight comma-separated masks (0–63), `X-Music-Accents` with a bitmask (0–255), and X-Music-Config's mask equal to the nonempty union of those steps. Other modes retain their headers and behavior. Beat frequency, string delay/alignment and numeric order do not apply to picking. Global signed timing offset still applies; the backing clock is unchanged.

Event n deadline is `start_us + n*bar_us/8 + offset_ms*1000`. Each channel has independent crossing parity that does not reset at bar boundaries. Empty masks are rests; multi-bit masks start together. All used channels remain enabled to hold endpoints.

`/music/state` adds `active_step` (0–7) and `pick_duration_limit`. The limit is the shortest cyclic repeat spacing across all used strings, converted to ms, minus 24 ms, capped at 500. Invalid or oversized start/live durations are rejected. UI rounds down to a 10 ms slider step. Accented events use max(100, duration*3/4) and report that actual command in `active_duration_ms`. No new endpoint, NVS format, rail movement or lease behavior.

Numeric order 0/1 still means 1→6 / 6→1. Their pitch labels were corrected: 1 is high, 6 is low. No saved hardware direction was changed.

## 1.0.47 string order

Optional `X-Music-Order` on `POST /music/start`: 0 = repeat low-to-high (default), 1 = repeat high-to-low, 2 = alternate, starting low-to-high. Values outside 0–2 are rejected. Order applies only to sequential pattern 2 and is fixed for the session. No new write endpoint is needed. `/music/state` adds `order` and `active_order` (0 ascending or 1 descending for the most recent event).

In the .46 timing formula below, replace channel index `i` with its rank: ascending `i`, descending `5-i`. Alternating uses ascending rank on even event indices, descending on odd. Target endpoints still follow each arm's crossing parity, independently of rank. Queued commands retain their timestamps and target endpoints.

The next event is checked against every channel's last scheduled start plus duration plus 24 ms for the 20 ms planner cadence. If requested live timing would reverse an arm too soon, interpolate delay/alignment toward the request in integer percentage steps until all starts fit; retry the full request at the following event. Fixed settings always fit within the supported ranges. Requested and active fields distinguish pending/transitioning values. Late edits remain deferred, and the backing clock never shifts.

## 1.0.46 musical alignment

`X-Music-Alignment` is optional on `/music/start` (default 0) and required on new `POST /music/alignment`: integer 0-100. The live endpoint requires the owner and valid unexpired `X-Strum-Ticket`, and sequential playback. `/music/state` adds requested `alignment_pct` and current `active_alignment_pct`.

For event n and channel i, commanded start = `start_us + n*bar_us*beats_per_stroke/4 + offset_ms*1000 - 5*delay_ms*1000*alignment_pct/100 + i*delay_ms*1000`. Other patterns ignore alignment. Live timing settings are separate from current plans and the committed next-event settings. The next deadline may change only while still future and at least 2 ms from the update; otherwise requested settings wait for the following event. There are no catch-up starts. Each queued arm starts only after its own previous sweep is holding. No NVS changes or lease extension occur.

## 1.0.45 live sweep duration

`POST /music/duration` requires normal control ownership, setup marker, `X-Strum-Ticket` and integer `X-Music-Duration` (100-500 ms). An active transport in any pattern and a matching unexpired servo session are required. Accepted requests update `duration_ms` only; `active_duration_ms` snapshots it at the next musical event, alongside delay. Both fields are returned by `/music/state`. No PWM writes, clock resets, lease renewals or NVS writes occur in this endpoint. Existing `/music/delay` remains compatible. The UI serializes both endpoints and coalesces repeated edits per parameter.

## 1.0.44 live musical delay

`POST /music/delay` requires the normal setup marker/control ownership plus `X-Strum-Ticket` and `X-Music-Delay` (0-80 ms). Only an active sequential transport with an unexpired matching servo session accepts updates. An update changes requested `delay_ms` without writing PWM, retiming current plans, extending the lease or restarting playback. At the next strum, the controller snapshots `delay_ms` into `active_delay_ms`; both appear in `/music/state`. Subsequent valid edits replace the requested value. No NVS writes occur.

## 1.0.43 sequential musical pattern

`POST /music/start` accepts `X-Music-Pattern: 2` for fixed six-servo sequential starts; mask must be 63 and every arc valid. Optional `X-Music-Delay` is an integer 0-80 ms, default 30 when absent. Existing pattern 0 (together) and 1 (alternating trios) ignore delay. `/music/state` includes `delay_ms`. Sequence event n schedules channel i at `start_us + n * bar_us * beats_per_stroke / 4 + offset_ms*1000 + i*delay_ms*1000`. The mask stays 63; waiting arms hold position. Direction reverses on each event; ordering stays ascending. Stop/lease loss cancels every future start. Old callers can omit the new header.

## .42: alternating groups

`X-Music-Pattern` is optional: 0 (default) moves all selected servos together; 1 requires mask 63 and alternates masks 21 (servos 1/3/5) and 42 (servos 2/4/6). Each group reverses on its own next turn. `/music/state` adds `pattern` and `last_group_mask` (0 until the first event). The PWM enabled mask remains 63 throughout alternating playback so the waiting trio holds and OE is not blanked between groups. Existing beat deadlines, count-in, offset, Stop, and leases are unchanged.

The page defaults to 120 BPM and Every 2 beats. Requests omitting `X-Music-Beats` retain the legacy four-beat default; old clients also default to together mode.

## .41: six channels and strum frequency

Servo channel indices are 0–5; selection masks are 1–63. Individual arcs retain pair0/pair1/pair2 and angles0/angles1/angles2 storage; new servos use pair3–5 and angles3–5. Missing arcs stay untaught. Pair endpoints accept exactly two set bits among these six channels. `/strum/pair/settings` returns six entries, `/strum/state` returns six `pair_commands`.

`POST /music/start` retains the four values in `X-Music-Config` and adds optional `X-Music-Beats: 2` or `4` (default 4 for older clients). `/music/state` includes `beats_per_stroke`. The 4-beat bar and audio/count-in clock remain unchanged; each stroke deadline is start + stroke_index × bar_us × beats_per_stroke / 4 + offset. No accumulated timer drift or rail dependency.

# Daisy position interface - combined 1.0.21

## Units and routing

MIDI pitch-bend payloads are direct encoder counts, not fractions of travel or musical pitch. Request 1000 means target 1000. Measured position 1121 reports 1121. Valid requests are 0 through the calibrated maximum; that maximum must fit 0..16383. Invalid coordinates stop and disable MIDI, without scaling or clamping.

| Link | MIDI channel | Meaning |
| --- | --- | --- |
| Computer to Daisy USB | 3 | Requested encoder counts |
| Daisy to ESP32 UART | 1 | Same requested counts |
| ESP32 to Daisy UART | 1 | Measured encoder counts |
| Daisy to computer USB | 2 | Same measured counts |

Use `MidiDebug_counts.pd` and export `NotchedPassthru_counts.pd` with the supplied abstraction and board configuration. These patches subtract 8192 before signed bendout objects; enter ordinary positive counts in the controls. Channel-1 data on the computer can be an echoed request; channel 2 is actual feedback.

Direct 3.3 V UART, 31250 baud, 8N1: Daisy D13/PB6 TX to ESP32 GPIO16 RX, ESP32 GPIO17 TX to Daisy D14/PB7 RX, common ground. This is not a DIN MIDI electrical interface.

## Requests and feedback

Select MIDI on the phone, wait for MIDI mode, then send a fresh complete message once. Enabling discards queued UART bytes and partial parser state. Data received in Phone mode is diagnostic only. Duplicate targets do not restart an active move; a deliberate repeat is accepted again once ready. During movement, a new target replaces one pending destination; the current move settles before the newest pending move starts. There is no song FIFO or immediate retargeting.

No target heartbeat or acknowledgement handshake is required. An accepted move may finish even if no more messages arrive. Existing bounded-motion timeouts still apply. This is not guaranteed delivery: inspect UART errors and measured position when checking arrival.

ESP32 sends changed position up to 50 Hz plus a 500 ms idle refresh. Daisy's feedback change filter suppresses identical idle refreshes before they reach the computer. Feedback pauses before calibration, during faults, or outside calibrated travel. ESP32 also sends channel-1 CC119: 0 unavailable, 1 ready, 2 moving, 3 settling, 127 fault. The matched Daisy patch does not relay this CC to the computer; use the phone for status. Neither CC nor position is a request-specific acknowledgement. Position tolerance remains the working demo tolerance of about 30 counts, not exact equality.

## Ownership

Only the selected mode requests motion. Stop and Phone stop first, clear pending targets and return Phone mode. Switching to MIDI stops the phone action first and requires usable calibration. A UART error or actual motion fault disables MIDI. Phone disconnect stops Phone actions but leaves MIDI active. There is no separate MIDI remote-stop message yet.

## Angle references

GET /strum/settings also returns angle_zero_us, angle_180_us, and angles_saved. POST /strum/angles with X-Servo-Angles: zero_us,half_turn_us accepts two distinct integer pulses in 500–2500 µs, in either order. It uses the same request/ownership protections as other mutations, stops motion, and commits schema 1 to strum_tuning/angles0 before publishing. Failure leaves the previous mapping active. Neither save nor restore moves the servo or alters usable travel/string regions.

The page converts an angle to round(zero_us + angle / 180 * (half_turn_us - zero_us)); motion endpoints remain pulse commands on the wire. Existing clients without angle fields use the nominal 500/2500 defaults. A 0°/180° reference labels commanded coordinates and does not measure mechanical travel.


## Paired sweep (.32)

GET /strum/pair/settings returns three servo records with channel, valid, start_us, end_us, angle_zero_us and angle_180_us. It reads each saved bank without switching the selected individual channel. Missing/out-of-travel arcs are invalid.

POST /strum/pair/prepare takes X-Strum-Ticket and X-Pair-Config: mask,duration_ms. Masks 3, 5, 6 select exactly two of channels 0–2; duration is 20–2000 ms. The page offers 100, 250 and 500 ms. Existing X-Setup-Request, control ownership and X-Servo-Channel checks still apply; the latter identifies the currently selected individual bank, not the pair mask. Preparation snapshots saved arcs, commands each Start and establishes a settling gate.

POST /strum/pair/start takes X-Strum-Ticket, requires settled prepared output, and makes one linear crossing using a shared timestamp/duration. Each channel retains its own endpoints/direction and saved travel bounds. Both outputs turn off after the end dwell. These requests do not alter saved settings.

GET /strum/state adds pair_mask, pair_ready and pair_commands (three commanded pulse widths). pair_ready is a software settling gate, not servo feedback. Global Stop and the existing tuning heartbeat apply to both channels. Pair settings are also readable on diagnostic port 8081; mutations remain absent there.


## Continuous paired sweep (.33)

POST /strum/pair/start additionally accepts X-Strum-Count: 0 for continuous alternating strokes or 1 for one sweep. Omitted count defaults to 1 for older pages. Other counts are invalid. Settled preparation, ownership and tuning-ticket checks remain required. Both planners share a timestamp/duration and reverse after each 250 ms end dwell. Runtime count=0 identifies continuous strumming; stroke advances together. Existing keepalive and global Stop apply. No restart occurs after Stop or connection loss.


## Paired motion profile (.34)

Pair preparation now snapshots profile 2 (smooth easing) for both planners. API fields, duration bounds, count behavior and saved arcs are unchanged. OE stays enabled through normal updates to the same active channel set; Stop, faults and channel changes still gate all outputs.

## .36 saved chord → paired strum

POST /strum/chord requires the normal control ownership headers, X-Motor-Ticket from /motor/arm, X-Note-Slot (1–4), and X-Pair-Config (mask,duration_ms). Masks 3/5/6 select exactly two channels; duration is 20–2000 ms. Saved chord and channel-specific arc/travel records are read before accepting motion. Success returns {"ticket":"xxxxxxxx"}; this consumed rail ticket now identifies the sequence for /strum/keepalive. It cannot replay the move.

The coordinator requires the calibrated, idle, healthy rail and healthy PCA9685. It moves via the existing axis planner, waits for ready plus 200 ms quiet, prepares both starts, waits the existing 500 ms gate, and performs one synchronized eased stroke. There is no continuous chord sequencing. /strum/state includes chord_active, chord_phase and chord_message; phases are idle, moving rail, rail settling, preparing pair, strumming, complete and stopped. Ordinary pair_mask remains zero while the rail moves. Stop/lease loss/fault ends all output; standalone strum commands cannot change this active sequence. Deadline is 15 seconds.

## .37 rail feedback and independent musical timing

GET /motor/state adds position_warning (boolean), correction_attempts (0–4), and velocity_cps (signed filtered encoder counts/second). mode=adjusting_position is busy and may be running; settling between trims remains busy with motor drive off. A residual miss after four moving attempts returns ready with position_warning=true, faulted=false and calibration intact. The next accepted move clears the warning. Lack of encoder movement, timeout and out-of-range travel remain faults.

Existing song playback advances absolute bar deadlines regardless of rail mode. Rail movement consumes only the latest pending chord when ready. Residual position warnings do not cancel or postpone a scheduled strum. Existing timing-overrun and actual hardware-fault stops remain. The .36 /strum/chord endpoint remains an arrival-based single-shot bench action; no chord-cycle endpoint is added.

## .39 independent musical plucking

GET /music/state is available on control and read-only diagnostic servers. It returns active, mask, bpm, strokes, duration_ms, offset_ms, clock_us, start_us, bar_us, available and message. Times are ESP32 monotonic microseconds. The first stroke deadline is start_us + offset_ms*1000; later deadlines add whole bar_us periods. Four beats form a bar. The initial lead-in is five beats (one preparation beat, then four count-in beats).

POST /music/start uses the normal automatic control session, X-Setup-Request: 1, a valid X-Strum-Ticket from /strum/arm, and X-Music-Config: mask,bpm,duration_ms,encoded_offset. Bits 0–2 select servos (mask 1–7), BPM is 40–120, sweep duration 100–500 ms and encoded_offset is signed offset + 500 (0–1000; 500 means no offset). All selected channels need saved valid arcs within the 500–2500 µs command envelope; old saved travel restrictions are ignored. Invalid/conflicting requests are rejected before starting. Saving settings never happens implicitly.

Renew the existing /strum/keepalive lease while running. POST /motor/stop cancels it. The 1.5-second lease, output readiness, driver faults and a 100-ms maximum missed event delay are enforced; missed events are not queued. Control-loop scheduling and the servo planner still have finite sampling periods. Browser audio observes the same start_us/bar_us via /music/state; it does not send per-beat motion requests. No rail outputs or encoder reads occur in this mode, and no rail-ready precondition applies.

### .39 removal of saved travel restrictions

The travel_min_us/travel_max_us compatibility fields report 500/2500 and travel_saved is false. travel0/1/2 NVS records are ignored without deletion; existing arc and angle-reference records are retained. POST /strum/travel now rejects requests with a reload-page explanation. Set Start/End directly (0–180 displayed degrees). Finite number, distinct endpoint and valid pulse checks still apply.

## .40 campus firmware uploads

The station control server on port 8080 now registers GET /firmware/info and POST /firmware/update. Metadata advertises upload_supported and control_session_required. Upload uses the shared ownership guard; the control lock remains held for the stopped update transaction. Diagnostic port 8081 stays read-only and advertises no upload support. The PowerShell client performs Stop → automatic session → claim → one upload with X-Control-Token, then verifies the exact running ELF hash after restart. It does not repeat an unconfirmed upload. Older setup-only uploaders remain compatible.
