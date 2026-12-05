# Working checkpoint — ESP32 1.0.14 — December 5, 2026

The team reports that the phone-controlled instrument is now looping the blues.
This preserves that working version before timing changes or Daisy integration.

## Current behavior

- Phone access through SlideGuitar-Setup at http://192.168.4.1/; no laptop or
  campus network required for normal control.
- Encoder calibration finds the near end, then the far end, and stays at the far
  end intended for chord I. Automatic startup calibration remains enabled.
- Three saved count positions I / IV / V persist across ordinary updates.
- Target approach uses 80% to 70% drive and accepts a settled stop within ±30
  counts. Clearing a measured settling miss retains calibration and chords.
- Play blues loop repeats I IV I I / IV IV I I / V IV I V. Four beats per bar,
  40–120 BPM, default 60. The final V leads back to I on the same clock.
- Stop, page/contact loss, motion faults and timing overruns cancel playback.
  A fresh Play is required to restart; this checkpoint does not pluck strings.

## Evidence and limits

USB installation verified all four image hashes. Startup confirmed 1.0.14,
encoder initialization and the phone access point; the motor supply was off
throughout installation. The team later confirmed physical looping.

Host axis, storage and motor tests passed, including three complete simulated
choruses with 17-count coast, exact bar boundaries and Stop at a turnaround.
Phone and offline-preview behavior tests passed. ESP-IDF 6.1.1 build and image
checksums passed, with 41% OTA-slot free. Source inputs matched the installed build.

The team reports that chord duration seems to waver. The code schedules each bar
from the preceding deadline using the ESP32's clock, checked every 2 ms. It starts
travel at a chord boundary rather than arranging arrival at that boundary. Some
consecutive chords also span two bars. The phone's 250 ms polling adds display lag.
These explain possible differences in perceived duration but do not measure or
rule out real scheduling jitter, travel variation or pitch instability.

Next timing work: record scheduled boundary, actual move start and settled arrival
for each chord. Decide the intended arrival timing before adding compensation.
No timing or motor-control changes were made while saving this checkpoint.

Private application artifact (not committed): 1,027,840 bytes; SHA-256
5771303bd1e689c76a7d43cd26912b4c3cccc6594551f77e95a533bbd328bee3.
Credentials, private server keys, build output and local editor settings are excluded.

## Earlier 1.0.6 checkpoint — December 4, 2026

### Physical results reported by the team

- Firmware **1.0.6** was installed over USB and startup logs confirmed the version,
  encoder initialization and phone AP. No motor movement was commanded by that check.
- Phone controls now drive the motor at 80% and provide encoder feedback.
- First full-travel calibration measured **2320 counts**.
- A requested **1160** stopped at a displayed **1168**, within the ±10-count tolerance.
- The team reported targets **580, 1740 and 1160** were all within ±10 counts.
- After a power cycle, automatic calibration measured **2327 counts**: seven counts
  different (about 0.3% of the earlier span).
- The team reported that the physical midpoint after restarting looked approximately
  correct. No precise physical-distance or pitch measurement was made.

This establishes an initial repeatability check, not a long-duration reliability
qualification or musical-pitch accuracy test. The current board has startup
calibration enabled and will move on normal power-up.

### Earlier communications result

The original board previously connected to UVA wahoo and completed the 1.0.1 Wi-Fi
update test, then reported `Already running this version.`. Later 1.0.2 logs showed
a Wi-Fi command listener. Version 1.0.6 was installed by USB; this checkpoint does
not claim a new end-to-end OTA installation of 1.0.6.

### Preserved software

The C sources, headers, phone page, public certificate and build-component files
are copied directly from the live 1.0.6 project. The exported defaults capture its
working SDK settings. Private setup credentials, server keys, built binaries,
local editor settings and build directories are excluded.

Firmware safeguards include fresh command tickets, a 350 ms held-command lease,
an eight-second maximum hold, startup/operation timeouts, encoder progress checks,
calibrated position bounds and cancellation on Stop/page exit/phone disconnect.
These mechanisms do not independently identify a real limit-switch activation.
The physical directional cutoff circuit remains essential to this setup.

The live 1.0.6 build passed before the physical tests. Software checks performed
during implementation covered the axis state machine (72 simulated scenarios),
motor supervision with hardware stubs (116 assertions), and phone interactions.
Those temporary test harnesses are not included in this export. Packaging checks
compare source bytes and regenerated configuration and check the page/server syntax;
packaging does not flash or move the board.

Export validation: all 14 application/build input files matched the live source;
fresh Kconfig generation reproduced all 1168 configuration keys. The
embedded page JavaScript and HTTPS server Python passed syntax checks, and the
export was checked for the actual private setup password and private-key material.

Local application artifact (not committed):

- Name: `esp32_ota.bin`; size: **1,009,584 bytes**.
- Whole-file SHA-256:
  `015a7061e76db1af0c8331e84d95f14cacbc8ebf18f8a97825f48a7931b8f6ea`.
- OTA slot size: `0x1a9000`; offsets: `ota_0 = 0x20000`, `ota_1 = 0x1d0000`.

A rebuild may have a different hash because of credentials, build path or metadata.
The binary embeds the setup-network password and must be transferred privately.

### Next work

Save named positions, measure note locations with a tuner, and add the planned
wired Daisy/MIDI interface. Evaluate backlash, positioning under load and repeated
power cycles before unattended operation. Reliability work remains for prolonged
outages, faulty-update recovery, hosting/certificate lifecycle and network ownership.
