# Continue on another laptop

The existing board has already completed a Wi-Fi update and is running 1.0.1.
A new laptop can host its next update without reprogramming the board over USB,
provided the new server uses the same trusted certificate and private key.

## The current maintainer hands over

1. The ESP32 board and a USB data cable.
2. The password for `SlideGuitar-Setup`, privately.
3. The current `esp-ota-server` folder through a private transfer:
   - `server-cert.pem`
   - `server-key.pem` (private; never put this in Git or a public team channel)
   - `firmware/esp32_ota.bin` (the tested 1.0.1 binary)
   - `firmware/ready.txt`
   - `ota_server.py`
4. The board's network-registration ownership/contact and the link to this
   checkpoint branch. Do not share personal UVA account credentials.

On the original Windows laptop the private server folder is
`$env:USERPROFILE\esp-ota-server`, and the setup password is defined in
`$env:USERPROFILE\esp-projects\esp32_ota\main\setup_credentials.h`.
The generated binary embeds that setup password, so transfer it privately too.
None of these private credentials or the binary were added to this repository.

## First check on the new laptop: reach the existing version

1. Connect the laptop to the campus network (eduroam was used in the successful
   test). Keep the board's wahoo registration active.
2. Install ESP-IDF **6.1.1** and the Espressif VS Code extension. The extension
   alone does not install all compiler tools. Docker/Dev Containers is optional.
3. Open the project directory `firmware/esp32_ota` in VS Code.
4. Put the handed-over `server-cert.pem` and `server-key.pem` in
   `tools/ota-server/`, and the handed-over 1.0.1 binary in
   `tools/ota-server/firmware/`. Leave the tracked public `main/ota_ca.pem`
   unchanged; it must match the server certificate.
5. In an ESP-IDF terminal run:
   `python tools/ota-server/ota_server.py`.
   Leave that terminal running. Use the README's local HTTPS readiness check.
6. Find the new laptop's Wi-Fi IPv4 address. Using the board's phone setup page,
   save `https://NEW-LAPTOP-IP:8443/esp32_ota.bin`.
   The README explains the EN/BOOT sequence for entering setup mode.
7. Watch the ESP32 monitor at 115200 baud on its actual COM port.
   `Already running this version.` confirms a successful HTTPS check against
   the server's existing 1.0.1 image; no reinstall is needed.

A new laptop can have different firewall rules. If it times out, check the saved
address and local server first, then investigate a narrowly scoped inbound rule
for the board's IP and TCP 8443. Do not disable the firewall.

## First new firmware from the new laptop

1. Copy `main/setup_credentials.example.h` to `main/setup_credentials.h` and
   set the same private setup-network password.
2. Follow the README to select target `esp32` and build with ESP-IDF 6.1.1.
3. Change root `CMakeLists.txt` to version `1.0.2` and build.
4. Stop the HTTPS server, replace the served application binary with
   `build/esp32_ota.bin`, then restart the server.
5. Confirm `Running firmware version 1.0.2` after the board updates and restarts.

Do not use the USB Flash command to demonstrate this wireless update.
The USB cable can supply power and display logs throughout.

If the matching server private key is unavailable, changing only the address
will not work. Provision a new certificate/key pair and update the board's trust
configuration through an intentional USB setup or a planned trust migration.
Coordinate that separately rather than disabling certificate checks.

The next work is reliability and recovery, followed by motor integration.
This checkpoint does not implement motor control or Daisy/MIDI communication.
