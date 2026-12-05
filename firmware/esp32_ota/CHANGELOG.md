# Changes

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
