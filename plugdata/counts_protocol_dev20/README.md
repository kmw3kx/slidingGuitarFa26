# Matched count-coordinate patches for ESP32 1.0.20

Bob's original GitHub patches are unchanged. These named candidates
use direct encoder counts: enter 1000, request 1000; measured 1121 returns 1121.

Open MidiDebug_counts.pd on the computer. Export/flash NotchedPassthru_counts.pd
to Daisy using the accompanying bob_scale.pd and slideGuitar.json. Use the same
working USB MIDI/export settings. These must be paired with ESP32 dev20, not
the normalized-coordinate dev18/19 builds.

Use the computer channel-3 encoder bang for destinations and channel-2 bendin
for actual feedback. Daisy remaps targets 3 to 1 and feedback 1 to 2. The signed
bendout offsets are handled inside the candidates. Zero and repeated target
requests pass; measured feedback remains change-only. No target heartbeat is required.

Full bench steps: ../../firmware/esp32_midi_counts/TEAM_HANDOFF.md.
No original Bob patches were overwritten or changed on GitHub.
