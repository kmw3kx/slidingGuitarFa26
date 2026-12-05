# Continue on another laptop or phone

**Working checkpoint: 1.0.14; team confirms the blues loops.**
BOOT-assisted USB upload passed all four image hash checks. Startup confirmed
1.0.14, encoder and SlideGuitar-Setup; motor power stayed off. USB is closed and
the charger port was released. The team reports the previous
1.0.13 works and the blues reaches V at the end. They requested repeating playback.
1.0.14 wraps V back to I on the same bar clock until Stop, retaining 1.0.13 movement
tuning and ±30-count tolerance. Software tests cover three complete choruses,
turnaround cancellation, contact loss and the phone display. The team subsequently
confirmed physical looping, but reports perceived uneven chord durations. Some
chords span two bars; travel begins on each change boundary and uses part of the
new bar. Physical arrival timing and pitch still need measurement.

**Previous installation: 1.0.11.** USB installation and startup were verified
on December 5, 2026 with motor power off. The serial port has been released;
physical calibration and chord tests are pending.

The user confirmed calibration travels toward the motor, then away from the motor.
The far limit is the intended I-chord end. 1.0.11 stops there after measuring the
range, without returning to the middle. The phone now has I / IV / V immediately
above motor control, a persistent Stop button, collapsible tuning/settings and
explicit recovery instructions. Saved chord counts are preserved.

1.0.10 was installed and startup-verified on December 5 with motor power off.
The team subsequently reported a no-progress fault just after reaching what looks
like the midpoint. Clear fault works but invalidates calibration; chord buttons
then require successful recalibration. The exact failed position has not been
measured. 1.0.11 adds fault snapshots without changing drive tuning or thresholds.

Next: with travel clear and motor power restored, refresh the page, calibrate,
verify it stays at the far limit, then test the three saved chords individually.
If startup calibration faulted while motor power was off, clear the fault,
enable controls and recalibrate. Saved chords are retained.

The tested 1.0.8 checkpoint is pushed as commit 3f1ec31 on
codex/esp32-smooth-control-1.0.8. Later work is on codex/esp32-three-chord-blues-1.0.9.
Startup calibration is enabled, including after an update; do not reset/upload
while teammates are working on the mechanism.

## Use the existing board without building

Receive the wired mechanism and the SlideGuitar-Setup password privately. Follow
[WIRING.md](WIRING.md), power the ESP32 and motor, join that network and open
http://192.168.4.1/. A laptop, wahoo connection and running HTTPS server are not
needed for normal phone control. Only one client can join the AP at once.

The reported bench range was 2320 counts, then 2327 after a power cycle. Do not
hardcode either value: use the current calibration result. Counts are not mm.

## Develop on another laptop

1. Get this repository branch and install ESP-IDF **6.1.1** plus the VS Code extension.
2. Open `firmware/esp32_ota` as the workspace.
3. Copy `main/setup_credentials.example.h` to `main/setup_credentials.h` and set
   the privately supplied password. Follow the README build instructions.
4. The editable source is on the laptop/repository; the board holds the compiled
   application and saved settings. The embedded phone UI is part of the firmware.
5. For a USB installation, select the new laptop's actual COM port. An existing
   startup-calibration setting survives an ordinary flash.

## Maintain Wi-Fi updates

Privately transfer the existing HTTPS server's matching certificate and private
key, and optionally its tested binary. On the original laptop the folder is
`$env:USERPROFILE\esp-ota-server`. The setup password is in
`$env:USERPROFILE\esp-projects\esp32_ota\main\setup_credentials.h`.

The public certificate is already in `main/ota_ca.pem`. Place the handed-over
`server-cert.pem` and `server-key.pem` beside `tools/ota-server/ota_server.py`.
The key and binary (which embeds the setup password) must not be published to Git.
Do not share personal UVA login credentials.

Follow the README's build/publish/Save-and-use-wahoo procedure with a new version
number, e.g. 1.0.8. A new laptop has a different IP and may have different firewall
rules. If the matching server key is unavailable, plan a trust change through USB
or the existing trusted updater; changing the download address alone cannot make
a new certificate trusted.

Keep the board's UVA registration active and document its maintainer. For the
long-lived installation, arrange lab/department ownership and permanent hosting.
Daisy song playback and wired commands remain future integration work.
