# ESP32 Wi-Fi update checkpoint — 1.0.1

On December 3, 2026, the original ESP32 development board connected to UVA's
wahoo network and ran firmware 1.0.1 after an HTTPS update from a laptop.
The phone setup page can change the download address without USB programming.
See [CHECKPOINT.md](CHECKPOINT.md) for the evidence and remaining limitations.
For another laptop, start with [TEAM_HANDOFF.md](TEAM_HANDOFF.md).

This is a communication and firmware-update prototype. It contains no motor
control or MIDI handling. The earlier [USB PING/PONG project](../esp32_usb_ping/)
is a separate firmware image.

## What lives where

- **ESP32:** compiled application, two OTA application slots, and the saved update
  URL in nonvolatile settings (NVS).
- **Laptop:** editable source, compiler tools, and the HTTPS server serving the
  application binary.
- **This repository:** source, portable build settings, setup webpage, public
  trust certificate, server script, and instructions. Private keys, the setup
  password, generated binaries, and personal editor settings are excluded.

The currently working project and server on the original laptop were copied,
not moved. Its live ESP32 and server were not changed by creating this checkpoint.

## Tested hardware and tools

- Original ESP32 target: `esp32`, chip ESP32-D0WD-V3 revision 3.1.
- 38-pin development board, 4 MB flash, CP210x USB-to-UART bridge.
- Windows, VS Code ESP-IDF extension, **ESP-IDF 6.1.1**.
- UART console 115200 baud; COM3 on the test laptop (select your actual port).
- Partition layout: **Two large size OTA partitions**.
- Campus network: `wahoo`, open authentication, empty Wi-Fi password, with the
  board's station MAC registered through UVA's device-registration process.
- USB supplied power and serial monitoring during the successful Wi-Fi update.

The application uses its built-in setup network only for configuring the update
address. Normal downloads use wahoo. The laptop can stay connected to eduroam.

## Prepare a checkout

Open **this directory**, `firmware/esp32_ota`, as the VS Code workspace and select
ESP-IDF 6.1.1. In an ESP-IDF terminal:

```powershell
Copy-Item main/setup_credentials.example.h main/setup_credentials.h
```

Edit `main/setup_credentials.h` and set a private 16-63 character ASCII password.
Do not commit it. The empty template deliberately fails the existing compile-time
check until a password is supplied.

The committed `main/ota_ca.pem` is the **public certificate from the working bench
server**. It is not a private key. To keep updating the already-provisioned board,
the HTTPS server must use the matching certificate/private-key pair. Keep that
private key with the project's trusted maintainers, outside Git.

A new certificate/key pair will not automatically be trusted by the existing
board. Provision its public certificate in firmware using USB, or plan a trust
migration through the existing trusted updater. Do not disable TLS verification
to work around a certificate mismatch.

The exported `sdkconfig.defaults` preserves the tested settings, including
4 MB flash, OTA partitions, wahoo, and setup-AP support. Do not carry over an
unrelated project's `sdkconfig`, which takes precedence over these defaults.

```powershell
idf.py set-target esp32
idf.py build
```

There are two CMake files:

- `CMakeLists.txt` sets project name `esp32_ota` and firmware version `1.0.1`.
- `main/CMakeLists.txt` lists the C source, component dependencies, and embedded
  certificate/webpage.

For a **new board**, the first installation is over USB so it receives the OTA
partition layout and updater:

```powershell
idf.py -p COM3 flash monitor
```

Use the correct COM port. An already-updated board needs only monitoring for the
next wireless update; flashing over USB is not part of the OTA test.
Exit the serial monitor with Ctrl+].

## Phone setup and recovery of the update address

When no address is saved, the ESP32 starts `SlideGuitar-Setup` automatically.
To enter setup later:

1. With BOOT released, tap EN to reset.
2. Wait about one second, hold BOOT for two seconds, then release it.
   The firmware checks for this hold during the first six seconds after boot.
   Holding BOOT while resetting instead enters the ROM USB flashing mode.
3. Join `SlideGuitar-Setup` on a phone using the locally configured password.
   A “no internet” warning is expected.
4. Open **http://192.168.4.1/**.
5. Save the full firmware URL and choose **Save and restart**:

```text
https://LAPTOP-WIFI-IP:8443/esp32_ota.bin
```

