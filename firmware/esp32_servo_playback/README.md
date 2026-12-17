# Blues with servo patterns (1.0.57-dev)

In Slider controls, calibrate the rail, check all four chords and enable controls. Under 12-bar blues choose **Servo pattern · saved arcs**. Use the shared pattern editor to select servos or a six-string pattern. Confirm the tested arcs directly above Play. The separate one-servo option uses the bench endpoints in Song strummer settings.

The rail and pattern use the same count-in and blues tempo. Adjust sweep time during playback, plus delay and beat alignment for sequential strums. The event counter reports commands, including rests in a picking pattern. It cannot measure motion or string contact. Stop, connection loss or a motion fault cancels both parts.

## Rail calibration (1.0.56-dev)

Calibration first finds the maximum in the Hold forward direction, then measures travel in reverse and stops at 0. The manual buttons, encoder coordinates and saved position format are unchanged. This instrument uses 0 for chord I. The firmware keeps saved chords through calibration, so an older backup can still restore a different chord I. To set it again, use **Save current as I** at the verified zero endpoint.

## Rail drive controls (1.0.55-dev)

**Chords** defaults to Musical. Slide drive varies with chord function and travel distance. The blues loop adds tempo and alternating chorus accents while keeping the existing beat clock. Fixed gives a repeatable setting. Both retain feedback near the target. The limit (10-80% PWM) applies on the next saved chord, chord + strum or blues launch from this page. Reloading resets the style and limit to Musical and 80%.

**Calibration** sets drive independently for both passes (10-80%, initially 80%). Starting calibration also enables startup calibration at that setting. Use Keep slide stopped at startup to disable it. Verify both ends physically. A low setting can stall the carriage and produce a false endpoint. Percentages specify motor duty, not measured speed.

## Adjustable manual jog

Set **Manual speed** before pressing either Hold button. The slider sets PWM duty from 10% to 100% in 1% steps. The adjacent buttons change it by five percentage points. Each page load starts at 35%. A press keeps its starting duty until release. A stalled jog stops after 300 ms without encoder progress.

## Calibration backup and restore

Wiring stays the same with SDA on GPIO21, SCL on GPIO14 and OE on GPIO13. See the [full wiring plan](../../output/wiring/sliding-guitar-wiring-1.0.51-dev-notes.md).

Open **Calibration backup & restore** above Connection details on either controller tab.

- **Download configuration** saves a dated JSON file with all six saved servo arcs, their saved test parameters, angle references and the four chord positions in encoder counts. Save any pending arc edits before downloading. Check that the file exists in Downloads.
- **Restore configuration** lets you choose an original backup, review the current and incoming settings, then confirm. Unset entries replace any previous values. Keep the original file unchanged.
- **Reset calibration** clears all six saved arcs, angle references and four saved chords after confirmation. Download a backup first. Reset does not erase the running rail origin, startup preferences, Wi-Fi settings or other flash data.

Stop motion before applying changes. The page verifies the new values and reloads, discarding unsaved edits. Reload any other open controller pages as well. Neither action requests movement or starts homing. Check arm orientation, test the arcs individually and calibrate the rail before using restored chords on a reassembled instrument. Counts depend on the physical installation.

Music presets, live playback, active tickets, credentials, current travel and startup calibration settings are excluded. This feature cannot recover data from an inaccessible board. It works on the setup and campus control pages using their existing control lease. Other devices with access to the controller can take control when idle.

### Storage and rollback

Until the first confirmed restore or reset, normal saves continue using the original per-channel keys. After that, one versioned NVS blob holds the entire configuration, including later individual saves. A missing blob uses the old keys. A malformed blob blocks ordinary saves and backup until restored or reset. The previous per-key values are left intact. Downgrading to .51 or earlier may show old values, and changes made there will be hidden when upgrading back to .52. Keep a downloaded backup before switching versions.

## Existing playback behavior

