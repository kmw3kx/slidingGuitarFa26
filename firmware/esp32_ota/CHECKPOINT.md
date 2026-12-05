# Tested checkpoint — December 4, 2026

## Physical results reported by the team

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

## Earlier communications result

The original board previously connected to UVA wahoo and completed the 1.0.1 Wi-Fi
update test, then reported `Already running this version.`. Later 1.0.2 logs showed
a Wi-Fi command listener. Version 1.0.6 was installed by USB; this checkpoint does
not claim a new end-to-end OTA installation of 1.0.6.

## Preserved software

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

## Next work

Save named positions, measure note locations with a tuner, and add the planned
wired Daisy/MIDI interface. Evaluate backlash, positioning under load and repeated
power cycles before unattended operation. Reliability work remains for prolonged
outages, faulty-update recovery, hosting/certificate lifecycle and network ownership.
