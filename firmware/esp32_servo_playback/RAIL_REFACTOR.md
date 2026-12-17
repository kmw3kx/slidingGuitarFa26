# Rail interface — 1.0.50-dev

Offline development only. Not flashed or physically tested.

The .49 installed source remains in ../esp32_servo_scheduler. Its PCA initialization failed during the isolated USB bench test; this refactor does not claim to fix that electrical/driver issue.

## Boundary

rail_controller.c/.h owns the axis instance, encoder observation, calibration/move/Stop/recovery commands, manual-jog progress checks and rail status snapshots. All interface timestamps are microseconds; it translates to milliseconds for the unchanged axis algorithm. It returns requested direction/duty without accessing GPIO, I2C, timers, networking, servos or music.

The controller still owns the shared mutex, hardware sampling/PWM, tickets and leases, shared Stop, startup scheduling, and legacy MIDI/chord/blues coordination. No new concurrency or chord cycling is enabled. Musical scheduling and servo motion remain separate modules, and musical servo playback still skips rail/encoder processing.

axis_control.c/.h and its speed/correction tuning are unchanged. UI, web API, PCA driver, settings, pins and calibration format are unchanged. No promise is made that this fixes the physical rail fidgeting.

## Verification

All 21 C suites and six JavaScript suites pass. All 48 rail comparisons match .49; all 360 musical comparisons match .48. ESP-IDF 6.1.1 builds successfully. All 62 staged main files and four embedded UI assets match source exactly; the partition table matches installed .49. All 142 frozen .49 source/test/tool files and all 123 frozen .48 baseline files remain unchanged. See BUILD_VALIDATION.json, validation/equivalence.json and validation/rail-equivalence.json. RAIL_BASELINE.json freezes .49 source/tests/tools. Existing .48 music comparisons are retained. New rail comparisons run the same integration harness against .49 and .50 at simulated 2 ms ticks. New module tests check independent instances, invalid-read retention, value snapshots, fault recovery, jog thresholds and time units.

Build stage: %LOCALAPPDATA%/Temp/slideguitar-servo-rail-1.0.50. Build only; no flash or device connection is part of this work.

## Using the interface

1. The coordinator takes the existing controller mutex and reads the encoder.
2. `rail_controller_observe` stores validity and A/B levels, retaining the last good count on failure.
3. The coordinator applies existing ownership, encoder-validity, output-fault and timing guards, then calls `calibrate`, `move`, `hold_begin` or `recover`.
4. `rail_controller_tick` returns a direction/duty request for the unchanged hardware adapter. `hold_check` requests a stop if jog progress stalls or reverses unexpectedly.
5. `rail_controller_state` returns a value snapshot, so consumers cannot mutate the live axis through the status interface.
6. Common Stop clears the rail plan and separately switches off the actual outputs. A software Stop is not a measurement of physical rest.

The rail module does not apply motor power, enforce caller ownership, or start background work. An invalid encoder sample is retained as invalid; the coordinator keeps its existing fault/Stop policy. Module fields are exposed for static allocation and white-box test fixtures, but production consumers must use the interface. `tools/verify_rail_build.py` checks that the coordinator does not access the internal fields or call the axis commands directly.

## Repeat offline verification

From the repository root, use the installed Python and libtcc paths from the existing .49 workflow:

```powershell
& 'C:\Espressif\tools\python\python.exe' -X utf8 .\firmware\esp32_servo_rail\tools\test_servo.py --dll "$env:LOCALAPPDATA\Temp\slideguitar-tcc\tcc\libtcc.dll"
& 'C:\Espressif\tools\python\python.exe' -X utf8 .\firmware\esp32_servo_rail\tools\test_rail_equivalence.py --dll "$env:LOCALAPPDATA\Temp\slideguitar-tcc\tcc\libtcc.dll"
& 'C:\Espressif\tools\python\python.exe' -X utf8 .\firmware\esp32_servo_rail\tools\test_music_equivalence.py --dll "$env:LOCALAPPDATA\Temp\slideguitar-tcc\tcc\libtcc.dll"
& 'C:\Espressif\tools\python\python.exe' -X utf8 .\firmware\esp32_servo_rail\tools\prepare_build.py
& "$env:LOCALAPPDATA\Temp\slideguitar-servo-rail-1.0.50\build_combined.cmd"
& 'C:\Espressif\tools\python\python.exe' -X utf8 .\firmware\esp32_servo_rail\tools\verify_rail_build.py
```

The build verifier also reads `validation/refactor-tests.log`; retain the test run output there when regenerating the validation report. Trace comparisons use rolling 64-bit digests, not a formal equivalence proof. Physical rail stopping accuracy, electrical behavior, and servo motion still require bench testing after reassembly.

## Built artifact

Version: `1.0.50-dev`. Application: 1225872 bytes. SHA-256: `49e75b7029a168c251b1349d701b80355e23aa43b9d83ab50f1ded2b9ca41269`.

Image: `%LOCALAPPDATA%/Temp/slideguitar-servo-rail-1.0.50/build/esp32_ota.bin`. This image has not been installed. No board communication, reset, motion command or flash was performed during this refactor.
