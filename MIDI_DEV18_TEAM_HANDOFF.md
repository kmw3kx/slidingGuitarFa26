# MIDI dev18: teammate setup and testing

[Download the complete dev18 source package](SlideGuitar_MIDI_dev18_source.zip).

Extract the ZIP into your working copy of this repository. It contains the full ESP32 project, protocol code, tests, build tools, and documentation under firmware/esp32_midi/. Private setup credentials and compiled firmware binaries are excluded.

# Start here: Daisy / ESP32 MIDI test

December 6, 2026. ESP32 diagnostic firmware: **dev18 / 1.0.18**.

The ESP32 application builds successfully. Flashing, the startup self-test, and
the two-board communication tests have not yet been reported as passing.
Incoming MIDI currently updates the ESP32 readout only. Motor movement remains
under the existing phone controls. Connecting received targets to motion is a
later change, after this link is tested.

## What the Daisy teammate needs to add

Add a UART MIDI handler alongside the existing Daisy application. Daisy sends
requested slide position and receives measured encoder position. Keep the two
values separate; do not echo measured feedback back as a new request.

| Connection | Daisy | ESP32 |
| --- | --- | --- |
| Target to ESP32 | D13 / PB6 / USART1 TX | GPIO16 RX |
| Feedback to Daisy | D14 / PB7 / USART1 RX | GPIO17 TX |
| Common reference | GND | GND |

These are Daisy digital pin names, not physical header numbers. Use direct 3.3 V,
non-inverted UART signals, **31,250 baud, 8N1**, and **MIDI channel 1**.
This connection does not use the DIN MIDI current-loop electrical interface.
Use USB for debug text so it is not mixed into the UART MIDI byte stream.

## Minimal libDaisy integration sketch

The following is an integration example for the teammate to compile in the existing
Daisy project; it has not been built or bench-tested as Daisy firmware in this work.
Initialize it after the existing hardware initialization. Call `PollEspMidi()`
regularly from the main loop, alongside the existing USB-host processing. Perform
UART sends and diagnostic printing from the main loop rather than the audio callback.

```cpp
#include "daisy_seed.h"
#include "hid/midi.h"
using namespace daisy;

MidiUartHandler espMidi;
uint16_t measuredSlideRaw = 0; // Unsigned 0..16383; valid only with current status.
uint8_t slideStatus = 0;
bool haveSlidePosition = false;
uint32_t lastSlidePositionMs = 0;
uint32_t lastSlideStatusMs = 0;

void InitEspMidi()
{
    MidiUartHandler::Config cfg;
    cfg.transport_config.periph = UartHandler::Config::Peripheral::USART_1;
    cfg.transport_config.tx = seed::D13;
    cfg.transport_config.rx = seed::D14;
    espMidi.Init(cfg);
    espMidi.StartReceive();
}

void SendSlideTargetRaw(uint16_t raw)
{
    if (raw > 16383) return;
    uint8_t bytes[3] = {0xE0, static_cast<uint8_t>(raw & 0x7F),
                      static_cast<uint8_t>((raw >> 7) & 0x7F)};
    espMidi.SendMessage(bytes, 3);
}

void PollEspMidi()
{
    espMidi.Listen();
    while (espMidi.HasEvents()) {
        auto event = espMidi.PopEvent();
        if (event.channel != 0) continue; // Library index 0 = MIDI channel 1.
        if (event.type == PitchBend) {
            measuredSlideRaw = static_cast<uint16_t>(event.AsPitchBend().value + 8192);
            lastSlidePositionMs = System::GetNow();
            haveSlidePosition = true;
        } else if (event.type == ControlChange) {
            auto cc = event.AsControlChange();
            if (cc.control_number == 119) {
                slideStatus = cc.value;
                lastSlideStatusMs = System::GetNow();
                if (slideStatus == 0 || slideStatus == 127) haveSlidePosition = false;
            }
        }
    }
}
```

Before using `measuredSlideRaw`, require `haveSlidePosition`, status 1/2/3, and
fresh status and position timestamps. For this diagnostic test, a 1.5 s freshness
limit is suitable for the 500 ms refresh interval. Use unsigned timestamp
subtraction to handle timer wrap. This example only records data; it does not
change audio processing or add a motion-control connection.

## Exact test messages and scaling

`SendSlideTargetRaw()` takes an unsigned value. MIDI pitch bend is repurposed as
absolute physical slide position over the calibrated travel, not a small musical
interval around a Note On. No Note On is required for this private position link.

| Requested position | Unsigned raw value | Signed-library equivalent | Wire bytes (hex) |
| --- | ---: | ---: | --- |
| Calibrated start | 0 | -8192 | `E0 00 00` |
| Approximately halfway | 8192 | 0 | `E0 00 40` |
| Calibrated maximum | 16383 | 8191 | `E0 7F 7F` |

Send the complete three-byte message: status, least significant 7 bits, most
significant 7 bits. libDaisy's received `AsPitchBend().value` is signed, so add
8192 once to obtain the unsigned coordinate. Its channel index is zero-based.

