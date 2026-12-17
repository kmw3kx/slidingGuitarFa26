## .36 chord and pair flow

Isolated headless Edge against simulator port 8768 passed the complete automatic action: rail calibration, saved chord IV, existing pair arcs, shared sweep duration, first-click automatic ownership/cooldown, completion with all outputs off, then Stop during another move with no delayed strum. Existing individual/pair/continuous controls and 320px layout also passed. Screenshot: %LOCALAPPDATA%/Temp/slideguitar-chord-pair-phone.png. This is simulated UI validation, not measured hardware movement.

# Servo UI and shared access validation — December 10, 2026

The .29 candidate combines direct degree arc controls and physical reference calibration with ±5°/±15° nudges, continuous alternating strumming, and paired wahoo access. Historical .29 changes were installed; see the .30 update below.

Fourteen C suites and five JS suites passed. Coverage includes continuous operation past the finite 120-second limit, continuous Stop/disconnect/lease expiry, no motion from editing/loading, persistence, reversed arcs, automatic preparation, delayed-response cancellation, exclusive shared ownership, pairing rate limits, token expiry, observer Stop, observer background isolation and delayed claims after leaving the page.

Nine actual PowerShell updater integration tests passed against a loopback mock, without contacting hardware.

Headless Edge loaded the real HTML and both scripts through the localhost simulator. It passed Take control, 80° → 100° arc entry, automatic preparation and one sweep, continuous alternating motion, Stop strumming, stopped/disarmed view switching, and no horizontal overflow at 320 px. No JavaScript exceptions. A 390 px screenshot was visually reviewed. Images: ../../output/servo-lab/shared-continuous-*.png.

The preview uses simulated responses only. This validates browser integration, not physical angle accuracy, strumming mechanics, actual device networking or real-time performance. The .29 firmware was not flashed, and no hardware motion was commanded. Installed .28 evidence is preserved under validation/1.0.28-servo.json.

## .30 default-angle and automatic-access update

All 14 C and five JS suites passed after removing pairing/manual claims. New checks cover default angles with reversed references and restricted travel, preservation of existing arcs, no startup motion, first-command ownership, unregistered Stop, malformed Stop rejection, inactive session recycling, observer isolation, automatic reacquisition after Stop and delayed-claim cancellation. Headless Edge passed loading the actual 80°/100° defaults without a pairing screen, Sweep once, continuous strumming, Stop and stopped view switching. Full device behavior still requires user installation/testing.

## .31 three-servo selection

Fifteen C suites and five JS suites passed, including independent per-channel NVS keys, FULL_OFF on inactive PWM channels, stale-channel rejection and stop/undo reset when selecting a different servo. Headless Edge passed channel 0 continuous strumming, switching to channel 1 with outputs stopped, saving its 85°/105° arc, inspecting channel 2's defaults, and restoring channel 1's saved arc. The test uses the localhost simulator only.


## .32 two-servo sweep

Fifteen C suites and five JS suites pass with new coverage for all three possible pairs, independent/reversed saved arcs, one shared start timestamp, preparation settling, per-servo travel bounds, unused FULL_OFF output, Stop during grouped writes, driver failures, disconnect, lease expiry and late ticks. UI checks cover exact-two selection, missing saved arcs, reloading saved settings before preparation, one-sweep readiness and Stop during delayed paired requests.

Headless Edge passed the real HTML/scripts against the local simulator: save arcs on channels 0 and 1, select Two servos together, enable, prepare, wait for readiness, sweep once, verify completion/output off, prepare again, Stop, and return to individual/slider views stopped. Both individual and paired layouts fit 320 px. The 390 px paired screenshot was reviewed. This is simulated behavior only; the physical .32 pair still needs the user's test.

Reviewed paired layout: [paired-sweep-1.0.32.png](../../output/servo-lab/paired-sweep-1.0.32.png).


## .33 continuous paired strumming

The five JS suites pass, including prepare gating, count-zero start, running labels, the local Stop button, delayed continuous-start cancellation, offline/background handling and mode switching. A hidden Edge run of the actual HTML/scripts passed single and continuous individual operation, paired single sweeps, multiple paired alternating strokes with channel 2 off, both continuous-button and global Stop, and stopped mode changes. The browser harness waits for enabled controls/state completion rather than fixed delays between actions. The preview is simulated and cannot move hardware.

Reviewed phone layout: [paired-continuous-1.0.33.png](../../output/servo-lab/paired-continuous-1.0.33.png).


## .34 eased paired movement

Hidden Edge passed the unchanged paired preparation, single/continuous controls and both Stop buttons against the simulator updated for smooth easing. The phone layout was reviewed, including the new explanation that sweeps ease into/out of each endpoint. Screenshot: [paired-continuous-1.0.34.png](../../output/servo-lab/paired-continuous-1.0.34.png). This does not validate physical PWM, power quality or smoothness. All five JS suites also passed.


## .35 first-click rail calibration

Hidden Edge passed the actual shared-access and control-page scripts against a simulator with the same ownership-acquisition 500 ms cooldown as the device. After the existing single/paired servo tests and Stop checks, it switched to Slider controls, enabled controls, clicked Calibrate once, observed the calibration run and completion, then stopped. The new helper waits before a single arm POST; no automatic retry of a motion command is used. Five JS suites additionally cover bounded waiting, Stop/blur/abort cancellation and persistent calibration errors. No browser automation was performed against live hardware.
