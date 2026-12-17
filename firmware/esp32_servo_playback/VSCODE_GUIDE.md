> The 1.0.57-dev build uses GPIO21 for SDA. See [README.md](README.md) for the wiring diagrams and build path.

# Follow the servo controls in VS Code

Open `Servo Controls.code-workspace` at the repository root or open the `firmware/esp32_servo_playback` folder directly. The workspace build task stages and compiles the firmware without uploading it.

Press **Ctrl+Shift+E** to show the Explorer. Your screenshot shows Source Control, which lists changes across the parent Git repository. **418 changes is a file count, not an error count.** **U** means untracked; **M** means modified. The open test_saved_positions.c file tests saved slider positions and is not the servo control page.

## Start with these files

| File | What it does |
| --- | --- |
| [main/setup_page.html](main/setup_page.html) | The controls and labels you see on the phone. Search for Sweep arc. |
| [main/strum_panel.js](main/strum_panel.js) | Converts angles to pulse commands and handles Sweep, Save, and Stop. Start at degrees / pulseFor, then strum. |
| [main/servo_travel.c](main/servo_travel.c) | Stores usable travel and the separate 0°/180° references on the ESP32. |
| [main/strum_tuning.c](main/strum_tuning.c) | Generates intermediate position commands during a sweep. |
| [main/excitation.c](main/excitation.c) | Sends those commands to the PCA9685 board. |

The request path is: **page → strum_panel.js → HTTP handlers in web/web_servo.c → motor_control.c / strum_tuning.c → excitation.c → servo**. The tests folder checks these pieces on the computer. It is not the code you start with to understand the controls.

## Try the page without the instrument

1. From this folder run `python tools/preview_ui.py --port 8769`.
2. Open **http://127.0.0.1:8769** and use its phone preview.
3. Enter **80** in Start and **100** in End, enable the simulated servo, then choose **Sweep once**.
4. Edit setup_page.html or strum_panel.js, save, and refresh the browser to see the change.

This preview simulates hardware. It cannot move the real servo. Its saved settings last only for the preview process, whereas the device stores saved settings across restarts. Stop the preview with Ctrl+C in its terminal.

## Define the degree scale

Start/End can use any value from 0° to 180°; a 0°–30° arc is valid. Separate travel calibration is removed. If you need measured physical degrees, open **Optional: calibrate physical degrees**. Enter the pulse commands for the two known reference positions, or position and hold the arm and use the reference buttons. Save once. Do not infer a physical 180° range just from the labels; confirm the servo model or measure the reference positions.

The default scale is nominal: 500 µs = 0°, 2500 µs = 180°. Old saved travel restrictions are ignored. For example, if measured references were 1000 and 2000 µs, 80° and 100° would request approximately 1444 and 1556 µs. This is an example mapping, not a verified specification for your servo.

After setup, use **Start**, **End**, **Sweep time**, and **Sweep once**. The button first positions at Start, allows settling time, and then sweeps to End. It cannot verify actual shaft position. **Save arc** preserves the arc on the device. Editing or saving numbers does not start a movement. Changing angle references preserves existing physical pulse endpoints and updates their displayed degree labels.

## Build versus install

**Ctrl+Shift+B** runs **Servo: build firmware (no upload)**. It stages this source under the local Temp folder and builds there because ESP-IDF needs a path without spaces. Keep editing this repository, not the staged copy.

Building does not update the ESP32. Installation is a separate step. This workspace intentionally has no automatic upload task. The current 1.0.37 build retains degree controls and shared access, removes pairing/manual control steps, and fills empty arcs with actual 80°/100° defaults, and selects one of three independently saved servo channels. Use the project updater when ready to install; do not edit or upload an older staged copy.

## Keep the project understandable

- Treat firmware/esp32_servo as the active source for this controller.
- Use Explorer for navigating files and Source Control for reviewing changes.
- Keep the older firmware folders and output folders until a separate cleanup decides what is still needed.
- Have one chat own a particular change. Both chats here share the same files; a change in one is immediately visible in the other.
