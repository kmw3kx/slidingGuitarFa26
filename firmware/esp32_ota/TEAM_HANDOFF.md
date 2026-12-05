# Continue on another laptop or phone

The tested board is running **1.0.6**. It now supports phone motor control,
encoder feedback, startup calibration and requested positions. Its startup
calibration flag is enabled; power-on causes a full-travel calibration.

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
number, e.g. 1.0.7. A new laptop has a different IP and may have different firewall
rules. If the matching server key is unavailable, plan a trust change through USB
or the existing trusted updater; changing the download address alone cannot make
a new certificate trusted.

Keep the board's UVA registration active and document its maintainer. For the
long-lived installation, arrange lab/department ownership and permanent hosting.
Daisy song playback and wired commands remain future integration work.
