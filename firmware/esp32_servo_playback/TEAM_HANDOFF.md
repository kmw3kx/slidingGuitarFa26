> 1.0.52-dev adds configuration backup, restore and reset. It has only been tested offline. The replacement was verified running 1.0.51-dev. Both use GPIO21 for SDA, GPIO14 for SCL and GPIO13 for OE. Read the [backup and rollback notes](README.md) before switching versions.

## Verified in software only: 1.0.49-dev

Build completed, 20 C / six JS suites pass, and 360 differential traces match the preserved .48 baseline. Development only; no flashing, network probing, or hardware tests. See [SCHEDULER_REFACTOR.md](SCHEDULER_REFACTOR.md) for the module boundary, frozen .48 baseline, and differential verification. Historical notes below belong to the copied baseline.

## Hardware work paused by user

The instrument is disassembled. Leave .48 built but unflashed; no connectivity checks, flashing, or physical tests until the user resumes them. Current task is explaining Claude's original .38 refactor. The eight-step picking implementation is tabled, not canceled or installed.

## 1.0.48 ready; not flashed

User corrected mapping: **servo 6 lowest, servo 1 highest**. Pitch labels corrected without changing numeric order, saved arcs, or reversal flags. Eight-step picking preset is 6,3,5,2,6,3,5,1; root pitch is irrelevant to selection. Rail remains out of scope. Steps/rests/accents use independent per-servo reversal across bars; live sweep duration respects cyclic repeat intervals. Pattern editing is stopped-only and page-local. Build and embedded assets verified; 19 C / six JS suites and simulated phone checks passed. Not flashed: both known campus Wi-Fi ports and setup AP timed out. Last verified installed image is .47. User has since confirmed the instrument is disassembled; testing and flashing are paused. No hardware motion was started. See validation/1.0.48-*; physical picking has not been tested.

## Installed and verified: 1.0.47

Sequential mode now offers repeat low-to-high, repeat high-to-low, and alternating order. Physical sweep reversal remains independent and saved arcs are unchanged. Live timing transitions are bounded against each channel's previous sweep completion; large edits may take multiple strums. Flashed over campus Wi-Fi; running version and ELF hash verified. All six saved arcs and served UI match expectations; PCA available, startup rail calibration disabled. No agent-started physical playback. See validation/1.0.47-* for results.

## Installed and verified: 1.0.46

Adds live First/Centered/Last beat alignment for sequential strums (0-100%, step 5, default 0). Earlier timing uses the same musical clock and per-arm queued starts, preserving in-flight movements. Edits too late for the upcoming deadline apply one event later. Fixed alignment and all extreme delay/alignment transitions are tested, including 500 ms sweeps. Keep saved 2/4/6 reversal flags; do not apply another inversion. Installed over campus Wi-Fi; exact firmware hash, served alignment slider, PCA availability and all six saved arcs verified. Reversed 2/4/6 directions preserved. No agent-started playback; physical alignment awaits user testing. See `validation/1.0.46-*` for evidence.

## Installed and verified: 1.0.45

Adds live sweep-time slider (100-500 ms, step 10, default 250) for all musical patterns. Both sliders share a serialized latest-value queue. Current plans stay fixed; requested sweep time snapshots at the next strum. Tests cover concurrent slider changes, count-in edits, all patterns, Stop/failure/session guards and maximum combined duration. Installed over campus Wi-Fi; exact image hash and served sweep slider verified. All six saved arcs, including reversed 2/4/6 directions, match the fresh pre-update snapshot. PCA available; no agent-started playback. See `validation/1.0.45-*` for evidence. Preserve the saved 2/4/6 direction corrections without applying any extra inversion.

## Hardware direction correction on installed .43

User confirmed the interleaved/reversed mounting is required to fit all six servos. On 2026-12-12, reversed the saved `reverse` flag for physical servos 2, 4, 6 (PCA channels 1, 3, 5), verified each full settings object and all six arcs. Start/end values swapped for these three; pulse boundaries and angle references stayed unchanged. Servos 1, 3, 5 stayed unchanged. This is persistent configuration already applied on .43; do not toggle again or add another firmware inversion. Sequence timing remains 1 through 6. No motion was started. Evidence: `validation/hardware/43-even-servo-direction-20261212.json`.