Use the laptop's current Wi-Fi IPv4 address from `ipconfig`, not the ESP32's IP
or an address belonging to WSL/VirtualBox. The address is saved in NVS and survives
normal restarts. If the laptop address changes, repeat this setup operation.

## Run the HTTPS server

The preserved server is `tools/ota-server/ota_server.py`. It serves only the
`firmware` subdirectory and disables directory listings.

For the existing bench identity, copy the matching `server-cert.pem` and
`server-key.pem` from the original server's private storage into
`tools/ota-server/`. Both stay outside the served `firmware/` directory.
The public certificate must match `main/ota_ca.pem`; the private key is excluded
from Git.

With the server stopped, publish the built **application** binary:

```powershell
Copy-Item build/esp32_ota.bin tools/ota-server/firmware/esp32_ota.bin
python tools/ota-server/ota_server.py
```

Leave that terminal running. Use another terminal for other commands.
The server listens on TCP port 8443 on all IPv4 interfaces. Keep the laptop awake.

From a second ESP-IDF terminal in this project directory, test HTTPS locally:

```powershell
python -c "import ssl, urllib.request; ctx=ssl.create_default_context(cafile='tools/ota-server/server-cert.pem'); print(urllib.request.urlopen('https://127.0.0.1:8443/ready.txt', context=ctx, timeout=5).read().decode())"
```

Expected response: `HTTPS server ready`. This checks the laptop server and TLS;
it does not prove that the ESP32 can reach it through the campus network.

The ESP32 verifies the expected server identity `esp32-ota-server` against the
embedded public certificate. A changing numeric IP therefore needs a URL change,
not a new certificate, when the same trusted server/key is being used.

## Perform another Wi-Fi update

1. Edit the root `CMakeLists.txt` version, for example to `1.0.2`, and save.
   Keep the project name `esp32_ota`.
2. Build only: `idf.py build`.
3. Stop the HTTPS server with Ctrl+C in its terminal before replacing the binary,
   then run the copy and server commands above.
4. Keep the ESP32 powered and watch its serial monitor. It checks at startup and
   waits 60 seconds between subsequent checks.
5. Look for `Installing version 1.0.2`, then
   `Update installed. Restarting...`, followed after reboot by
   `Running firmware version 1.0.2`.

`Already running this version.` is a successful check with no installation.
The version string is compared for equality, not ordered numerically: the current
prototype will also accept an older, different version. Leave the matching
published binary in place after testing.

## Troubleshooting

- `ESP_ERR_HTTP_CONNECT` or a timeout: check the saved URL against the laptop's
  current Wi-Fi IP, then check that the server is running. The successful test's
  earlier timeout was resolved by correcting the address.
- In PowerShell, `Get-NetTCPConnection -LocalPort 8443 -State Listen` should show
  `0.0.0.0:8443`. This proves a listener exists, not remote reachability.
- If local HTTPS works but the ESP32 still cannot connect, investigate a narrowly
  scoped firewall allowance and campus routing. No firewall change was needed
  for the successful December 3 test.
- Certificate failures require checking the trusted certificate, server key,
  identity, and validation configuration. Changing the URL alone does not
  establish trust in a different server certificate.
- An occasional server-side connection-reset message can accompany the client's
  early abort after detecting an already-running version.

## Before unattended installation

- Replace the five-retry Wi-Fi limit with tested reconnection/backoff.
- Enable bootloader rollback with application health checks; two OTA slots alone
  do not recover automatically from a complete but faulty new application.
- Add maintenance-only update control and version policy. Current updates reboot
  automatically; motor control has not been integrated.
- Use stable lab-managed HTTPS hosting/DNS and maintain certificate/key ownership.
  The bench certificate has a nominal expiry of December 2, 2027. This checkpoint
  has certificate-date checking disabled in its ESP-IDF TLS configuration; a clock,
  expiry validation, and trust-rotation plan remain deployment work.
- Arrange durable departmental network registration and documented ownership.
- Test network outages, server outages, power cycles, interrupted updates, and
  bad-image recovery. Keep a physical USB recovery path accessible.
- Keep future music playback and wired Daisy-to-ESP32 commands independent of
  network availability. Neither Daisy integration nor motor operation is tested here.
- The inherited Wi-Fi example logs the configured network password. It is empty
  for wahoo; remove that logging before using a password-protected station network.

References: [ESP-IDF OTA](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32/api-reference/system/ota.html),
[ESP HTTPS OTA](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32/api-reference/system/esp_https_ota.html).
