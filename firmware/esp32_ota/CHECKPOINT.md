# Verified communication checkpoint — December 3, 2026

## Outcomes observed on the physical board

- ESP-IDF 6.1.1 builds and flashes firmware over the CP210x USB UART.
- The earlier serial application answered PING with PONG and rejected HELLO.
- The ESP32 connected to UVA's wahoo network and received an IP address.
- The phone-accessible, password-protected setup network served the Instrument
  setup page and saved an HTTPS update URL.
- After correcting the laptop address on that page, the ESP32 restarted running
  application version **1.0.1** following the Wi-Fi update test.
- The next HTTPS check reported **Already running this version.**

Observed serial messages from the successful final screenshot:

```text
connected to ap SSID:wahoo password:
Running firmware version 1.0.1
Checking for an update...
Already running this version.
```

USB remained connected for power and serial observation. The update was requested
by the installed updater over HTTPS. No motor, MIDI, or Daisy integration was
tested in this work.

## Saved artifacts and verification

The application and server sources are byte-for-byte copies of the working
laptop projects. The exported defaults replace the station example's obsolete
SoftAP-disabled defaults with the settings from the successful build.

Repository packaging checks:

- Fresh ESP-IDF 6.1.1 Kconfig generation matched all **1,164** configuration keys
  from the OTA build and all **772** keys from the USB build.
- Python syntax check passed for the unchanged HTTPS server.
- JavaScript syntax check passed for the setup page.
- The built and served OTA binaries were identical, and the image fits its OTA slot.
- Passwords, private keys, and generated firmware binaries are excluded from Git.
- These checks did not perform another firmware build or flash the board.

Original 1.0.1 application artifact (not committed, because a binary embeds the
private setup password):

- File: `esp32_ota.bin`
- Size: **957,552 bytes**
- SHA-256 of the entire file:
  `1d163ae3d6fdbec57a7146053a2088a7cf5fe9afe95bb466e83ebfeef0c943cf`
- OTA slot size: `0x1a9000` bytes each.
- Slot offsets: `ota_0 = 0x20000`, `ota_1 = 0x1d0000`.

This hash identifies the tested local artifact; a rebuild with a different
password, path, or build metadata can have a different hash.

## Remaining work

This is a successful prototype checkpoint, not unattended-installation readiness.

- Wi-Fi retry count is five; robust reconnection after extended outages is absent.
- Automatic application rollback and first-boot health confirmation are disabled.
- Any different version is accepted, including an older version.
- Updates automatically restart the ESP32; maintenance gating must precede motor
  integration.
- Laptop hosting, DHCP addresses, certificate lifecycle, and departmental network
  ownership need a permanent maintenance plan.
- The current certificate-date validation setting is disabled.
- Interrupted-download, failed-first-boot, network-outage, and long-duration
  reliability tests have not been completed for this checkpoint.

See [README.md](README.md) for setup, USB recovery, HTTPS hosting, phone URL
changes, and the next wireless update procedure.