User resumed installation: .44 is now flashed and verified over campus Wi-Fi. A fresh pre-upload snapshot confirmed the corrected 2/4/6 directions, and post-upload verification confirmed all six arcs unchanged. Playback resumed during verification and was left running. See `validation/1.0.44-installed.json`.

## Installed and verified: 1.0.44

Live delay slider for sequential backing-track playback. Changes snapshot on the next musical event; all current plan times stay fixed. New guarded `/music/delay` route validates the active servo ticket. Rapid UI edits are coalesced and serialized; Stop/session changes invalidate pending work. .43 sequential physical motion was confirmed working by the user. See `validation/1.0.44-*` for build and installation evidence.

## Installed and verified: 1.0.43

Adds sequential 1-6 backing-track strum with a 0-80 ms delay slider, default 30 ms. Keeps .42 alternating/together patterns, 120 BPM and two-beat defaults, saved arcs and rail independence. Each sequence uses absolute deadlines and reverses arm travel on its next event. No automatic return pluck. Installed over campus Wi-Fi and verified by exact firmware hash; all six saved arcs unchanged, PCA available, outputs off after restart. `validation/1.0.43-*` records build/UI/test/install status. Physical sequential plucking is awaiting user testing.

# .42 update

User requested alternating servos 1/3/5 and 2/4/6, default Every 2 beats, default 120 BPM. Implemented an optional fixed six-servo alternating pattern, preserving together mode and all saved arcs. Each trio reverses only on its own next scheduled turn. No rail work or physical playback is part of verification. .41 is the installed motion baseline before this update and fixes campus upload-body rejection.

# .41 update

User authorized adding twice-as-frequent musical plucking, bringing in three more servos, and flashing. Six independent saved arcs, channels 0–5; new channels remain unselected/untaught. Two- or four-beat alternating strokes, fixed musical clock. Preserve the user’s three working arcs. Install this correction by USB once; .40 rejects upload bodies. Then use the campus updater for future installations; never start physical playback as part of verification.

# Servo bench handoff

## December 12 .40 playback-start fix

User encountered the generic ownership/session error when starting backing playback on installed .39. Root cause is missing X-Servo-Channel in music_panel.js arm and keepalive requests, not a PCA fault. .40 snapshots the current selected channel before arming and sends it on both. Simulator and C/JS tests now enforce this contract. User explicitly authorized flashing, then clarified Wi-Fi over eduroam is preferred. Both USB attempts failed before any write. .40 additionally enables guarded campus uploads on port 8080; .39 requires one initial install via the existing HTTPS method or setup Wi-Fi. Saved arcs and rail behavior are unchanged.

## December 12 .39 musical plucking

Active candidate is firmware/esp32_servo_refactor, version 1.0.39-servo, based on Claude’s independently reviewed .38 refactor. Keep firmware/esp32_servo as the .37 source. User priority is backing-track timing while they calibrate Servo 3; three servos each sit beneath one string. This mode selects any subset, snapshots their saved arcs, prepares Start, counts in, and alternates one stroke per 4/4 bar. Rail outputs remain stopped and encoder health is irrelevant to this mode. Chord cycling stays paused. See README for operation and PROTOCOL for endpoints.

User also requested removing allowed travel ranges: .39 accepts Start/End anywhere from 0° to 180°, ignores old travel0/1/2 records and preserves saved arcs/references. Physical degree teaching is optional.

No agent-issued flash or physical motion. Last verified installed firmware before this task was .37. The rail’s fidgeting and repaired encoder wiring still require physical verification. Do not describe software tests or the local simulator as proof of actual servo motion or audible sync. Build evidence is in BUILD_VALIDATION.json.

## Earlier handoff history

Candidate: firmware/esp32_servo, application version 1.0.37-servo. Based on combined Phone/MIDI 1.0.22. The provisional servo is a standard positional SG90; supply voltage/current rating and the exact unit still need confirmation. Install only for an attended bench test after checking wiring and the servo's specified pulse range.

