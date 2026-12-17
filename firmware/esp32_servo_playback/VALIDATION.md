## 1.0.48 picking validation

The 19 C and six JS suites pass. Added picking cases cover the root/fifth preset, one-pluck-per-bar per channel, full-group pinch plus rests, adjacent repeats and bar-boundary repeats at 40/80/120 BPM and ±500/0 ms offsets. Tests assert exact absolute deadlines, accents, independent per-channel direction across bars, untouched resting targets, live sweep bounds, no rail output/encoder reads, Stop, lease loss and driver failure. UI tests cover preset masks, corrected pitch labels, rest and multi-string selection, only-used-arc gating, exact request headers, stopped-only edits, and dynamic sweep limits.

## 1.0.47 string-order validation

19 C and six JS suites pass. New transport checks cover all three orders, two/four beats, 0/40/80 ms spacing, first/center/last alignment, 500 ms sweeps, reversed mounting, exact per-channel start order and independent endpoint reversal. Exhaustive extreme live timing transitions now run in every order: no moving plan is overwritten, all requested settings converge, rail remains stopped and the musical clock is unchanged. UI checks cover exact order headers, no edit-time motion, invalid order rejection and locking order during playback. Existing timing, lease, Stop, driver and ownership regressions remain.

## 1.0.46 alignment validation

Production-controller tests cover first/center/last alignment at 40/77/120 BPM, 2/4 beats, 0/5/30/80 ms delays and signed offsets, exact final-start-on-beat, all 0/50/100% and 0/30/80 ms live transitions edited at 30/200/800 ms with 500 ms sweeps, no overwritten moving plans, no clock resets, late-request deferral, expiry/Stop and owner guards. Existing together, alternating, sequential, live delay/duration and Stop regressions remain. Simulated phone browser checks slider landmarks, 400 ms anticipation at maximum spacing, live 0/50/100 changes, clock continuity and 320 px fit.

## 1.0.45 live sweep-time validation

Production-controller tests cover all three patterns, count-in edits, 100/230/300/500 ms durations, unchanged in-flight plans/clock/lease, latest-value snapshot, delay changes on the same event, maximum 500 ms sweep plus 80 ms spacing and rejection of invalid/stale/stopped sessions. UI tests cover slider range/value display, all patterns, serialized mixed-slider requests, coalescing, Stop cancellation and failed-update shutdown. Simulated phone browser checks live duration edits in all patterns without restart and 320 px fit. Prior 19 C and six JS suites remain required. Physical sweep behavior needs user observation after install.

## 1.0.44 live-delay validation

C tests assert no current-plan, clock, stroke-count or lease mutation during live edits; latest value snapshots on the next event, including count-in changes and transitions between 0 and 80 ms. Expired/wrong/stopped sessions, invalid delays, non-sequential playback and non-owner requests are rejected. JS tests cover rapid drag coalescing, only one adjustment request in flight, exact ticket/header, no playback/audio restart, and Stop before/after a pending response. Simulated browser exercises live 80-to-0-to-80 changes without changing start_us or resetting stroke counts. Prior regression suites remain in place.

## 1.0.43 sequential pattern validation

C transport tests cover 0/5/30/80 ms delays, 100/250/500 ms sweeps, 40/77/120 BPM, two/four beats, signed offsets, reversed arcs, unchanged commands before each future start, endpoint completion before the next beat and no rail/encoder dependency. Stop, lease loss and driver faults midway through a stagger cancel remaining starts. Prior together/alternating tests remain. JS tests cover slider display/span, all-six saved-arc requirement, exact delay header, value validation and edit blocking during playback. Headless simulated browser checks 320 px layout, count-in/audio, slider extremes, Stop and switching back to together. Physical pluck timing still requires strings and observation.

## 1.0.42 alternating groups

19 C suites and six JS suites pass. The controller tests exercise alternating masks 21/42 through 17 events at 40/77/120 BPM, 2/4-beat spacing, 100/250/500 ms sweeps and -500/0/+500 ms offsets. Assertions check unchanged waiting-group commands, each group’s own reversal, a continuous enabled mask of 63, absolute deadlines, zero rail output/encoder reads, Stop, lease expiry, missing readiness and driver/timing faults. UI tests check fixed group selection, all-six calibration requirement, defaults, explicit pattern header, together-mode restoration and existing cancellation behavior.

The .40 live campus upload failed before writing: its shared request marker required an empty body. A regression with a 1,202,144-byte content length reproduced the rejection. .41 permits a body only on `/firmware/update`, while retaining the marker, ownership lock, and empty-body requirement for normal controls. Missing marker and owner remain rejected.

