# Changes

## 1.0.14 — installed; team confirms looping December 5, 2026

USB installation completed December 5 with motor power off. BOOT-assisted retry
connected after automatic entry failed before writes. All four images were
hash-verified. Normal startup confirms 1.0.14, encoder initialization and
SlideGuitar-Setup. USB was closed and charger availability communicated immediately.
The team confirmed: It is looping now. They report perceived uneven chord
durations; physical onset/arrival timing has not been measured.

- Play blues loop repeats I IV I I / IV IV I I / V IV I V until Stop or an
  existing cancellation condition. Bar 12's V leads to I on the next bar.
- Keep one absolute bar clock across choruses: no additional bar, preparation
  delay or accumulated reset timing. The initial move to I happens once at Play.
- Retain the working 1.0.13 movement tuning, ±30-count demo tolerance, calibration
  and saved chords. Stop, page/contact loss, motion faults and tempo overruns
  continue to cancel playback, and stale renewals cannot resume it.
- The phone button says Play blues loop and its status says Looping with bar/chord.
- Host tests exercise three complete choruses with 17-count coast, exact bar
  timing and Stop at a V-to-I turnaround. Phone and offline-preview tests pass,
  including more than two preview choruses. ESP-IDF build passes with 41% OTA-slot
  free; image version and checksums verified. Application 1027840 bytes. The team
  subsequently confirmed physical looping; precision timing and pitch are not
  established. Preparation did not access hardware; installation is recorded above.

## 1.0.13 — installed; team reports working

USB upload completed December 5 with motor power off. All four images passed
hash verification. The first restart still reported download boot mode, so normal
application startup is not yet confirmed. COM3 is closed; the user was told to
release BOOT, reconnect the laptop charger and check 1.0.13 on the phone after
powering the ESP32 normally. The team subsequently reported that it works and
requested looping because the blues ended on V. No new precise stopping-error
measurements were supplied.

- Team reported 1.0.12 stopped at 1184 for target 1201 (17 counts past), then
  repeatedly discarded calibration. The final ±10-count gate was too strict for
  the requested early blues demo; recalibration does not correct coast distance.
- Accept settled stops within ±30 counts. Keep the existing ±10-count drive
  cutoff and 80%-to-70% taper. No new adaptive coast tuning, pulses or reversals.
- If progress stops within ±30, turn off and settle instead of declaring a stall.
  Distant no-progress, wrong-direction, encoder-read and time-limit stops remain.
- A larger measured settling miss still stops playback, but Clear positioning
  error preserves the coordinate reference and saved chords. It never moves or
  resumes playback; re-enable controls and explicitly retry/restart without homing.
- Phone instructions distinguish retained calibration from a genuine lost reference.
- Regression checks reproduce 1184/1201, test the ±30 boundary in both directions,
  recovery with reverse encoder polarity, real encoder loss, and a complete
  twelve-bar chorus with 17-count coast. These are software checks, not a new
  physical demonstration. ESP-IDF build and image checksum/version verification
  passed. Application 1027760 bytes; 41% OTA-slot free. Installation is recorded above.

## 1.0.12 — installed December 5, 2026; positioning miss observed

USB installation and startup verified with motor power off. Automatic programming
entry failed before writing; holding BOOT allowed the retry. All four images
passed hash verification. Version, encoder initialization and SlideGuitar-Setup
confirmed. COM3 released and charger availability communicated. Subsequent physical
IV test stopped at 1184 for target 1201 (17 counts past), triggering the ±10-count
arrival fault. Recalibration repeated the miss; this prompted 1.0.13.

- After calibration on 1.0.11, the IV command stopped at 1405 with target 1201:
  204 counts short. The known approximate span is 2327; at that span the previous
  curve requests roughly 60% duty at this error. Low approach torque is the leading
  hypothesis, not a confirmed mechanical diagnosis.
- Raise the continuous approach floor from 45% to 70% (179/255). Maximum stays
  80%, and duty still only tapers downward during a move. No automatic stall
  surges, pulses or reversals; no timeout or tolerance changes.
- Keep far-end calibration, the compact three-chord UI and saved positions.
- Add an illustrative load model with a 65% motion threshold, covering moves in
  both directions and short approaches. It is a regression test, not a measurement
  of this motor. A supervised physical IV move is required to validate the change.

Software checks passed: host, phone, offline preview and the old/new friction
regression. ESP-IDF build passes with 41% OTA-slot headroom. Image version and
checksums verified. Application 1026832 bytes; private binary SHA-256:
4404d6ac7f5e66ce5e298610a63719a5e38a8468dad219b0026238a70dff9c54. No hardware accessed during preparation; installation is recorded above.

## 1.0.11 — installed December 5, 2026; physical testing pending