## December 10 .37 feedback and correction

User reports .36 installed and a successful chord/pair action, but a 32-count miss stopped the rail. User authorized reusing the PID dev speed feedback plus bounded automatic correction and explicitly required musical timing independent of carriage position. Chord cycling remains paused. See README and PROTOCOL for the implementation and diagnostics. Partial cycle edits were preserved in paused/chord-cycle-before-rail-feedback, then removed from active source.

All 18 C suites and five JS suites pass. New tests cover reused damping, both directions and encoder polarities, correction, Stop, real stall, bounded oscillation, and exact simulated musical deadlines while the rail remains busy. This revision has not been flashed or physically tested by the agent. Belt slip cannot be detected from the motor encoder alone. Build evidence is in BUILD_VALIDATION.json.

## December 10 .36 automatic chord/pair action

User confirmed manual move → stop → paired strum works and reports .35 flashed. They explicitly requested automating that sequence. .36 adds a firmware-owned, single-shot coordinator and one new /strum/chord endpoint. The UI uses a rail-arm ticket, saved chord slot, selected pair and shared duration; existing /strum/keepalive renews the sequence. No browser-timed move/strum chain. See README for operating steps and timing.

All 16 C suites and five JS suites pass, including dedicated phase/fault/cancellation tests. Isolated headless Edge with simulated hardware passed the complete flow and Stop during the next move. Build and exact-image validation are recorded in BUILD_VALIDATION.json after completion. No agent-issued physical motion or flashing.

The earlier live proxy on port 8767 serves workspace assets and must not be mistaken for installed firmware or the simulator. Use the installed control page after updating; .36 buttons require .36 firmware.

## December 10 .35 rail calibration UI

User confirmed .34 servo fix works perfectly, then attempted rail calibration. Read-only status initially showed no fault, no busy owner and uncalibrated travel. With no other controller owning access, a diagnostic session issued only /motor/arm: immediately after claim it returned 409; after 700 ms it succeeded. The session was released without any calibration/jog/move command. Root cause: acquiring ownership calls stop_locked, starting the motor cooldown before the UI's arm request.

shared_access.js now waits for cooldown_ms to reach zero before posting /motor/arm, with bounded state polling and generation/signal/background cancellation checks. It sends no arm while waiting and never retries the mutation. setup_page.html allows a longer arm request timeout and preserves calibration errors across refresh. Firmware motion interlocks, motor driver, servo timing, NVS and GPIOs are unchanged.

The user subsequently reported calibration working; device diagnostics confirmed ready, calibrated=true, max_counts=2281, position=2281, no fault, and auto_calibration=true. All four saved chords fit. Keep startup calibration preference explicit: manual calibration currently enables it. The local patched live page on 8767 was offered, but the proxy log showed no POST activity during that success, so do not attribute the successful physical calibration specifically to .35 UI. The .35 cooldown/error tests pass; physical .35 installation remains pending.

A live loopback-only proxy (tools/live_control_proxy.py) remains available for user-driven diagnostics. Do not confuse it with the simulator on 8765. No automatic rail/servo coordinator has been added; that choice remains open. A manual chord move followed by switching to the paired servo test can be performed with .34.

## December 10 .34 paired twitch investigation

User reports both travel twitching and abrupt endpoints in .33, with both servos clear of strings; each servo works continuously by itself. Wahoo diagnostics confirmed the exact .33 ELF hash and healthy PCA/no I2C failures. This narrows the problem to simultaneous operation but does not distinguish all signal/power causes.

Found an output-enable defect: service_once raised OE on every update, blanking an asynchronous PWM pulse during the I2C transfer (paired writes are 13 bytes versus the steady single-channel 5). Corrected it to gate only channel-set changes; initialization and Stop already hold OE high before the first update. Same-channel-set updates leave the output signal continuous. Register updates still commit on STOP, and the PCA handles cycle timing. No I2C speed, frequency, wiring or calibration changes.