Play takes one snapshot of the musical controls. The same selection is checked against a fresh read of the saved servo arcs before arming, then serialized for the existing start route. A delayed response can no longer substitute a different selection from the page after validation. Audio and volume remain browser controls. Live slider updates still use their own requests. The arm ticket, calibration, enable state and hardware status remain separate.

## Offline verification

Run `node tests/compare_playback.js` from this folder with the .50 source alongside it. This compares the rendered state and requests with .50 in 337 simulated cases across all four patterns. The music UI suite also covers loss of calibration during startup, changed controls during a delayed arm response, Stop and live timing changes. These use simulated page controls and hardware.

Build with tools/prepare_build.py and %LOCALAPPDATA%/Temp/slideguitar-servo-playback-1.0.54-dev. Use tools/test_servo.py for the simulated C and UI checks. The .54 installation record is in validation/1.0.54-installed.json. BUILD_VALIDATION.json and tools/verify_rail_build.py refer to the historical .52 build.

The notes below describe earlier releases.

# Rail-interface development copy — 1.0.50-dev

**Offline candidate; not flashed.** Start with [RAIL_REFACTOR.md](RAIL_REFACTOR.md) for this change, module boundaries and validation. The following notes describe the inherited servo features.

## Isolated scheduler refactor: 1.0.49-dev

Development only; no flashing or hardware tests. See [SCHEDULER_REFACTOR.md](SCHEDULER_REFACTOR.md) for the module boundary, frozen .48 baseline, and differential verification. Historical notes below belong to the copied baseline.

## 1.0.48: Eight-step picking; corrected pitch order

Servo **6 is the lowest string; 1 is the highest**. The order selector now labels 6→1 low-to-high and 1→6 high-to-low. Numeric playback order, saved arcs and mounting reversals are unchanged.

Choose **Eight-step picking** to loop `1 & 2 & 3 & 4 &` against the backing clock. The starter pattern is `6, 3, 5, 2, 6, 3, 5, 1`, with accents on beats 1 and 3. Each step permits any combination of strings; no selection means rest. Stop to edit the steps, or press **Use alternating-bass pattern** to restore the preset. Pattern edits are page-local; reloading restores the preset. Only used strings need saved arcs. No rail or encoder is required.

Normal sweep time remains live. Accents command 75% of normal sweep duration, with a 100 ms floor; this is an attack experiment, not measured loudness. The slider's maximum follows the shortest repeated-string interval (including across the bar boundary), reserving 24 ms for planner cadence. At 120 BPM, adjacent repeats allow up to 220 ms on the slider. Actual physical response still needs testing with strings installed.

Each servo reverses only on its own next pluck, including across bars. Resting strings retain position. The root/fifth bass pair is 6/5 for the user's Vestapol relationships (1–5–3–1–5–1 from servo 1 to 6). These relationships do not depend on transposition; see [Vestapol tuning](https://ragajunglism.org/tunings/menu/open-d/).

## 1.0.47: Choose string order

Choose **Strum strings in order**, then **Repeat 1 → 6 (low to high)**, **Repeat 6 → 1 (high to low)**, or **Alternate 1 → 6 / 6 → 1**. Each servo reverses through its own saved arc on its next pluck in every mode. String order changes only which servo starts first; it never swaps saved endpoints. Stop playback before changing order. Repeat 1 → 6 remains the default.

Delay, sweep time and beat alignment remain adjustable during playback. Alignment refers to the first/last string in the chosen order. Large live timing changes can progress over several strums to leave each arm time to finish its previous sweep. The backing-track clock and beat count continue unchanged. All six saved arcs and mounting reversals are preserved.

## 1.0.46: Live beat-alignment slider

In **Strum 1 through 6**, **Beat alignment** runs from First string on beat (0%) through Centered (50%) to Last string on beat (100%). It advances the whole sequence by a fraction of its five inter-string gaps. With 30 ms delay, the shift is 0 to 150 ms earlier. The existing global sweep offset still adds to this timing. Starts remain ordered 1 through 6, each arm retains its saved arc/direction, and the backing-track clock never resets. This aligns commanded sweep starts; actual string-contact timing can be refined by ear.