## 1.0.41: six servos and two-beat strumming

- All 19 C suites and six JS suites pass. Musical transport covers all 63 nonempty servo masks at 40, 77 and 120 BPM, both 2- and 4-beat spacing, reversed arcs, signed offsets, fixed deadlines, no rail output/encoder dependency, Stop and fault handling.
- PCA register tests cover all 63 masks and 100 repeated updates per mask without blanking OE; inactive channels remain FULL_OFF. Pair tests cover all 15 two-servo combinations.
- Storage tests verify six independent arcs/angle references, unchanged legacy keys, missing calibration, reload, commit failure and corrupt-settings isolation.
- Headless browser test uses the simulated controller, teaches all six arcs, runs both musical rates, checks backing audio and four-beat count-in, 320 px layout, Stop and no automatic restart. This does not prove physical strumming.
- Build and installation evidence: `validation/1.0.41-build.json`, `validation/1.0.41-installed.json`. The installation record is created only after the live firmware hash and saved arcs are checked.

# .40 playback-start validation

The missing-header regression is checked against the firmware dispatch guard for /strum/arm and /strum/keepalive, and against the browser client for all three last-selected channels. The simulator now rejects these requests when the channel header is absent or stale. The .39 behavior tests remain in place. Final build and installed-image evidence are recorded separately for .40. Campus uploader tests additionally exercise automatic session acquisition, missing/stale ownership rejection, interrupted uploads, exact-image verification and the read-only diagnostics boundary.

# .39 musical plucking validation — December 12, 2026

- Direct 0°–30° arcs are tested through save/reload and controller execution. Legacy narrow/corrupt travel records are ignored without erasure; no travel setup is required.
- 19 C suites and six JavaScript suites passed on Windows using the production controller and browser modules.
- All seven servo masks tested for 27 bars each at 40/80/120 BPM and −500/0/+500 ms offsets. Absolute event times, alternate directions, and zero rail output/encoder reads were checked with simulated time.
- Stop, missing calibration, conflicting actions, connection lease expiration, driver faults, delayed output and late deadlines were checked. Real PCA9685 driver tests exercise the all-three register write and continuous same-mask updates.
- Isolated headless Edge against local simulated hardware saved three arcs, entered backing-track mode, played all three with a faulted rail, exercised count-in/audio scheduling and signed offset, verified 320-pixel width, then stopped with no restart or JavaScript exceptions.
- Browser checking caught and fixed stale saved-arc displays during the asynchronous test-mode switch. ESP-IDF checking caught and fixed conflicting local embedded-symbol declarations.
- Physical sound, string contact, power loading, servo travel and real-network audio timing are NOT established by these tests. No hardware motion or flashing was issued by the agent. Built-in shuffle drums/metronome only; no imported backing track support.
- Exact final image hash and embedded-asset/source checks are in BUILD_VALIDATION.json. .38 review remains in validation/1.0.38-independent-review.json.

## Previous validation history

## 1.0.36 automatic saved-chord and paired sweep

- 16 production C suites and five JS suites pass. New test_chord_pair exercises all three pairs, reversed arcs, an already-reached target, motor arrival and quiet gates, exactly one shared sweep, stalled rail, drift, invalid targets/settings and conflicting requests.
- Stop, disconnect, lease expiry, encoder failure, driver failure and rail fault are tested at every sequence stage. Standalone servo tests still pass with rail faults and missing encoders.
- UI tests verify explicit rail enable, saved slot/pair request, readiness, completion and Stop during delayed arm/start.
- Isolated headless Edge simulator test covers first-click ownership/cooldown, move to IV, prepare/strum/completion, another run cancelled during rail movement, 320px layout and zero JS exceptions.
- Actual mechanism execution of the new automatic sequence remains unverified until the user installs .36. User reports .35 installed and manual move → stop → pair strum working. No agent issued hardware movement.
- Full ESP-IDF build and exact artifact checks are recorded in BUILD_VALIDATION.json.

# Servo candidate validation — 1.0.28-servo — December 9, 2026

Full ESP-IDF 6.1.1 application and bootloader build passed, final exit 0. The application is 1,144,288 bytes, with 34% of the smallest application slot free. All 32 main files match the build stage. The exact final setup HTML and Strum lab JavaScript are embedded in the image. Eight protected axis, encoder, saved-chord and MIDI files match the combined 1.0.22 baseline. The SDK configuration and private credentials match corrected .27. The user subsequently installed this exact image through the PowerShell Wi-Fi updater; it was not published to an external OTA host.