Regression checks verify all six supported one/two-channel masks, 100 live updates each with no OE rising edge, channel-change gating, restart disabled until write completion, Stop during a live write, failure shutdown and stopped recovery. The new test fails against the archived .33 driver and passes against .34. Existing 15 C and five JS suites pass. Paired planners now use the existing smooth profile (2), retaining the common timing and 250 ms dwell. Real waveforms/5 V rail have not been measured; .34 physical improvement remains unverified until the user flashes and tests.

## December 10 .33 continuous paired strumming

The user confirmed the .32 paired sweep works and requested continuous operation. Preparation and existing saved arcs remain unchanged. The new **Strum both continuously** button starts both planners with count=0 on one clock; both reverse each stroke with the existing 250 ms end dwell and shared sweep duration. Its button becomes Stop strumming. Global Stop, backgrounding, connection/ownership/tuning-lease loss and either driver/planner fault stop both. The third output stays FULL_OFF. No automatic restart, startup motion or NVS migration is added.

POST /strum/pair/start accepts X-Strum-Count: 0 (continuous) or 1 (one sweep); an absent header keeps .32's one-sweep behavior. Other counts are rejected. Both modes still require settled preparation. Continuous motion uses the existing planner's unbounded count-zero mode with the existing deadline/lateness/lease protections; no HTTP request is needed for each stroke.

Controller tests run every pair for 130 simulated seconds, checking matching phases/strokes/timestamps, independent reversed arcs and disabled third output. Tests also cover invalid counts, repeated starts, Stop, disconnect, expiry, driver errors and a single planner fault. UI tests cover preparation gating, running labels, the local Stop button, late responses and cancellation. No .33 hardware motion or flashing by the agent.

## December 10 .32 paired sweep

User approved the next step: prepare and sweep two selected servos once, using their independently saved arcs. Channels 0/1 are the default pair; all pairs among 0/1/2 are supported. Per-servo NVS schemas and channel selection remain compatible. Individual continuous testing remains; paired continuous mode is deferred until physical single-sweep testing.

The controller owns two independent planners with one timestamp and linear duration. Preparation commands both Starts and requires a 500 ms settling interval after the command. One start action crosses each arc once, waits a 250 ms dwell, then turns both outputs off. The PCA worker writes all three channel registers in a single 13-byte transaction, marking unused outputs FULL_OFF, before enabling OE. Single-channel updates keep the proven short write. The start/stop revision and 100 ms deadline checks apply to paired writes too.

All pair calibration is read without changing the individual channel or its loaded settings. HTTP calibration snapshots are serialized with mutations. UI mode changes stop/disarm, pair selection and duration are locked during preparation/sweep, and missing saved arcs get an explicit reason. Global Stop, disconnect, ownership or tuning-lease expiry, I2C error and either planner fault stop both. Slider faults/encoder health do not gate this test.

The user confirmed .31 works on the mounted servos. No .32 physical movement or flashing has been performed by the agent. After installation, verify one pair at 0.25 seconds before requesting paired repeats. Commanded simultaneous motion is not proof of simultaneous string contact.

## December 10 .31 three-servo update

User explicitly chose individual selection/testing first, not simultaneous three-servo operation. PCA channels 0, 1, 2 are labeled Servo 1, Servo 2, Servo 3. Each selection stops the controller (invalidating the previous tuning ticket), loads that channel's NVS keys and disables the UI enable checkbox. Save edits before switching. Existing pair0/travel0/angles0 keys and values remain compatible; channels 1/2 use pair1/2, travel1/2, angles1/2. Startup still selects channel 0 with OE high.

On a channel change, the I2C worker writes a 13-byte burst covering all three channels; inactive channels are explicitly FULL_OFF. Subsequent same-channel updates retain the original short 5-byte write to preserve working timing. Completed chip writes are tracked even when Stop invalidates the request. Global Stop/OE, worker revision cancellation, heartbeat and timing faults remain. HTTP strum commands carry X-Servo-Channel and reject a stale/nonselected channel. Settings/state GETs are serialized with mutations on both control servers and read-only diagnostics so selection cannot expose mixed calibration snapshots. Channel selection failure rolls back to the previous channel with outputs stopped.