The slider works during playback. Current sweeps finish unchanged. Live edits retime only a future event; if an edit would put the upcoming start in the past, it applies one strum later. Waiting starts are queued per arm so an earlier next strum can begin while other arms finish their prior sweep without interrupting them. Delay and sweep-time sliders remain live.

## 1.0.45: Live sweep-time slider

**Sweep time** is a 100-500 ms slider in 10 ms increments, initially 250 ms. It adjusts each arm's commanded crossing duration while playing any of the three musical patterns. Changes apply to the next strum, leaving current movements, backing-track clock and direction unchanged. **Delay between strings** remains separate: it spaces starts in sequential mode. Both sliders use one serialized request queue with latest-value coalescing. At maximum settings, the last sequential sweep ends before the next two-beat event at 120 BPM. Saved arcs, including the reversed mounting directions for 2/4/6, are preserved.

## 1.0.44: Adjust string delay while playing

In **Strum 1 through 6**, drag **Delay between strings** during playback. The latest received value is used on the next strum; the current sequence finishes with its original timing. Tempo, count-in, clock, arcs and direction are unchanged. Rapid dragging sends only the latest queued value, with at most one adjustment request in flight. Stop or loss of the playing session cancels queued changes. The 0-80 ms range and 30 ms default remain.

## 1.0.43: Strum 1 through 6

Play with backing track now offers **Strum 1 through 6**. All six saved arcs are required. The **Delay between strings** slider runs 0-80 ms in 5 ms steps, initially 30 ms (150 ms between first and last starts). Stop playback to change it. At 0 ms all six start together. The order stays 1 through 6 on every event, while each arm reverses through its saved arc on the next event. Defaults remain 120 BPM and every two beats. Servo starts share absolute musical deadlines; rail movement remains disabled. These are commanded start times, not measured string-contact times.

# 1.0.42-servo

Play with backing track now defaults to 120 BPM and one stroke every two beats. Choose **Alternate 1–3–5 / 2–4–6**: servos 1/3/5 cross on beat 1 and servos 2/4/6 on beat 3. Each trio returns across its own saved arcs on its next turn; the other trio holds position. This pattern uses all six saved arcs. **All selected together** remains available. The rail stays stopped.

# 1.0.41-servo

Six servos on PCA9685 channels 0–5, each with its own saved Sweep arc. In Play with backing track, choose Every 4 beats (beat 1) or Every 2 beats (beats 1 and 3), without changing the backing tempo. Servos 4–6 start unselected and need a saved arc before musical playback. Switching rate requires Stop, then Play with count-in. Rail remains stopped during this servo-only transport.

Wi-Fi updates from eduroam: `powershell -NoProfile -ExecutionPolicy Bypass -File .\firmware\esp32_servo_refactor\tools\Update-ESP32.ps1 -Address http://172.27.161.218:8080`. Requires installed .41 or newer; .40 incorrectly rejects upload bodies.

# PCA9685 strumming candidate — 1.0.40-servo

December 10, 2026. The current mechanism has three servos directly beneath three strings, with each horn plucking its own string. The intended layout is three or six servos. This candidate supports individual tests on **PCA9685 channels 0, 1 and 2**, plus one coordinated sweep or continuous alternating strumming of any two channels using their independent saved arcs. The provisional servo is a standard positional SG90; its usable mechanical range must be established on the actual mechanism.

Based on the combined Phone/MIDI 1.0.22 source from the combined-controls working tree. The original firmware candidates remain separate. This candidate retains its direct-count MIDI contract and UART fixes. See [TEAM_HANDOFF.md](TEAM_HANDOFF.md) for wiring and testing and [VALIDATION.md](VALIDATION.md) for evidence.

Wiring for this revision: **3V3 → VCC, GPIO21 → SDA, GPIO14 → SCL, GPIO13 → OE**, plus common ground. Fit 1 kΩ between PCA VCC and OE. See the [wiring diagram](../../output/wiring/esp32-pca9685-sg90-gpio21.png).

