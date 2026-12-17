# Combined 1.0.21 regression checks

From this project directory:

- `python tests/run_host_tests.py` (host C compiler): working axis, motor and saved-position regressions.
- `python tools/check_motion_project.py --c-only` (host C compiler): unchanged motion baseline hashes, production MIDI protocol and controller tests.
- `python tests/test_patch_contract.py`: reads the actual matched PlugData graphs under `../../plugdata/counts_protocol_dev20`, verifies routes and count conversions for 2501 coordinates, zero, repeats and change-only actual feedback. This is not a PlugData runtime or Daisy export test.
- `node tests/test_phone.mjs`, `node tests/test_backing.mjs`, `node tests/test_midi_ui.js`: production page controls, drum scheduling, Phone/MIDI switching and cancellation with delayed responses.
- Generate an offline preview with `python tools/phone-preview/make_preview.py --output <file.html>`, then run `node tests/test_preview.mjs <file.html>`.

The C motion tests include direct counts, invalid-range rejection, single-message completion after long silence, explicit idle repeats, latest pending target, phone disconnect while MIDI owns motion, Stop, and original axis/UART faults. UI tests also verify elements exist before their inline scripts run. Full ESP-IDF build and hardware checks are tracked in `../VALIDATION.md`.

## MIDI service integration

`test_midi_service.c` runs the actual `midi_link.c` task together with `motor_control.c`, using simulated UART events, GPIO, encoder and time. It covers an unplugged-input idle-high configuration, a queue continuously replenished with errors, phone calibration and both jog directions while UART errors arrive, a single direct-count MIDI target through the parser, measured-position feedback, no heartbeat requirement, UART-error stop in MIDI mode, and subsequent Phone control.

Before the 1.0.22 fix the continuously replenished event queue never reached the task delay. After the fix each pass processes at most 16 events and at most 128 bytes. This test does not emulate interrupt priority/timing or prove that floating RX caused the physical failure; on-device confirmation remains necessary.