Tests cover independent saved arcs/travel/angle references, corrupt-setting isolation, commit failure, inactive output registers, channel switching after interrupted writes, stale channel rejection, UI Stop on switching, undo isolation, and reload of each saved arc. Headless local simulation passed all three selections and continuous-strum cancellation. The user subsequently installed .31 and reported that the build works. No agent-issued flash or movement.

## December 10 .30 update

User rejected pairing codes and manual Take control/Release control. Those controls and the pairing-code route are removed. Any network client reaching the control server may automatically acquire a session on its first command; the page itself loads without acquiring control or moving outputs. Explicit Stop works without a session and releases ownership. Background events from observers do not stop the operator. Control and motion lease protections remain. Inactive session slots recycle without evicting the operator.

Empty saved arc now populates real 80°/100° defaults, converts using the saved physical angle references, and does not save/move automatically. Nonempty saved arcs (including incomplete ones) are preserved; out-of-limit defaults remain blocked. The user was testing the simulator at 127.0.0.1:8765 and expecting physical movement. Real wahoo diagnostics verified installed .29 hash d55e52a151a095330b11794f56ba568164b78cd7efc8486af72210eea5647391, PCA available/error 0, output off. Physical .30 movement has not been tested. Always distinguish the real port-8080 page from the localhost preview.

## December 10 combined .29 build

Historical .29 build: installed and verified via read-only diagnostics. Combines the separate degree-control chat's saved physical reference mapping and direct Start/End arc with larger ±5°/±15° nudges, continuous alternating strumming (runtime count=0), and paired wahoo controls on port 8080. Stop, focus loss, disconnect and control-lease expiry stop motion. Continuous operation still requires regular 1.5-second motion-lease renewal and the planner lateness protection; it has no 120-second finite-sequence limit.

The UI asks Take control before enabling either view. Pair on a phone's setup page using Show pairing code, then open the displayed wahoo address on the computer. One paired browser controls at a time; paired observers can Stop. Port 8081 remains read-only and firmware upload remains setup-only. AP disconnect does not stop a different active controller; its ownership/motion leases enforce loss detection. See README.md for the operator steps.

Fourteen C suites, five JS suites, nine PowerShell updater integration tests and the hidden-browser simulated continuous-strum flow passed. Full ESP-IDF 6.1.1 build passed, 33% app slot free. See BUILD_VALIDATION.json for exact binary/source hashes. No real .29 startup, networking, multi-client hardware behavior or movement has been tested. All eight protected baseline files remain unchanged.

## 1.0.28 update

The mechanism now has three servos directly beneath three strings, one horn per string, with three or six servos planned. The candidate still operates only channel 0. A single taught region is sufficient; a second region is optional for future paired arrangements. Do not assume the old three-pair mapping applies.

Adds saved usable travel limits within a 500–2500 µs software envelope, initially 1000–2000 µs. Explicit exploration permits only ±5/±25 µs nudges from a held command outside the saved range; arbitrary out-of-range target jumps are rejected. Save travel stops output, persists independently of regions and constrains ordinary moves, strums, legacy tests and songs. Restore never moves the horn. This is not a claim that the actual servo can use either extreme or achieves 180°. Stop on strain and back off before saving.

Version .28 is now installed by the user through the PowerShell Wi-Fi updater. The report confirms its exact ELF hash, PCA available without faults, outputs off and slide startup calibration disabled. Independent read-only wahoo GETs confirmed that hash and the saved-settings endpoint. Travel is still at the unsaved 1000–2000 µs defaults, with no string regions taught. Preserve the user's preference for manual update commands and no desktop/screen control. Physical calibration and strumming remain untested.

## 1.0.27 update

