# Wiring for the tested 1.0.6 carriage

Tested hardware: ESP32-D0WD-V3 development board with 4 MB flash and CP210x USB,
CQRobot 12 V encoder gearmotor, and Adafruit DRV8871 motor-driver breakout.
Use GPIO numbers below, not physical header-pin numbers. Change wiring only with
USB and motor power disconnected.

| Connection | Destination |
| --- | --- |
| ESP32 GPIO 25 | DRV8871 IN1 |
| ESP32 GPIO 26 | DRV8871 IN2 |
| ESP32 GPIO 32 | Encoder channel A |
| ESP32 GPIO 33 | Encoder channel B |
| ESP32 3V3 | Encoder supply on this tested setup |
| ESP32 GND | Encoder ground and DRV8871/motor-supply ground |
| Separate 12 V supply | DRV8871 POWER + / − |
| Motor drive circuit | DRV8871 MOTOR outputs, retaining the independent directional limit cutoff circuit |
| USB supply | ESP32 USB connector |

The ESP32 outputs 3.3 V logic/PWM commands. The driver switches the separate 12 V
motor supply; GPIO pins do not provide the motor's power. Do not connect 12 V to
an ESP32 GPIO or its 3V3 rail. Match the encoder's signal names rather than assuming
another motor's cable colors. The controller learns encoder polarity during homing.

## Independent limit switches

The team has already wired two external directional limit cutoffs. Each end must
block travel farther into that end while allowing travel away from it. The ESP32
has no electrical connection to those switches and does not read their state.
Preserve that circuit; it is not replaced by software. This document records the
interface, not a complete schematic of the external cutoff circuit.

Calibration deliberately commands travel toward each end and notices when encoder
counts stop changing for 300 ms. It first requires movement; when starting at an
end it backs away and reapproaches. A mechanical jam after valid movement can still
look like an endpoint. Keep the carriage path clear and observe initial calibration.

The tested travel is about 1.5 seconds end-to-end at maximum drive; each calibration
leg has a five-second timeout. Firmware uses 80% drive, 20 kHz PWM and a ±10-count
position tolerance. These values are for this bench mechanism, not universal motor
settings. The user has confirmed the driver rating is adequate for this motor.

## First check after wiring

1. Supply the ESP32 and motor separately with a common ground. If startup calibration
   was enabled previously, expect motion five seconds after normal boot.
2. Join SlideGuitar-Setup and open http://192.168.4.1/.
3. Enable controls, make a brief held move and release. Check that it stops and the
   displayed encoder count changes.
4. Run calibration while observing both ends. Then test interior positions using
   the measured range. Stop cancels motion; stopping coasts rather than braking.

A multimeter can show a low averaged voltage during a short PWM move. That reading
alone does not establish the GPIO high level or the available motor supply voltage.
