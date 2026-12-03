# ESP32 USB PING/PONG baseline

This preserves the earlier working serial communication test from the local
`hello_world` project. It targets the original ESP32 with 4 MB flash using
ESP-IDF 6.1.1.

At 115200 baud, send `PING` followed by Enter; the ESP32 replies `PONG`.
Sending `HELLO` produces `Unknown command: HELLO`.
Commands longer than 31 characters are discarded with an error.
No motor outputs are driven.

Open this directory in VS Code and use an ESP-IDF terminal:

```powershell
idf.py set-target esp32
idf.py build
idf.py -p COM3 flash monitor
```

Select the actual COM port. Exit the monitor with Ctrl+].

This is a **separate USB-only application** and does not contain the Wi-Fi updater.
Flashing it replaces the running OTA application and its partition layout.
The board already running OTA 1.0.1 does not need this baseline flashed again.
For the current Wi-Fi checkpoint, use [esp32_ota](../esp32_ota/).