- The user confirmed calibration goes toward the motor first, away from it second,
  then previously returned to the middle. Stop after the second endpoint instead:
  retain zero, maximum and ready state; turn drive off at the I-chord limit.
- Put three compact chord buttons directly above motor controls. Keep one Stop
  button visible while scrolling. Move chord replacement and diagnostics into
  expandable sections. Explain disabled chords and the clear/recalibrate sequence.
- Retain failed target-move coordinates before calibration is invalidated so the
  phone can report position, target and error in the same coordinate system.
- Keep normal-move 80%-to-45% taper, 600 ms no-progress stop, timeout, independent
  limit switches and saved chord values unchanged. This does not establish the
  cause of the reported midpoint fault in 1.0.10.
- Tests cover 24 travel/start/polarity cases staying idle at the measured far end,
  outputs off after homing, a subsequent move away, fault snapshots and phone recovery.
- Installed over USB with motor power off; all four images hash-verified.
  Startup confirmed 1.0.11, encoder and SlideGuitar-Setup. COM3 released.
  Physical endpoint/chord checks remain pending.

Software checks passed: controller/storage/motor, phone and offline-preview tests;
ESP-IDF 6.1.1 build with 41% OTA-slot free. Image version/checksums and source
consistency verified. Application: 1026832 bytes; private binary SHA-256:
9c2d09831d1559ae11f18933603724fa5c60d0ed8f5ad3ae610c7b08f01731be. This prepared build was subsequently installed and startup-verified as noted above.

## 1.0.10 — installed December 5, 2026; motor bench testing pending

- Keep exactly twelve bars. Add the quick IV in bar 2 and a V turnaround in bar 12:
  I IV I I / IV IV I I / V IV I V. The final position is V; no thirteenth bar.
- Restore the 1.0.8 continuous 80%-to-45% approach curve after the user reported
  hesitation followed by renewed forward movement in 1.0.9. Remove the automatic
  stall-triggered power increase introduced in 1.0.9. Small count fluctuations
  cannot increase duty during a move. No reverse correction or pulse train.
- Keep the 1.0.9 endpoint recovery, three saved chords, clear-fault action,
  cancellation/heartbeat behavior and 600 ms no-progress timeout. If the lower
  drive genuinely stalls, stop and report it rather than automatically surging.
- The 60% floor briefly proposed during diagnosis was never installed; this
  build uses 45%. No measured friction threshold has been established.
- Regression cases assert the exact twelve chord choices, their 4-beat bar
  boundaries at 60 BPM, the final V position, and unchanged duty during a
  stationary approach until the no-progress timeout. Physical tuning is pending.

Final software verification: controller/storage/motor, phone and offline-preview
tests pass. ESP-IDF 6.1.1 build passes with 41% OTA-slot headroom.
Application size: 1024448 bytes. Private binary SHA-256: 5287a0cefa47c8991f5299589ab4688fa05f90367f7aac78819de5c4858870c9.
Image version 1.0.10 and checksums verified. Preparation did not touch the board.

Installation update: user confirmed USB connected and 12 V motor power off.
Automatic boot entry failed before writing; holding BOOT allowed the retry.
All four flashed images passed hash verification. Startup logs confirmed App
version 1.0.10, encoder initialization and SlideGuitar-Setup. COM3 was closed and
the user was told the laptop charger could be reconnected. Startup calibration
remains enabled. Actual movement smoothness, pitch and revised blues playback
still require a physical test.

## 1.0.9 — installed December 5, 2026; motor bench testing pending

- Preserve the tested 1.0.8 checkpoint separately on GitHub before this change.
- Remove the measured-position out-of-range fault and manual soft endpoint block.
  Requested positions remain inside 0..maximum; independent directional limit
  switches remain the physical stops. A current position within 32 counts outside
  calibration can be saved as the nearest endpoint, explicitly labeled on the phone.
- If a positioning move makes no encoder progress for 80 ms, increase the approach
  duty floor continuously toward the existing 80% cap over 160 ms. Keep that floor
  for the rest of this move. Still stop/fault after 600 ms without progress; do not
  silently call a mid-travel stall an endpoint. Homing still uses its 300 ms rule.
- Add stopped-only Clear motion fault. It cancels motion/tickets and clears the
  software latch; manual controls can be enabled again. Positioning requires
  recalibration. An unavailable encoder or driver failure cannot be cleared this way.
- Add chord V; existing note_1/note_2 storage becomes I/IV without changing counts.
- Add a finite device-timed 12-bar pattern: I I I I / IV IV I I / V IV I I.
  Move to I before starting; four beats/bar, 40–120 BPM, default 60. Movement takes
  part of each bar. This only positions the slide; it does not pluck or mute.
  Stop, page exit, AP disconnect, a fault or 1.5 s without a valid phone renewal
  cancels the pass. Overrun stops rather than queuing late moves. No automatic loop.