## .40 playback-start correction and campus updates

The .39 backing-track page omitted X-Servo-Channel on /strum/arm and /strum/keepalive. The real firmware rejected these requests with a misleading control-session error; the simulator previously missed that guard. The page now reads the selected channel immediately before arming and retains it for lease renewal. Tests and the simulator enforce the same header requirement as the firmware. No servo arcs, timing profiles, pin assignments or stored calibration are changed.

Direct Wi-Fi uploads are now available on the campus control address (port 8080). From eduroam, use `tools/Update-ESP32.ps1 -Address http://172.27.161.218:8080 -Image <application.bin>`. The script stops motion and acquires the existing automatic control session; the upload runs under the control lock, saves startup motion off and verifies the exact running image afterward. Port 8081 remains read-only. First installing .40 from .39 still uses setup Wi-Fi or the existing HTTPS download method.

## Musical plucking with backing sound (.39)

This revision builds from the reviewed .38 refactor in `firmware/esp32_servo_refactor`. It adds **Servo testing → Test → Play with backing track** for any selection of channels 0, 1 and 2. Each servo uses its own saved sweep arc. The current physical layout is one servo per string.

1. Save each selected servo's working Start/End arc in Individual servo mode. Servo 3 can be deselected until calibrated.
2. Choose Play with backing track, select the servos, and set tempo (40–120 BPM), sweep time (100, 250 or 500 ms) and backing sound.
3. With the arms clear, enable playback and press Play with count-in. Preparation moves to each Start and can itself pluck. After the four-beat count-in, one alternating stroke starts per bar in 4/4. Returns are also plucks.
4. Stop before changing arcs or timing. A negative timing offset starts the commanded sweep earlier; a positive offset starts later. Begin at zero and adjust by ear. The group offset does not measure string contact or compensate individual/direction-dependent differences.

The ESP32 schedules strokes from fixed absolute bar deadlines; the browser schedules its built-in shuffle drums or metronome against that same device timeline. Wi-Fi is used for clock observations and a renewable session, not one motion command per beat. This does not synchronize an arbitrary external audio player or imported song file. Keep the page open, focused and awake. Stop, lost control/contact, and servo faults cancel playback. Missed deadlines stop playback rather than firing catch-up strokes.

**Rail outputs remain stopped in this mode.** No rail calibration, encoder read, chord destination or arrival check is needed. This does not fix the rail's reported fidgeting. Chord cycling remains paused. Existing rail and arrival-based tests are preserved separately.

All-three output reuses the existing contiguous PCA9685 write and same-mask OE continuity. No wiring or saved calibration format changes. Saved travel restrictions are removed. Enter any Start/End from 0° to 180° directly; for example, 0°–30° is valid. Old travel0/1/2 records are ignored without erasing saved arcs or angle references. The software maps angles within the 500–2500 µs command envelope; these are approximate positions, not measured travel. Physical degree reference teaching is optional for plucking.

The browser audio, servo commands and actual string contact are different stages. Automated timing tests do not establish audible synchronization on the mechanism; test the installed build and tune the offset.

## Degree controls and VS Code

Use [VSCODE_GUIDE.md](VSCODE_GUIDE.md) to follow the active source, run the simulated page, and build without uploading. Open [Servo Controls.code-workspace](../../Servo%20Controls.code-workspace) for a focused Explorer view.

The main servo panel accepts **Start (°)** and **End (°)** directly. **Sweep once** prepares Start, waits for the held command plus 500 ms settling time, and sweeps to End. For example, enter 80 and 100. Editing never moves the arm; Save arc persists the physical pulse endpoints. Stop, lost ownership/contact, and backgrounding cancel automatic preparation too. The device has no shaft feedback, so the settling delay is not proof of arrival.

**Optional: calibrate physical degrees** saves separate angle references on the ESP32. Either pulse direction is supported. Defaults remain the nominal 500–2500 µs scale until calibrated; old saved travel restrictions no longer constrain movement. Changing references preserves existing physical arc commands and updates their degree labels. Reference labels do not establish a measured 180° mechanical range.

