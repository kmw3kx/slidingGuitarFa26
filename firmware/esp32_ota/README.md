# ESP32 phone control and smooth positioning — 1.0.8

This extends the ESP-IDF 1.0.6 carriage checkpoint tested on December 4, 2026.
Version 1.0.7 added two saved positions and a midpoint return after calibration.
Version 1.0.8 adds a continuous, slower approach in place of correction pulses. A phone can hold the motor in either direction, read the encoder, calibrate
travel, and command a position. It retains the earlier HTTPS firmware updater.

Start with [WIRING.md](WIRING.md) and the phone procedure below. See
[CHECKPOINT.md](CHECKPOINT.md) for measured results and [TEAM_HANDOFF.md](TEAM_HANDOFF.md)
for another laptop. The earlier sketches elsewhere in the repository are separate
applications; their pin assumptions and startup behavior may differ.

**Current validation:** the team confirmed 1.0.7 midpoint return and both saved
notes on the instrument. Version 1.0.8 was installed over USB and startup-verified
on December 5, 2026 with motor power off. The team then reported that the smoother
approach works. Measured stopping error, pitch repeatability and saved-note
power-cycle results remain unrecorded. See CHANGELOG.md for test details.

## Run the existing board from a phone

1. Keep the full travel path clear. Power the ESP32 from USB and the motor from its
   separate 12 V supply. USB may be a suitable power adapter; a laptop is not
   required for phone control.
2. Join **SlideGuitar-Setup** with the privately shared password. A no-internet
   warning is expected. Only one phone/client can join at a time.
3. Open **http://192.168.4.1/** and confirm firmware **1.0.8** after installing this build. Reload the page after
   an update. Use **Send PING** for a connection check.
4. Check **Mechanism is clear to move — enable controls**. Hold a direction button
   to move; release to stop. Confirm encoder counts change with carriage motion.
5. Select **Calibrate travel + enable at startup**. It finds the zero end and then
   the maximum end using encoder motion stopping. It then returns to the middle of the newly measured range.
6. Enter a whole-number position between zero and the displayed maximum and select
   **Move to position**. Position units are quadrature encoder counts, not mm or
   musical notes. The current stopping tolerance is ±10 counts.

**Startup motion:** a fresh board does not calibrate automatically until the
calibration button is used. That button also saves the startup-calibration setting.
Once enabled, each normal phone-mode boot starts a full-travel calibration after a
five-second delay, even without a phone connected. This includes the reboot after
an update. **Disable startup calibration** stops motion and clears that setting.
**Stop** cancels the current motion/countdown, but does not clear the saved setting.
The tested board now has startup calibration enabled.

Moving away from the page, losing the phone connection, or selecting Stop cancels
motion. A held move needs continuing requests and stops when its 350 ms lease
expires; each continuous hold is also limited to eight seconds. Calibration and
position moves have separate time limits. The normal drive setting is 80% PWM.
Stopping turns both driver inputs off and coasts; it is not an active brake.

A disabled calibration button usually means controls are not enabled, the page
has not received encoder status, or the mechanism is still busy/in cooldown.
Read the status on the page before trying again.

## Smooth target approach

Position moves run at up to 80% PWM, reducing duty toward 45% over the final fifth
of calibrated travel. The floor retains torque against friction; it is initial
tuning, not a measured minimum. Manual holds and endpoint calibration remain
at 80%. After entering ±10 counts, drive turns off and position is checked after
coasting. No correction-pulse train is issued. If coast leaves the target band,
a visible fault requires recalibration and review of approach tuning.

`APPROACH_MIN_DUTY` and the bounded approach zone in `main/axis_control.c` are
the initial tuning controls. These simulations do not establish physical stopping
accuracy or pitch accuracy. Test short and long moves in both directions before
using the two positions in a musical pattern.

## Two saved notes

After calibration, use a held move or enter a position to place the carriage.
When it has stopped, select **Save current as Note 1** or **Save current as Note 2**.
Then enable controls and select **Go to Note 1/2** to return there. The Stop button
beside the notes cancels movement. **Replace Note 1/2 with current** overwrites
only that note, without moving the carriage.

Positions are stored on the ESP32 in NVS, not just in the phone browser. Power-off,
page reload and normal firmware updates preserve them. Calibration does not
change the saved counts. The next boot must complete calibration before a note
can move. A saved position beyond a newly measured maximum is shown as out of
range and cannot move until replaced. Erasing NVS/flash clears the notes.

The labels are Note 1 and Note 2; no pitch detection or automatic string tuning
is implemented. Use a tuner when choosing musical positions. Calibration always
returns to the midpoint independently of these notes.

## Build on a laptop

Tested with **ESP-IDF 6.1.1**, original ESP32 target, 4 MB flash and the
**Two large size OTA partitions** layout. Open this directory as the VS Code
workspace and select the installed ESP-IDF environment. Dev Containers is optional.

In an ESP-IDF terminal:

```powershell
Copy-Item main/setup_credentials.example.h main/setup_credentials.h
```

Set a private 16–63 character ASCII setup-network password in the copied header.
Use the existing password when maintaining the current board. The empty example
intentionally fails compilation until configured. The real header is ignored by
Git. Compiled binaries contain the password and must also be transferred privately.

```powershell
idf.py set-target esp32
idf.py build
```