- Regression coverage includes three-slot migration, endpoint retreat, bounded
  torque assistance, fault recovery, complete playback and cancellation/contact loss.

The reported 1.0.8 faults were an out-of-range lockout near the I endpoint and
no encoder progress while stopped BETWEEN the switches. The latter is not explained
by a triggered limit switch. Low approach torque is a hypothesis, not a confirmed
diagnosis; motor power, feedback and load still need physical checking if it recurs.
Preparation did not touch the board while teammates were working. The user later
confirmed USB connected and motor power off and authorized installation.

Final verification: controller/storage/phone/offline-preview tests and the ESP-IDF
6.1.1 build passed. Application size 1024560 bytes; 41% OTA-slot space remains.
The image identifies itself as 1.0.9 and has a valid checksum/validation hash.
Private application SHA-256: 1b71f20b310f641cf07fbba321bdd9358c4c514eef9c97781d75752684f5ea2f.
Live project inputs match the isolated worktree. Binary and credentials are not
committed or published to the HTTPS server. Installation update: flashed over COM3 with the 12 V supply off; automatic loader
entry worked and all written images passed hash verification. Startup confirmed
App version 1.0.9, encoder initialization and SlideGuitar-Setup. The serial port
was closed and the user was told they could reconnect the laptop charger.
Startup calibration remains enabled. Motor behavior, pitch and the blues sequence
have not yet been physically tested; motor power stayed off during verification.

## 1.0.8 — December 5, 2026

- Replace full-power positioning and repeated correction pulses with a continuous
  proportional approach. Duty tapers from 80% toward a 45% friction floor over
  the final fifth of calibrated travel (zone bounded to 64–600 counts).
- Same-direction PWM changes update duty without inserting output-off pulses.
- Stop within the existing ±10-count band, then allow coast to settle. No
  automatic pulse/reverse correction; an out-of-tolerance stop reports a fault
  and requires recalibration. The first duty floor/zone still need bench tuning.
- Calibration end-finding and manual held moves stay at 80%. The midpoint return
  and both saved-note recalls use the smoother position controller.
- Software checks cover a monotonic duty taper, no re-drive after stopping,
  coast/stall/timeout/direction/bounds behavior, and actual motor-output code
  using hardware stubs. Saved-note and phone checks remain in place.

ESP-IDF 6.1.1 build passed. The application is 1016624 bytes and has
42% OTA-slot headroom. SHA-256: `da8e5d6408048b13fb938b3580c6255771263c3b5c6b1e3ee6acacbdd195a29e`.

Installed over USB on December 5, 2026 with motor power off. Manual BOOT was
needed to enter the loader; all written images passed hash verification.
Startup logs confirmed firmware 1.0.8, encoder initialization and SlideGuitar-Setup.
The existing startup-calibration setting remains enabled. The COM3 serial monitor
was closed for verification and the diagnostic connection was closed afterward.
The user subsequently reported: "Seems good. It works." This confirms a
successful initial physical trial of the smoother approach. No new measured
stopping-error counts, pitch measurements or saved-note power-cycle results
were provided; those repeatability checks remain to be recorded.

## 1.0.7 — December 5, 2026

- Two phone presets, Note 1 and Note 2: save the stopped current position, replace
  either note independently, and move to it using the existing position controller.
- Saved counts persist in NVS across normal restarts and updates. Recall requires
  calibration and rejects any note outside the current range. Calibration keeps
  the saved counts unchanged.
- After finding both ends, manual and startup calibration pause, then move to
  half the measured travel, using the existing ±10-count position tolerance.
  Stop, encoder faults and timeouts cancel that return.
- The phone shows the midpoint-return phase and includes a Stop button near notes.
- Added hardware-free tests for midpoint/cancellation, note persistence/failures
  and phone gating/Stop behavior. All pass. ESP-IDF 6.1.1 build passed.

Installation update — December 5, 2026: uploaded the verified 1.0.7 image over
USB to the ESP32 on COM3 with the 12 V motor supply off. All written images
passed esptool hash verification. Startup logs confirmed App version 1.0.7,
encoder initialization on GPIO 32/33, SlideGuitar-Setup, and the preserved
startup-calibration setting. The serial port was then closed.

The user subsequently confirmed that the phone showed 1.0.7, calibration returned
to the physical middle, and both test notes were saved and working. A separate
Stop test and saved-note persistence through a power cycle have not yet been
reported. Earlier measured count results remain in CHECKPOINT.md for 1.0.6.

Application artifact (private; do not commit the binary): 1016608 bytes.
SHA-256: `98e4a623856381b243be5e349b80f4d06e1c2c350a8dd400a5c1b9b3cc0d3231`.

## 1.0.6 — December 4, 2026

See CHECKPOINT.md for the measured travel and target-position results.