## Speed feedback and automatic correction (.37)

Reuses the tested 1.0.15-pd1 position controller's encoder-speed estimator and velocity damping from the PID development experiment. This is proportional position control with velocity damping, not a new integral controller. The 20 ms speed filter and 0.015 damping coefficient are retained; commanded moving duty remains 179–204/255. Encoder position is motor position: belt slip downstream of that encoder is not observable and cannot be corrected by this feedback alone.

After the rail coasts and settles, a miss beyond the existing 30-count arrival window starts an automatic correction. Up to four short attempts (60, 30, 20 and 15 ms) each stop and settle before another attempt. A remaining miss with encoder movement becomes a position warning, keeps calibration, and allows the next command. Two consecutive correction attempts without encoder movement remain a real stall fault; travel limits, the overall movement timeout, Stop and connection-loss handling remain enforced.

Musical bar deadlines run independently of rail arrival, settling, correction and residual position warnings. The existing song mode issues its selected-servo strum on that clock. If the rail is still busy, only the newest chord destination is retained for when it becomes ready; missed destinations are not played back in a queue. Actual hardware faults and Stop still end playback. Commands on a clock do not measure the audible instant of string contact.

The existing **Move to chord & strum once** is a separate arrival-based bench test. It can wait through correction; it cancels its single strum if the final position is still outside tolerance. New paired chord cycling remains paused and absent from the active UI/API. Partial cycling work is archived under paused/chord-cycle-before-rail-feedback.

After installing, calibrate rail travel and try individual saved-chord moves first. Watch for **Adjusting position automatically** and check repeatability in both directions before using the single chord/pair test. Saved chords and servo arcs are retained. Gains and correction pulse lengths still need validation on the actual mechanism.

## Automatic chord and pair test (.36)

First calibrate travel in **Slider**, then return to **Servo testing → Two servos together**.
Choose two servos with saved arcs and the shared sweep time. Enable servo controls, select **I**, **IV**, **V**, or **♭III**, and check **Rail and strings are clear — enable chord movement**. Press **Move to chord & strum once**. There is no separate Prepare step for this action.

The ESP32 snapshots the saved chord and both saved arcs, moves the rail with the existing axis controller, waits for its arrival/settle checks and another 200 ms of quiet encoder position, then prepares the pair. After the existing 500 ms preparation settling gate, both eased profiles sweep Start → End exactly once, followed by the existing 250 ms end dwell. Servo outputs are off during rail travel. Preparation can itself pluck a string; it is not a guaranteed silent return.

Stop, switching views, backgrounding, lost contact/ownership, rail/encoder faults, servo-driver faults, or the 15-second sequence deadline cancel the sequence. The 1.5-second tuning lease covers all stages. Duplicate starts and standalone servo commands cannot modify an active sequence. Completion turns the servo outputs off and disables the page's enable checkboxes. Nothing repeats automatically.

This action requires a calibrated rail and a valid saved chord. Individual and paired servo-only testing remain independent of rail calibration/faults. The .34 PWM continuity fix and paired profiles are retained. The .36 action introduced no new GPIOs or stored calibration format; .37 updates rail feedback as described above.

## Two-servo test (.34)

Save each servo's working arc in **Individual servo** first. Choose **Test → Two servos together**, check exactly two servos (1 and 2 are initially selected), and enable servo controls. The page displays each saved arc. Unsaved individual drafts are not used.

Choose a shared sweep time (initially 0.25 seconds), press **Prepare both at Start**, then wait for **Sweep both once** to become available. Preparation commands both saved Starts and waits 500 ms after the held command; preparation itself can pluck. **Sweep both once** makes one Start → End crossing per selected servo, then disables outputs after a 250 ms end dwell. **Strum both continuously** alternates both directions indefinitely while the page stays connected and active, with a 250 ms pause at each end. Its button becomes **Stop strumming**; that or **Stop all motion** stops both. Prepare again after stopping or completing a single sweep. Returning through the string is another pluck.