The tracked `sdkconfig.defaults` is exported from the working build. Do not copy
an unrelated project's `sdkconfig`, which overrides these defaults. The root
`CMakeLists.txt` sets project name/version; `main/CMakeLists.txt` lists sources,
dependencies and the embedded page/certificate. Keep project name `esp32_ota`.

The source is split into:

- `station_example_main.c`: Wi-Fi modes, HTTP routes, saved settings and HTTPS OTA.
- `motor_control.c`: PWM output, timed holds, command tickets and motor supervision.
- `encoder.c`: hardware quadrature pulse counting on GPIO 32/33.
- `axis_control.c`: calibration, midpoint return and position-move state machine.
- `saved_positions.c`: two persistent NVS note positions.
- `setup_page.html`: the phone interface embedded in the firmware.

## USB installation and recovery

For a new board, USB installation supplies the bootloader, partition table and app:

```powershell
idf.py -p COM3 flash monitor
```

Select the actual COM port on your laptop. Exit the monitor with **Ctrl+]**.
If automatic programming reset fails, hold BOOT while the uploader connects and
release it once writing begins. A normal reset after BOOT is released starts the app.

Keep motor power off during installation until the wiring is ready. An ordinary
flash preserves NVS settings, including startup calibration; updating an existing
board does not restore the fresh-board no-motion default. Erasing all flash loses
the saved settings. No new flash is needed just to use the existing phone interface.

## Wi-Fi firmware updates

Phone control uses the ESP32's own network. **wahoo is a separate maintenance mode**:
normal phone mode does not check for updates or connect to wahoo. The laptop may
stay on eduroam when hosting an update for a registered wahoo device.

The public `main/ota_ca.pem` is the bench server certificate, not a private key.
An existing board trusts that identity. The server needs the matching
`server-cert.pem` and `server-key.pem`, transferred privately between maintainers.
Place them beside `tools/ota-server/ota_server.py`, outside its served
`firmware/` directory. They are ignored by Git.

1. Change the root project version to a new value, e.g. **1.0.8**, and build.
2. Stop the HTTPS server before replacing its application binary, then run:

```powershell
Copy-Item build/esp32_ota.bin tools/ota-server/firmware/esp32_ota.bin
python tools/ota-server/ota_server.py
```

3. Leave the server terminal open. On the phone, expand **Firmware update settings**,
   enter `https://LAPTOP-WIFI-IP:8443/esp32_ota.bin`, and select **Save and use wahoo**.
   This stops the drive, saves the URL and restarts into maintenance mode. Phone
   control becomes unavailable while it is on wahoo.
4. The ESP32 checks at startup and then at 60-second intervals. A successful update
   saves phone mode and reboots into SlideGuitar-Setup. Rejoin that network and
   confirm the new version. Startup calibration will run if previously enabled.

`Already running this version.` means the offered version equals the running
version; it does not install anything or return to phone mode. Any different
version is currently accepted, including an older one. An interrupted/failed
attempt leaves the current image running, but faulty-image boot recovery is not
implemented.

To return from maintenance mode manually: reset with BOOT released, wait about
one second, then hold BOOT for two seconds within the first six seconds after boot.
Release it. Holding BOOT *during* reset instead selects USB programming mode.

The phone can change the saved update address without USB. It cannot upload a
firmware file directly in this version. The phone page is embedded in the app, so
page changes require a firmware update, via Wi-Fi or USB.

From another terminal, check the local server:

```powershell
python -c "import ssl, urllib.request; ctx=ssl.create_default_context(cafile='tools/ota-server/server-cert.pem'); print(urllib.request.urlopen('https://127.0.0.1:8443/ready.txt', context=ctx, timeout=5).read().decode())"
```

Expected: `HTTPS server ready`. A local check does not prove campus reachability.
For timeouts, check that the server is running and that the saved URL uses the
laptop's current Wi-Fi IP. DHCP can change it. Investigate a narrowly scoped
firewall/routing issue if local checks pass. Changing the IP does not require a
new certificate when the trusted server identity/key remain the same; the client
checks the identity `esp32-ota-server`. Do not disable identity verification.

## Scope and next work

The bench has independent directional limit cutoffs. Firmware infers the ends
from stopped encoder motion; it cannot distinguish a switch from a mechanical jam.
Calibration requires observed movement, bounds each leg to five seconds and rejects
implausibly short travel, but these checks do not make it an unattended safety system.
See [WIRING.md](WIRING.md) before reproducing this setup.

Next: measured note mapping with a tuner and wired Daisy/MIDI
commands. The Daisy is intended to hold songs; this firmware does not yet implement
MIDI, automatic pitch mapping, timed musical trajectories or long-duration qualification.

Deployment work also remains: durable network ownership/hosting, tested reconnect
and outage behavior, rollback/health checks, version policy and certificate rotation.
The current bench TLS configuration does not check certificate dates, and the
inherited station example logs its configured Wi-Fi password (empty for wahoo).
The motor endpoints exist only on the password-protected AP, not the campus listener.

References: [ESP-IDF OTA](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32/api-reference/system/ota.html),
[ESP HTTPS OTA](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32/api-reference/system/esp_https_ota.html).

## Regression checks

See [tests/README.md](tests/README.md) for hardware-free midpoint, storage and
phone-interaction tests. Physical results from 1.0.6 remain recorded separately
in CHECKPOINT.md; they are not a hardware qualification of the new 1.0.7 behavior.