Thirteen C suites and four UI suites passed. Coverage includes valid and invalid travel limits, three-digit pulse parsing, separate NVS save/reload, corrupted records and failed commits, normal-motion travel checks, explicit bounded exploration only from a held command, Stop and lease handling, hard envelope limits, and single-string calibration with an absent optional second region. Existing axis, MIDI, playback, PCA recovery, upload and interface-binding suites passed. UI coverage checks independent travel save before string teaching, saved-limit restore, rejected arbitrary out-of-range movement, explicit exploration, failed-save retention, out-of-range old regions, and Prepare availability with one taught string. The final wording-only UI change passed the Strum UI suite again.

Nine PowerShell integration tests passed using the actual updater against a loopback-only simulated ESP32. They cover exact-build verification, lost response without duplicate upload, already-current skip, old-firmware fault diagnostics, explicit stopped retry, read-only rejection, rejected images, malformed local images and network-interface separation. The simulated saved-settings endpoint is included in diagnostic reports. These tests do not contact or flash hardware.

A local headless Edge preview was reviewed at phone width with mocked saved travel of 650–2350 µs and a primary string region of 700–800 µs. Travel controls, optional second region, unavailable-button reasons, labels and the fixed Stop button are legible. See ../../output/servo-lab/phone-1.0.28.png. The screenshot is a UI fixture, not actual calibration or a view of the physical servo. Screen control was stopped at the user's request.

The current physical arrangement is three servos directly beneath three strings, with the horns plucking directly. Three or six servos are planned. This candidate still operates channel 0 only; independent channel selection, per-servo persistence and simultaneous multi-servo playback are not implemented. The 500–2500 µs software envelope does not establish the actual servo's usable range or 180° travel. The user must establish mechanical clearance, travel and reliable string release on the bench.

Before this update, corrected .27 was installed. Its USB-only startup with 12 V off reported PCA ESP_OK, zero failures, slide startup calibration off, distinct ap2/st1 server bindings and wahoo DHCP. The actual PowerShell diagnostic command read five endpoints at http://172.27.161.218:8081 and confirmed the exact .27 ELF hash. This evidence is archived in validation/1.0.27-corrected.json. Version .28 adds /strum/settings to the read-only station allowlist; its saved defaults and the exact .28 ELF hash were subsequently verified through live wahoo GETs.

The original .26 startup error 264 cause remains unresolved. The user confirmed working .25 with the same wiring; later USB-only .26 startups also succeeded. The .27 diagnostic/recovery additions are not a proven fix for that original failure. Development issued no hardware reset, movement or upload. The user then performed the Wi-Fi update.

Completed installation checks: Wi-Fi upload and restart, exact version/hash verification, and read-only saved travel/settings over wahoo. The update report shows PCA available, zero errors/failures/retries, output off, slide stopped and startup calibration disabled. Travel is unsaved at 1000–2000 µs; both regions are unset. Report: %TEMP%/slideguitar-diagnostics/esp32-20261209-162259-647.json.

Remaining hardware checks: establish usable travel with attended small nudges, save/reboot and verify restoration without movement, teach the one-string region, check Prepare/Strum/Stop, and verify physical string release and repeated strokes. Two simultaneous setup clients and explicit PCA recovery also remain unverified on hardware.

Image: %TEMP%/slideguitar-servo-1.0.28/build/esp32_ota.bin

SHA-256: 3d18b0c8d6bc6250847ed37eec611d122abf112f825e3235383b1a552c072ec4

Application ELF SHA-256: b33bb114c7940969a7e2ca772e3717469fe2f84f5cf11c68b0c278c61022f7b3

Setup credentials remain in the private local stage and binary. Read-only station diagnostics do not authorize motion or updates. Wi-Fi uploads use SlideGuitar-Setup; see README for the PowerShell command.

The updater connection-error wording was corrected after an attempt made with the ESP32 off and the computer on eduroam/wahoo. It now states that no upload was attempted and explains USB power plus setup Wi-Fi. The PowerShell syntax check passed; the firmware binary did not change.

## Degree controls follow-up — December 10, 2026

All 14 C suites and five JS suites passed with the combined shared-access and angle-control source. Degree-specific checks include 80→100 input conversion, reversed 0°/180° references, no movement from edits/saves, independent travel storage, failed commit preserving the active mapping, corrupt-reference defaults, and cancellation during automatic preparation. The combined 1.0.29 stage matches every current main source file and its binary contains the exact current setup_page.html and strum_panel.js. BUILD_VALIDATION.json records that build and its hashes. No firmware upload or hardware movement was performed in the degree-control chat. The phone-sized local page was visually inspected in Chrome.


## December 10 — .32 coordinated pair