Both eased command profiles use the same clock and duration, with each pair of PWM values written in one I2C transaction. The unselected third channel is FULL_OFF. This synchronizes commands, not measured shaft motion or the instant of string contact. Stop, focus loss, connection/lease loss and either motion failure stop both outputs. No encoder or slide calibration is required. Pair selection and timing stay fixed while prepared; Stop allows them to be changed.

## Three-servo individual testing (.31 onward)

Plug the three servo leads into PCA9685 channels **0, 1 and 2**, with the same signal/power/ground orientation as the working first servo. In the selector, Servo 1 means channel 0, Servo 2 means channel 1, and Servo 3 means channel 2.

Select a servo, enable it, adjust its Start/End arc and Save arc. Each channel remembers its own arc, travel limits and optional angle references. Switching stops all motion, disables the enable checkbox, clears local undo history, and loads the selected settings. Save edits before switching. Existing channel-0 calibration is preserved; new channels get actual 80°/100° draft defaults. Startup selects channel 0 with all outputs off.

Only the selected servo receives pulses. A channel change explicitly marks the other two channels FULL_OFF before OE is enabled; following updates use the original short PWM write. Stop and lost-contact handling disable all outputs. Stale commands naming a different selected channel are rejected. Only the two-servo test enables two outputs together; there is no simultaneous three-servo mode.

## PWM continuity correction (.34)

Normal position updates now leave OE enabled for the same set of channels. Earlier builds blanked the outputs for every I2C write, potentially cutting servo pulses short; paired writes are longer than individual writes. Channel changes, initialization, Stop and faults still disable outputs. PCA9685 MODE2 remains 0x04 (register updates committed at I2C STOP). Paired sweeps now use the existing smooth profile to ease acceleration/deceleration; the 250 ms end dwell remains.

