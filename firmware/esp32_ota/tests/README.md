# Regression checks

These tests never connect to or move hardware.

From this project directory, with Python 3 and a C11 compiler (e.g. in WSL):

```sh
python3 tests/run_host_tests.py
```

This compiles the real axis and saved-position sources with small NVS stubs.
The axis simulation covers 24 combinations of travel range, starting end/middle
and encoder polarity, followed by interior/end position commands. It also checks
cancelling the midpoint return, a stalled encoder, timeout and absent counts.
Storage checks cover independent slots, replacing values, reload after simulated
restart, invalid inputs, avoiding redundant writes and NVS failures.

With Node.js:

```sh
node tests/test_phone.mjs
```

The real embedded page script runs with a fake DOM and HTTP server. Checks cover
empty notes, save/replace, disabled controls, out-of-range notes after calibration,
reloading, status while centering, failed saves, connection loss and cancelling a
delayed move using Stop or leaving the page.

These tests do not measure backlash, actual motor motion, browser rendering or
physical flash persistence. After installation, check that calibration returns
to the middle, save both notes, move between them, and confirm both are still
shown after a power cycle and fresh calibration.

## Offline demo

Generate and check the shareable preview without connecting any hardware:

```sh
python tools/phone-preview/make_preview.py --output /path/to/phone-preview.html
node tests/test_preview.mjs /path/to/phone-preview.html
```

Checks exercise the actual embedded page against the offline simulator: two-note
save/go, Stop, calibration returning to center, browser-storage reload, reset,
and blocking unsupported URLs without a network fallback. This is a behavior
check with a fake DOM, not a browser rendering or physical motion test.

The 1.0.8 axis checks also require monotonically reduced PWM near the target,
no automatic correction pulses, and correct stop/fault results in illustrative
coasting models. The actual motor output routine runs with stub GPIO/LEDC APIs
to check uninterrupted same-direction duty updates, reversal interlock, output
failures, duty limits and the controller tick. Hardware tuning remains required.
