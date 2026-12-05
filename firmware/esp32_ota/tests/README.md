# Regression checks

These tests never connect to or move hardware.

From this project directory, with Python 3 and a C11 compiler (e.g. in WSL):

```sh
python3 tests/run_host_tests.py
```

This compiles the real axis and saved-position sources with small NVS stubs.
The axis simulation covers 24 combinations of travel range, starting end/middle
and encoder polarity, followed by interior/end position commands. It also checks
staying idle at the far endpoint, cancellation, a stalled encoder, calibrated-coordinate fault snapshots, timeout and absent counts.
Storage checks cover independent slots, replacing values, reload after simulated
restart, invalid inputs, avoiding redundant writes and NVS failures.

With Node.js:

```sh
node tests/test_phone.mjs
```

The real embedded page script runs with a fake DOM and HTTP server. Checks cover
empty notes, save/replace, disabled controls, out-of-range notes after calibration,
reloading, status during endpoint calibration and fault recovery, failed saves, connection loss and cancelling a
delayed move using Stop or leaving the page.

These tests do not measure backlash, actual motor motion, browser rendering or
physical flash persistence. After installation, check that calibration stays
at the far limit, save three chords, move between them, and confirm all three are still
shown after a power cycle and fresh calibration.

## Offline demo

Generate and check the shareable preview without connecting any hardware:

```sh
python tools/phone-preview/make_preview.py --output /path/to/phone-preview.html
node tests/test_preview.mjs /path/to/phone-preview.html
```

Checks exercise the actual embedded page against the offline simulator: three-chord
save/go, Stop, calibration finishing at the far limit, browser-storage reload, reset,
and blocking unsupported URLs without a network fallback. This is a behavior
check with a fake DOM, not a browser rendering or physical motion test.

The 1.0.8 axis checks also require monotonically reduced PWM near the target,
no automatic correction pulses, and correct stop/fault results in illustrative
coasting models. The actual motor output routine runs with stub GPIO/LEDC APIs
to check uninterrupted same-direction duty updates, reversal interlock, output
failures, duty limits and the controller tick. Hardware tuning remains required.

The 1.0.12 approach checks also use an illustrative load that stops moving below
65% duty. Long and short moves in both directions must still reach the ±10-count
band. The prior 45% floor fails this fixture; the 70% floor passes. This comparison
is not a measurement of the mechanism, and physical stopping accuracy remains
part of the supervised bench test.

The 1.0.13 demo checks reproduce the 1184/1201 stop, exact ±30 boundaries,
near-target stationary arrival, reference-preserving recovery and genuine encoder
loss. The complete twelve-bar motor test includes a 17-count coast at each cutoff.
A known low-inertia fixture still stops within ten counts; the acceptance contract
for the demo is thirty counts. Phone tests distinguish retry from recalibration.

The 1.0.14 playback tests cover three complete choruses and the next I, with
exact scheduled bar boundaries, V-to-I turnaround, 17-count coast, and Stop
at that turnaround. Phone/preview tests also cover repeated bar display and
contact-loss cancellation. These are simulations, not musical timing measurements.