December 9 hardware check of the initial .27: PCA init ESP_OK with zero failures, wahoo connected with DHCP address 172.27.161.218, slide boot calibration disabled. HTTP servers incorrectly bound to lo0 because interface names were resolved before START handlers ran. The corrected .27 source waits for both interface START events and rejects invalid bindings; twelve C suites, four UI suites, nine PowerShell integration tests and the full ESP-IDF build pass. Corrected image is now installed: serial confirmed ap2/st1 bindings and PCA ESP_OK, and PowerShell -Diagnose read all five endpoints over wahoo at http://172.27.161.218:8081 with the exact expected ELF hash. Servo and slide were off; boot slide calibration remained disabled. Current diagnostic report is in %LOCALAPPDATA%/Temp/slideguitar-diagnostics/latest.json. Real OTA upload and physical strumming are not yet verified. User prefers receiving a PowerShell flash command.

Adds bounded PCA startup retry, an explicit stopped-output reconnect button, and detailed fault reporting (the user observed startup error 264/NACK on 1.0.26; cause still unconfirmed). Also adds two setup Wi-Fi clients, simultaneous wahoo connectivity, a read-only wahoo diagnostic server, and direct setup-network application uploads from tools/Update-ESP32.ps1. README contains the commands and first-install requirement. The computer can remain online for diagnostics once the device's wahoo address is reachable. Wi-Fi uploads require setup Wi-Fi. No autonomous hardware flash is part of this work.

## Connections

| ESP32 / supply | PCA9685 breakout |
| --- | --- |
| 3.3 V | VCC (logic power) |
| GPIO21 | SDA |
| GPIO14 | SCL |
| GPIO13 | OE (active low) |
| Common ground | GND, also servo supply ground |
| Regulated 5 V converter fed by the shared 12 V supply | V+ (servo power) |
| Servo signal / supply / ground | Channel 0 signal / V+ / GND; check the printed labels |

Default I2C address is 0x40 (address jumpers open). Use external SDA/SCL pull-ups to **3.3 V**; many breakout boards include these. VCC is logic power; V+ powers the servo. Do not power the servo from the ESP32's 3.3 V pin. TowerPro lists the SG90 analog at 4.8 V; use a regulated supply matched to the actual unit (commonly a nominal 5 V supply for units explicitly rated for it). Do not assume a 6 V rating from other SG90 variants. The manufacturer's product page does not specify stall current, so verify the actual supply capacity under load. The logic-level PWM signal is 3.3 V; confirm the servo accepts it.

**OE means Output Enable: low enables PWM; high disables all PCA9685 outputs.** This firmware sets the disabled output state low. OE does not disconnect servo power.

**OE must be high while the ESP32 resets.** Many breakouts pull OE low by default. Remove/override that pull-down and fit a pull-up to 3.3 V; a 1 kΩ pull-up overrides a typical 10 kΩ pull-down. Measure OE near 3.3 V during reset before connecting the mechanism. A weak pull-up fighting an onboard pull-down can leave OE at an invalid intermediate voltage. Fit the 1 kΩ resistor directly between **PCA9685 VCC (3.3 V) and OE**, on either identical control header if available. It has no polarity. Keep GPIO13 connected to OE, insulate the resistor leads, and do not bridge to V+ or use a bare-wire short. The pull-up gives OE a defined high level while GPIO13 is floating; driving GPIO13 low then draws about 3.3 mA through it. The resistor is needed for this disabled-at-reset behavior, rather than basic I2C operation.

This dedicated board is initialized with all 16 channels off. Do not share its other channels with outputs that must remain active during Stop: OE affects every channel, and all channels share the PWM frequency.

Existing slide pins remain GPIO25/26 (driver), GPIO32/33 (encoder), GPIO16/17 (Daisy UART). The servo harness uses GPIO21/14/13. GPIO12 is intentionally avoided because a pull-up there can select the wrong flash supply voltage at reset on a classic ESP32.

## Strum lab workflow

Use the Strum lab panel to establish and save usable travel first, then teach two boundaries around the one string served by servo 0. The optional second region can stay empty. Reversed mounting is supported. Save explicitly, then use separate Prepare and Strum actions, direct/linear/smooth commands and finite alternating strokes. See README for the complete workflow. Settings restore without servo movement. No encoder or slide calibration is needed; tuning keeps the slide stopped. The shared 12 V feed must be on for servo power after startup slide calibration is disabled.