The ESP32 maps raw position to counts as
`round(raw * max_counts / 16383)`, using the current calibrated span. Feedback
uses `round(measured_counts * 16383 / max_counts)`. Around 2,300 encoder counts
fit comfortably into the 16,384-code transport range. Equal raw increments mean
equal distance; musical pitch/fret spacing needs a separate mapping. Increasing
the raw number need not mean increasing musical pitch.

## What comes back from the ESP32

- Channel 1 pitch bend is actual measured position, not the last requested target.
- Changing position is sent at up to 50 Hz, with a final update on state changes
  and a stationary refresh every 500 ms.
- Position messages pause before calibration, during faults, or outside the
  calibrated span. Do not interpret a quiet link as a measured position of zero.
- Channel 1 CC119 (`B0 77 value`) reports status on transitions and every 500 ms:

| CC119 value | Meaning |
| ---: | --- |
| 0 | Position unavailable |
| 1 | Position valid; controller ready |
| 2 | Position valid; moving/busy |
| 3 | Position valid; settling |
| 127 | Motion fault; position transmission paused |

The inherited demo controller accepts stops within 30 encoder counts. "Ready"
does not mean exact target equality; inspect the measured position separately.

## Bench sequence and pass criteria

1. **Confirm ESP32 startup.** Flash 1.0.18, keep the slide travel area clear, and
   check the serial log for `MIDI protocol self-test passed` and the GPIO16/17
   diagnostic-link message. On the phone at `http://192.168.4.1/`, confirm firmware
   1.0.18 and expand **MIDI link diagnostics**. The saved startup-calibration
   setting still applies after reset.
2. **Test Daisy to ESP32.** Send raw 0, 8192, and 16383 separately, allowing time
   to read the phone between messages. The incoming readout must show each exact
   value, and the received-message count must increase. Incoming MIDI should
   produce no motor motion. Before calibration, raw values are still visible but
   there is no valid equivalent target in encoder counts.
3. **Test ESP32 to Daisy.** Use the existing phone calibration and movement
   controls. Check that Daisy receives CC119 status and measured pitch bend.
   Once stationary, compare Daisy's raw feedback with the phone's outgoing raw
   value. It must describe the actual encoder location, including any stopping miss.
4. **Test together.** While moving with the phone, continue sending target test
   messages. Both readouts should update; the ESP32 UART-error count should remain
   zero. Daisy targets remain display-only throughout this test.
5. **Regression check.** Confirm Stop, saved chords, calibration, and the blues
   demo still behave as they did in 17 with the MIDI link active. Record observed
   results, firmware version, calibrated span, and the last measured position.

If Daisy is not ready, disconnect its UART lines and temporarily connect ESP32
GPIO17 to GPIO16 for an ESP32 loopback check. After calibration, measured outgoing
position should reappear as incoming pitch bend. Remove this jumper before
connecting Daisy. Loopback does not establish that the two-board link works.

| Symptom | First checks |
| --- | --- |
| No received bytes | Common ground, crossed TX/RX, selected Daisy UART pins |
| Bytes arrive but no pitch bend | Channel 1 / `E0`, three-byte format, byte order |
| Midpoint appears as zero on Daisy | Signed library value needs +8192 conversion |
| No outgoing position | Calibration, encoder validity, CC119 status, motion fault |
| Position remains stale | Process Daisy receive events regularly; check heartbeat ages |
| UART errors increase | Baud/8N1, non-inverted 3.3 V signals, wiring/noise |

## ESP32 build / flash notes

If George has already installed 1.0.18, the Daisy teammate can start with the
integration and bench steps above. The ESP32 build uses **ESP-IDF 6.1.1** and
retains project name `esp32_ota`. The independent source is in this directory.

From this source directory in a configured ESP-IDF terminal:

```powershell
python tools/prepare_build.py --credentials "PATH_TO_PRIVATE_SETUP_HEADER"
# Change to the staging directory printed by the command.
idf.py build
idf.py -p YOUR_PORT flash monitor
```

The setup header is not in Git. Obtain the existing header privately from George,
or create one from `main/setup_credentials.example.h` for an intentional new setup.
Use a staging directory without spaces. `prepare_build.py` accepts `--stage PATH`.

On George's laptop, the staged launcher loads his installed tool paths. From any
normal PowerShell folder, with COM3 replaced by the board's actual port:

```powershell
& "$env:LOCALAPPDATA\Temp\slideguitar-midi-dev18\build_dev18.cmd" -p COM3 flash monitor
```

The full path avoids accidentally looking for the launcher in the old
`esp-projects/esp32_ota` folder. Other laptops should use their own configured
ESP-IDF terminal; the launcher contains George's installation paths.

Exit the serial monitor with Ctrl+]. Keep phone-control mode during these tests;
the older automatic updater can reinstall an older different version if its
server still serves that image. Do not publish a new OTA image as part of this
wired-link test. Firmware binaries embed setup credentials and are not committed.

Detailed wire contract: firmware/esp32_midi/PROTOCOL.md in the source package.
Recorded evidence and pending tests: firmware/esp32_midi/VALIDATION.md in the source package.
libDaisy API reference: https://docs.daisy.audio/libDaisy/midi_8h_source/
Seed pin reference: https://daisy.nyc3.cdn.digitaloceanspaces.com/products/seed/Daisy_Seed_datasheet.pdf