The new continuity test fails on the old driver and passes on .34, including Stop during a live write. This identifies a firmware defect, not proof that it was the only physical cause. The servo rail has not been measured under simultaneous load. See [NXP's datasheet](https://www.nxp.com/docs/en/data-sheet/PCA9685.pdf), sections 7.3.2–7.4.

## Rail calibration first-click fix (.35)

Automatic control acquisition stops outputs, which starts the existing 500 ms motor cooldown. Previously the page immediately posted /motor/arm and could receive 409. The page now reads readiness until that cooldown expires before sending exactly one arm request. Stop, focus loss and request cancellation abort the wait; the timeout is bounded and server readiness protections remain unchanged. Calibration rejection messages remain visible across normal status refreshes until retry.

The .34 device successfully calibrated to 2281 counts during investigation. Stored chords 2264/1340/1072/1824 all fit. The exact startup race was reproduced with nonmoving arm requests: immediate rejection, success after 700 ms, then session release. The installed rail firmware and servo controller were not changed during that check. This UI fix does not yet add automatic combined rail/servo motion. Manual sequence: move to a saved chord, wait for ready, switch to Servo testing, prepare and strum the pair.

A temporary loopback diagnostic proxy can serve current UI source against the live device: run tools/live_control_proxy.py and open http://127.0.0.1:8767 on this computer. Its banner says LIVE ESP32; unlike port 8765, clicks control real hardware. It never issues ownership/motion requests by itself and logs POST status/errors without tokens. The upstream is explicitly fixed in that tool. Normal control remains the device's port 8080 page.

## Wi-Fi updates and live diagnostics

The corrected .27 build waits for the AP and station interface-start events before binding HTTP servers. The first .27 build joined wahoo and initialized the PCA successfully but incorrectly bound both servers to lo0; the corrected build is now installed. Live wahoo diagnostics, the full running ELF hash and ap2/st1 bindings were verified on December 9. Its evidence is archived in validation/1.0.27-corrected.json. Version .28 retains that correction and is now installed through the PowerShell Wi-Fi updater. Its exact ELF hash and saved-settings endpoint were also verified over wahoo; BUILD_VALIDATION.json records the result.

The ESP32 now runs its password-protected **SlideGuitar-Setup** network and joins the already configured **wahoo** network at the same time. Setup Wi-Fi accepts **two clients**, such as phone + iPad. Controls share one instrument state; Stop from either client affects everything. Disconnecting either setup client stops phone-owned motion. One operator should command motion at a time.

The setup control and firmware-upload server remains bound to 192.168.4.1, port 80. The control page is also served on the station/wahoo address at port 8080. Since .30, it uses automatic access without a pairing-code screen. Since .40, firmware upload also works on the campus control server with the automatic control session. A separate server bound to the wahoo station interface exposes read-only version, firmware metadata, servo state, saved travel/string settings, slide state and network status on port 8081. Its metadata explicitly disables upload capability. The phone page shows the current live diagnostic address; campus device registration/client isolation may prevent it from being reachable even if the ESP32 joins wahoo. The setup interface remains usable when wahoo is absent.

From the repository root, with the computer connected to **SlideGuitar-Setup**:

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\firmware\esp32_servo\tools\Update-ESP32.ps1
~~~

The update command runs entirely on the computer; it does not need Codex or an Internet connection while uploading. Reconnect the computer to its normal network afterward.

The default image follows the version in CMakeLists.txt and the matching temporary build stage. Use **-Image 'C:\path\esp32_ota.bin'** to select another application image. The command checks the project/target/length, uploads to the inactive OTA slot, and verifies the running version **and ELF hash** after restart. Interrupted uploads are never blindly retried. The firmware validates the complete image before changing the boot partition. Updating stops all motion and saves startup slide calibration OFF; saved chords, travel limits and string regions are retained.

**Current board:** The installed .34 image was verified over wahoo; the user reports paired motion works perfectly. Rail calibration subsequently completed at 2281 counts. The .35 UI correction is not installed; building and testing do not flash the board. Older 1.0.26 needs a first installation through USB or its pre-existing trusted HTTPS updater.

For a report without moving anything:

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\firmware\esp32_servo\tools\Update-ESP32.ps1 -Diagnose
~~~

On the computer's normal wahoo connection, add **-Address 'http://DEVICE-IP:8081' -Diagnose**, using the address shown on the phone page. This lets Codex read the ESP32 while the computer keeps Internet access, if wahoo permits device-to-device traffic. Reports are saved to **%LOCALAPPDATA%\Temp\slideguitar-diagnostics**, including **latest.json**. The report command also works on 1.0.26 via setup Wi-Fi; unavailable new endpoints are recorded as such. **-Diagnose -RetryServo** explicitly stops all motion and retries the PCA9685 on the setup interface; that action is intentionally unavailable through the read-only wahoo interface.

## PCA9685 startup failure and recovery

The user's 1.0.26 reported **264 (ESP_ERR_INVALID_RESPONSE)** immediately at startup. In the installed ESP-IDF 6.1.1 I2C driver this means the write received a NACK. Pins, address and initialization writes in 1.0.26 matched working 1.0.25; the underlying cause has not been confirmed. Three later USB-only .26 resets initialized successfully, so the original failure has not yet been reproduced. The old driver permanently latched any startup/transfer failure until restart, while the page hid the concrete error.

1.0.27 reports error number/name, operation, failure count and reconnect count. The first fault code and operation since boot are retained even after recovery, and the serial log explicitly reports the startup result. Startup makes up to three bounded attempts with outputs disabled. **Retry PCA9685 connection — outputs off** stops all owners and reinitializes the bus/chip in its worker, without resuming a previous target. It works after startup failure or a later transfer/deadline failure. Persistent NACKs still require checking the 3.3 V VCC logic rail, ground, SDA21/SCL14 and address 0x40. The separate regulated 5 V rail is needed for servo motion; the PCA logic itself uses VCC from ESP32 3.3 V. **Keep slide stopped at startup** only controls slide boot calibration; it is not a PCA retry.

## Servo testing and continuous strumming (.30)

The local preview and built .31 image separate Servo testing from Slider controls. The installed .30 image remains unchanged until you run the updater.

1. Open the real ESP32 page and check **Enable servo**. No pairing or manual control claim.
2. **Start (°)** and **End (°)** default to **80° and 100°** when no arc exists. Existing saved arcs are preserved. Editing never moves the horn. **Sweep once** first moves to Start, then crosses to End. Preparation can also touch the string.
3. Open **Repeat and timing options** and press **Strum continuously**. Strokes alternate through the chosen arc until **Stop strumming** or **Stop all motion**. Each return is another pluck. Sweep duration and the pause between strokes are separate controls.
4. Keep the controlling page visible and connected. Leaving it releases control; a missed motion heartbeat stops output within 1.5 seconds. Continuous mode has no stroke-count/duration limit while the lease remains valid, and never resumes automatically after reconnect/restart.
5. Save the arc explicitly to remember it. Calibration has ±5°/±15° moves and optional physical 0°/180° reference teaching. These are position commands, not measured angles. Default nominal conversion is 500–2500 µs → 0–180°; initial allowed 1000–2000 µs displays 45–135°. Saved travel limits still constrain every move.

## Shared access over wahoo (.30)

Open the station/wahoo address on port 8080 from a computer on the campus network. There is no pairing code or Take control button. Anyone who can reach this local endpoint may use the controls. The ESP32 automatically assigns control to the first page that sends a command. Other pages can watch and press Stop; stopping releases control for the next operator. Leaving the controlling page also releases it. No motion occurs simply from opening the page.

Automatic browser sessions prevent competing commands. Unused sessions are recycled without evicting the operator. Control expires after three seconds without renewal; motion also retains its 1.5-second heartbeat and timing protections. Read-only diagnostics remain on port 8081. Campus client isolation can still block access even when the ESP32 joins wahoo.

Wi-Fi firmware uploads still use the PowerShell command on SlideGuitar-Setup, with the ESP32 powered throughout. The setup page remains at http://192.168.4.1. The local preview at http://127.0.0.1:8765 is simulated and cannot move the real servo.

## Local UI preview

Run `python tools/preview_ui.py` from this firmware directory, then open http://127.0.0.1:8765 in your browser. On the development laptop, Python is also available at `C:/Espressif/tools/python/python.exe`. The preview serves the current `main/setup_page.html` and `main/strum_panel.js`; save edits and click Refresh to see them. Phone width and wide views are available.

All device responses and motion are simulated locally. No ESP32, Wi-Fi change, firmware build or flash is needed. Scenario selection resets the preview data; saved preview settings live only in server memory until it is stopped. This is a UI design aid, not a mechanical or firmware validation tool. Keep the terminal running; Ctrl+C stops the server. Use `--port 8766` if the default port is occupied.

## Build and test

Use ESP-IDF 6.1.1. Run python tools/prepare_build.py from this directory, then build_combined.cmd in the resulting %LOCALAPPDATA%/Temp/slideguitar-servo-1.0.31 stage. The stage keeps private credentials outside the repository. Building does not flash or publish an OTA image.

Run python tools/test_servo.py --cc PATH_TO_C_COMPILER --node PATH_TO_NODE for all C and phone regression tests. On this laptop an existing libtcc DLL can be supplied through --dll instead of --cc. That route uses a single-threaded atomic shim for storage tests only, never firmware. The new driver tests use recording GPIO/I2C fakes, and the playback tests run the real motor/axis controller against an excitation test double. These tests do not emulate servo mechanics.

## Three or six independent strings

The current prototype has three servos, each directly below one string; the horn plucks that string. Three or six servos are planned. Only channel 0 is active in this candidate; the other 15 outputs are initialized off. Independent per-servo calibration, channel selection and coordinated multi-servo playback are future work. Check the regulated supply against the combined peak load before enabling additional servos.

The song controller submits a measure event independently of the PWM driver. Later work can add rhythmic patterns, rests, selected strings and staggered attacks. The retained initial song behavior is one alternating channel-0 stroke on beat 1 of each 4/4 measure.