Basic channel-0 movement was user-confirmed on .25. Physical .28 travel and strumming still need attended validation. No flash is performed by the build process.

## Bench procedure

1. Build and intentionally install the candidate using your actual ESP32 port. Do not erase NVS: saved chords and startup-calibration preferences are retained. The shared 12 V supply also feeds the servo converter. Before enabling it, power the ESP32 by USB and use Keep slide stopped at startup; this persists the disabled startup-calibration setting.
2. With the servo supply off, verify VCC, common ground, I2C pull-up voltage, and OE at reset. Connect a scope or logic analyzer to channel 0 if available. Reboot with the PCA9685 powered; the phone should show Servo available when selected, with output still disabled.
3. Keep startup slide calibration disabled and the servo horn/pick removed or safely clear. The shared 12 V supply must be on for the regulated 5 V servo rail. In the independent Servo bench test panel, check Servo is clear — enable servo test and use Test A → B once. The main enable checkbox, song mode, slide calibration, and encoder are not required. Starting a test stops slide motion and cancels pending startup calibration; latched slide faults stay recorded. It positions A, crosses to B after 500 ms, and removes PWM at one second. Check pulse width, direction, available mechanical travel and Stop. Defaults are not measured angles. Reposition the horn while unpowered to make a small stroke useful; widen the endpoints gradually only inside the servo's specified range.
4. Attach the strumming mechanism and establish endpoints just beyond the strings without hitting stops. Test each mounting direction (swap A/B if necessary). Test Stop during preparation and the stroke. Removing PWM does not remove power or guarantee instantaneous physical stopping.
5. Once endpoints are tested, check the confirmation box. Calibrate the slide/save chords as usual and run the blues at 40 BPM. Verify four count-in beats, one stroke per measure, alternating direction, repeated-chord measures, and the bar-12-to-bar-1 transition. Repeat at 60/120 BPM if the mechanism supports it. Listen for old-chord attacks during slide travel; decide attack timing from this test.
6. Verify Stop and phone-contact loss disable servo output; unplug I2C during a stroke request to verify the fault stops playback. A latched I2C error requires correction and the explicit outputs-off Retry PCA9685 connection action, or an ESP32 restart; Off/manual e-bow remain available. Never disconnect servo supply ground while live.
7. Regression-check phone jog/chords/calibration and MIDI destinations/feedback with the matched counts_protocol_dev20 patches. MIDI selection stops phone playback and servo output. No external MIDI bar trigger is implemented yet.

## Sources

[NXP PCA9685 datasheet](https://www.nxp.com/docs/en/data-sheet/PCA9685.pdf): shared PWM clock, prescaler, sleep/restart sequence, full-off bits and OE behavior. This driver uses the nominal 25 MHz oscillator with prescaler 121 (about 50.03 Hz); oscillator tolerance means pulse width should be measured.

[Adafruit breakout pinouts](https://learn.adafruit.com/16-channel-pwm-servo-driver/pinouts): VCC versus V+, output logic level and OE. Verify the actual clone's resistors and connector order.

[ESP-IDF I2C API](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/i2c.html): master bus/device configuration and bounded transfers. I2C runs in a dedicated task. The motor timer only submits a target and uses OE for cancellation; stale writes cannot re-enable a stopped output.

[TowerPro SG90 Analog specifications](https://towerpro.com.tw/product/sg90-analog/): 4.8 V operation and nominal 0.12 s/60° speed. The actual load and horn geometry determine whether it can strum all strings reliably. This candidate assumes a positional servo; a continuous-rotation SG90 variant needs different control.

The agreed mechanism sweeps both strings with one stroke. Start with one pair on channel 0; reserve channels 1 and 2 for the other pairs. Only one channel is active in this firmware. Change EXCITATION_SERVO_CHANNEL in main/excitation_config.h to bench-test a different pair; simultaneous three-servo playback will require independent endpoint settings and a suitably sized supply.