The user installed .31 and reports individual three-servo control works. This update adds a separately selected two-servo single-sweep test. All three pairs use independent saved arcs and a common linear command duration; the unused channel stays FULL_OFF. A settled Prepare is required before Sweep. Continuous paired operation is not implemented.

The 15 C and five JS suites pass, including paired storage reads without changing selection, all pair combinations, reversed arcs, deadline/driver/lease/disconnect faults and Stop races. Nine PowerShell integration tests pass against the local mock. Hidden-browser integration covers paired preparation, sweep completion, Stop and 320 px layout. Final binary/source verification is recorded in BUILD_VALIDATION.json. No agent-issued flash or physical movement.


## December 10 — .33 continuous paired strumming

The user confirms the installed .32 paired sweep works. The .33 candidate adds count-zero continuous alternating motion for a prepared pair, using the same shared clock, endpoints and 250 ms end dwell. Count-one and legacy absent-count requests remain single sweeps. Other counts are rejected. No NVS or electrical changes.

All 15 C and five JS suites pass. New controller coverage runs every pair for 130 simulated seconds (past the finite sequence limit), checking synchronized phase/stroke/time, alternating independent/reversed arcs, bounds, disabled third output and cancellation on Stop/disconnect/lease/driver/planner fault. Browser tests passed the new continuous and Stop controls. Physical .33 operation remains for the user after flashing. Updater code is unchanged; its nine integration tests last passed in .32.


## December 10 — .34 PWM continuity and eased reversals

User confirms each servo works alone, but simultaneous .33 operation jumps during travel and at reversals even without string contact. Wahoo read-only diagnostics verified the exact .33 ELF hash, PCA available, no communication errors/failures; subsequent readings showed stopped outputs. These diagnostics cannot measure the actual PWM waveform or 5 V rail.

Found routine OE blanking before every PWM write. The .34 driver keeps outputs enabled during same-channel-set updates, leaving register latching/PWM timing to the PCA9685. Channel changes, startup/restart, Stop and faults still gate outputs. Tests cover all one/two-channel masks, 100 uninterrupted updates each, live-write Stop, error shutdown and recovery. The new continuity test rejects the archived .33 driver and passes the corrected driver. This is a software regression demonstration, not a measured physical waveform.

All 15 C and five JS suites pass, including 130-second continuous paired runs using smooth profile 2 for gentler starts/stops. The 250 ms endpoint dwell is unchanged. No saved-arc/NVS/wiring/frequency changes. No .34 physical test or agent-issued flashing/motion. Final source/binary hashes are in BUILD_VALIDATION.json. NXP reference: https://www.nxp.com/docs/en/data-sheet/PCA9685.pdf sections 7.3.2–7.4.


## December 10 — .35 rail arming UI race

Reproduced against the real idle .34 ESP32 without requesting movement: acquiring control followed immediately by /motor/arm returned 409; waiting 700 ms allowed arm; the session was released. UI previously overwrote the calibration error during its next state refresh.

Fix: cancellable, bounded cooldown polling before the single motor-arm POST; longer outer arm timeout; persistent calibration error until retry. Unit tests cover 500 ms cooldown, one arm only, stuck cooldown, Stop, blur, abort and failure-message retention. All 15 C/five JS suites pass. The simulator now models ownership-acquisition cooldown and motor-arm rejection, removing a gap in the old fixture. The user later achieved real calibration on installed .34; read-only state showed 0–2281 counts, ready/no fault, with all saved chords within range. No agent-issued motion and no .35 physical installation.

## December 10 — .37 speed feedback and position correction

The user reports .36 flashed and confirms a successful automatic chord/pair test. A screenshot shows target 1072, stopped position 1040 and a 32-count miss. .37 reuses sample_velocity and feedback_duty from the PID dev 1.0.15-pd1 experiment. Their function bodies were copied intact; automatic trim corrections and independent song timing are new.

All 18 C suites and five JS suites pass. Feedback tests cover speed damping, stale sampling reset, both encoder polarities and drive restoration. Correction tests cover a 32-count miss, both directions, four bounded trim attempts, a residual warning that preserves calibration, Stop cancellation and a true no-count fault. Timing tests run 26 bars at each of 40/80/120 BPM while injecting moving/settling/correcting/warning states, and run the actual 2 ms controller with a slow initial rail movement across three strums. Deadlines remain fixed; no early or duplicate events occur. True encoder faults still stop playback.

The .34 excitation driver and paired profiles remain unchanged. Chord cycling is absent from active source. New physical response, correction pulse tuning and audible string-contact timing remain unverified until the user's attended test. No agent-issued hardware motion or flash.
