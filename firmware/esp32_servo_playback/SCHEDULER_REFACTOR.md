> Historical .49 scheduler extraction notes. Current .50 work is documented in [RAIL_REFACTOR.md](RAIL_REFACTOR.md).

# Scheduler / servo separation — 1.0.49-dev

**Development copy only. Do not flash while the instrument is disassembled.**
The preserved source baseline is `../esp32_servo_refactor` (.48, built but not physically tested or installed). Last verified installed firmware is .47. This directory does not replace either baseline.

## Verification completed

The isolated 1.0.49-dev image builds successfully. All 20 C suites and six JavaScript suites pass. All 360 differential scenarios match the .48 observable traces. The 123 recorded baseline source/test files are unchanged; all 60 staged main files match the development source. The UI assets are byte-identical to .48 and embedded exactly in the new image. Hardware-driver, calibration-storage and rail algorithm files are unchanged; the partition table is unchanged. See `BUILD_VALIDATION.json` and `validation/equivalence.json`.

Subsequent isolated bench installation: 1.0.49-dev was installed over USB COM3 and confirmed by serial startup and live firmware diagnostics. Startup rail motion remains disabled. PCA initialization failed with error 264 at the PCA sleep register, so no movement commands were sent and physical validation remains pending. See validation/installation.json and validation/usb-startup.log. The .48 source and image remain separate and untouched.

## Responsibility boundary

- `main/music_scheduler.c/.h`: owns musical transport state, fixed deadlines, string selection/order, rests, accents, and live timing transitions. It produces `pluck_event_t` values. No rail, ESP-IDF, GPIO, I2C, PWM, calibration, or motion-plan access.
- `main/pluck_event.h`: a shared value containing selected string mask, absolute per-string start times, and commanded crossing duration.
- `main/servo_motion.c/.h`: owns saved arc snapshots, per-string crossing parity, deferred starts, and trajectory plans. It generates pulse commands using the existing strum planner. It knows no BPM, pattern, rail position, network owner, or browser state.
- `main/controller/motor_music.inc`: integrates those modules under the existing controller mutex. It checks ownership/lease and driver state, handles deadline/readiness faults, performs I2C requests through the unchanged excitation layer, and uses the common Stop path.

The two new modules compile as separate C files, not .inc fragments. They take caller-owned instances; no shared internal globals. Other legacy controller features still use .inc files. This refactor deliberately stops at musical scheduling and its servo execution.

## Preserved behavior

Public HTTP endpoints, structs, strings, UI assets, saved-setting format, GPIOs, rail algorithms, PWM driver, trajectory interpolation, ranges, count-in, signed offsets, order choices, eight-step picking, accents, and current Stop/fault behavior are preserved. Each servo reverses on its own actual event; its order in a strum does not determine direction. Servo 6 remains lowest, 1 highest.

## Verification

`REFACTOR_BASELINE.json` records the original .48 source/test hashes. `tools/test_music_equivalence.py` refuses to compare if those change. The same test harness compiles once with .48 and once with this refactor. It records per-case rolling digests of every 2 ms public-state sample, timestamped PWM output request and Stop, API result, rail output, and encoder read count.

360 cases cover four patterns, all orders, three tempos, reversed arcs, timing edits, rests/pinches/accents, Stop/restart, expired lease, driver/write failures, pending writes, and missed deadlines. See `validation/equivalence.json` and the two trace files. Matching simulations are evidence of preserved software behavior, not a formal proof or evidence of physical plucking.

`tools/test_servo.py` retains the existing C/JS suites and adds an independent-instance test for the scheduler and servo execution modules. Existing assertions were redirected to their new state owners without changing their intent. UI code is byte-identical to .48; no new browser behavior is introduced.

## Build / review

Run this copy's `tools/prepare_build.py`, then `%LOCALAPPDATA%/Temp/slideguitar-servo-scheduler-1.0.49/build_combined.cmd`. This uses an isolated build stage. No upload command is part of this work.

Before any future installation, review the diff, confirm the current source/artifact hashes, and wait for user authorization to resume hardware work. After reassembly, verify Stop, individual motion and reversal, together/alternating/sequential patterns, live timing edits, and picking rests/accents. Keep .47 and .48 artifacts available as separate reference points.

The copied Wi-Fi updater does not infer an image for the `-dev` version suffix. Any future installation needs an explicit reviewed image path after the hardware pause is lifted.
