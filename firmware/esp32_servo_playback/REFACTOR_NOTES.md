# 1.0.38-servo: refactor of 1.0.37-servo

Built December 11, 2026. **Not flashed and not tested on the instrument.**
It is meant to behave exactly like 1.0.37. The rail fidgeting is therefore still there.

## Where things are now (all under `main/`)

| To change... | Open |
| --- | --- |
| Rail motion tuning (speed, tolerance, corrections) | `axis_control.c` (untouched) |
| 2 ms control loop, jog, calibrate, move | `motor_control.c` |
| Blues clock and chord order | `controller/motor_blues.inc` (chord order is in `motor_control.c`) |
| Servo strumming | `controller/motor_strum.inc` |
| Move to chord, then strum | `controller/motor_chord.inc` |
| MIDI / Daisy movement | `controller/motor_midi.inc` |
| Stop and motor outputs | `controller/motor_outputs.inc` |
| Which URL does what | `web/web_server.c` |
| Phone button handlers | `web/web_motor.c`, `web/web_servo.c`, `web/web_playback.c` |
| Startup and Wi-Fi | `station_example_main.c` |
| Saved on/off settings, old wahoo updater | `settings.c`, `ota_pull.c` |

The `.inc` files are pasted into `motor_control.c` when it compiles, so they share its
variables. Edit them like any C file, but do not add them to `CMakeLists.txt`.
VS Code may underline things in them that compile fine.

## What I checked

- All 108 functions from the two split files have unchanged text (apart from dropping `static`
  where another file now calls them).
- ESP-IDF 6.1.1 builds both 1.0.37 and 1.0.38 from a placeholder password file. The new image is
  352 bytes larger, from calls that now cross files.
- Host tests: 23 suites pass and 2 fail, identically before and after. Both failures come from
  running on Linux (a compiler warning in `test_servo_travel.c`, and a Windows-only flag in
  `test_wifi_tools.py`). I also had to turn off one other gcc warning (`sign-compare`), which
  stops `tools/test_servo.py --cc gcc` early on the original code too. That Wi-Fi file's one network-layout test passes when run alone.
- I updated that network-layout test, `check_motion_project.py`, the version number and the build
  staging folder name to match the new layout.

## Build and flash (from the repository folder)

```powershell
& 'C:\Espressif\tools\python\python.exe' .\firmware\esp32_servo_refactor\tools\prepare_build.py
& "$env:LOCALAPPDATA\Temp\slideguitar-servo-1.0.38\build_combined.cmd"
```

Then connect to SlideGuitar-Setup and run:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\firmware\esp32_servo_refactor\tools\Update-ESP32.ps1 -Image "$env:LOCALAPPDATA\Temp\slideguitar-servo-1.0.38\build\esp32_ota.bin"
```

To go back, flash your 1.0.37 build the same way.

## First test on the instrument, in this order

1. Page loads and shows 1.0.38-servo.
2. **Stop all motion** works while something is moving.
3. Calibrate the rail, then visit each saved chord.
4. Strum one servo, then two.
5. **Move to chord & strum once**.
6. Blues loop.

## Noticed but left alone

- The playback menu still says "sweep both strings once per bar", but only the selected servo strums.
- `setup_page.html` (80 KB) is the next file worth splitting. It needs new web routes, so it
  should be its own change.

## Independent Windows review — December 12, 2026

The 18 C suites and five JavaScript suites pass using the local Windows libtcc test runner. All nine PowerShell Wi-Fi updater integration tests also pass. The ESP-IDF 6.1.1 staged build completes successfully. The staged main files and embedded HTML/JavaScript match this source, and the private setup credentials match the configured local credentials (not printed in the report).

An independent function-body comparison covered 107 recognized functions from the original motor_control.c and station_example_main.c, with no missing or changed bodies after ignoring removal of static. This is evidence for the extraction, not a formal equivalence proof. The axis, encoder, excitation, strum planner, travel and saved-position implementations, and all three UI assets compared exactly with .37.

No production source changes, flashing or hardware motion were performed in this review. The refactor preserves the .37 fidgeting; correcting that behavior remains separate work. Current encoder/PCA power and wiring need physical confirmation before mechanism testing. See validation/1.0.38-independent-review.json for exact image identity and checks.

## December 12: .39 feature development

Musical servo transport is added in controller/motor_music.inc, with web routes in web_servo.c and browser controls in music_panel.js. This is new behavior after the reviewed .38 refactor, not part of that behavior-preservation review. Source and exact artifact evidence are recorded in BUILD_VALIDATION.json.
