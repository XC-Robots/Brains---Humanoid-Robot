# Brains firmware - procedural expressions and Pi UART (v0.4)

Target: Waveshare ESP32-P4-WIFI6-DEV-KIT, P4 revision 3.1.
Development environment: ESP-IDF 5.5.5 and the VS Code ESP-IDF extension.
USB UART runs at 115200 baud. Replace `COM4` in examples with your device port.

Version 0.4 is a **dry run**. It generates parameterized joint trajectories locally on the
ESP32 and converts them into proposed LX-224 positions and PCA9685 pulse widths.
There is no servo output driver: no servo UART/I2C/PWM writes occur. There is no
gait execution, balance control, Wi-Fi, or AI connection. The existing `status`
handshake stays compatible. The C6 firmware is not modified.

## Try it

Open an ESP-IDF 5.5.5 terminal in the folder containing this README.
For a fresh checkout, run `idf.py set-target esp32p4` once, then `idf.py build`.
To program the P4, close other serial monitors, connect the USB-to-UART port
and run `idf.py -p COM4 flash monitor`. Exit the monitor with Ctrl+].
Type a command followed by Enter. Input is not echoed by the firmware; the monitor
may offer local echo. Backspace and Delete both remove one character from the line.

| Command | Result |
| --- | --- |
| `hello` | Replies `Hello, human!` |
| `help` | Lists the command syntax |
| `status` | Reports mode, request count and last requested motion |
| `link` | Reports the requesting port, UART1 configuration and Pi input line count |
| `neutral 1` | Blends generated targets into the neutral stance |
| `nervous 2` | Plays a looping nervous expression |
| `excited 3` | Plays one jig, then settles to neutral |
| `wave 2 left` | Plays a left-arm wave, then settles to neutral |
| `wave 3 right` | Plays a right-arm wave, then settles to neutral |
| `targets` | Prints a snapshot of all 20 current servo targets |
| `sample wave 2 3000 left` | Samples a left wave at 3000 ms without starting it |
| `stop` | Freezes generated targets and clears intent; not a hardware emergency stop |

All motion levels are integers 1–3. Omitting a level uses 1. Omitting a wave arm
uses right. Commands are lowercase. To choose an arm, include the level first.
Invalid commands leave the last request unchanged. A maximum of 95 bytes is
accepted per line. Longer lines and unsupported control characters are discarded
through the next newline. LF, CR and CRLF line endings are accepted.

## Read the code in this order

1. `main/hello_world_main.c`: your original startup checks, then `commands_run()`.
2. `main/commands.c`: reads characters, assembles lines, parses and validates them.
3. `main/motion_requests.h`: the small structure describing an action, level, arm and style parameters.
4. `main/motion_requests.c`: validates intent and starts/stops target generation.
5. `main/servo_motion.c`: independent 20 Hz task, blending,
   limits, speed cap, and conversion into proposed servo units.
6. `main/procedural_motion.c`: compact formulas for all expressions and levels.
7. `servo_calibration.json`: proposed channel/ID/center/direction mapping.

UART0 (USB) and UART1 (Pi) have independent input buffers and share a single
command dispatcher. Each complete line is handled in turn. Replies go only to
the sender; motion state is shared. The USB viewer does not mirror Pi commands.
Send one request at a time and wait for its response before sending the next.
UART1 is 115200 8N1, ESP TX GPIO21 to Pi pin 10 and ESP RX GPIO20 from Pi pin 8,
with common ground. The Zero 2 W replied via /dev/serial0 (ttyS0) in a two-way
`link` test. On the Pi, enable the serial hardware and disable the serial login shell.
This is a text interface for bench testing, not a framed actuator protocol.
The motion task shares state with console commands through a mutex. Printing
uses a copied snapshot and never holds the mutex while writing USB diagnostics.
The latest accepted request replaces the old action. A hardware driver will need
a watchdog, initialization/calibration procedure and a physical stop strategy.
No simulated gait has been ported to hardware.

## Expressions and variation

Each motion family has one formula; level 1-3 adjusts its parameters. There are
11 families: neutral, nervous, excited, wave, idle, listen, curious, thinking,
nod, shake and shrug. Wave supports either arm. Nervous, idle, listen, curious
and thinking continue until another request or stop.

Optional parameters apply to all motion commands and `sample`:

| Parameter | Range / default | Meaning |
| --- | --- | --- |
| `seed` | 0-65535 / 0 | Reproduce the same variation or choose a new sequence |
| `v` | 0-100 / 0 | Amount of additional smooth gaze and upper-body variation |
| `speed` | 50-150 / 100 | Tempo percentage, subject to the target speed cap |
| `gaze` | -10 to 10 / 0 | Head yaw bias in degrees; not face tracking |

Example: `nervous 2 seed=4312 v=60 speed=110 gaze=-3`.
AI callers can eventually supply the corresponding request fields rather than
individual angles. Style parameters are validated at the motion boundary.
Duplicate or out-of-range options are rejected.

New Play requests in the viewer choose a fresh seed. A fixed seed reproduces
samples exactly; smooth interpolation avoids per-frame random jitter. Variation
affects the upper body, not random foot placement. New idle/listening/thinking
behaviors have built-in breathing and glances even with v=0. Neutral stays still.
For a continuing looping behavior, changing intensity with the same seed and tempo
keeps its clock and blends the pose instead of restarting the glance sequence.

With v>0, completed gestures blend into moving idle. With v=0, one-shot gestures
settle and stop as before. `neutral` explicitly settles and stops regardless of v.
`status` reports the last request; `targets` reports the currently playing motion,
which can be idle after a gesture finishes. This is an expression engine, not yet
a conversation-driven behavior scheduler.

## Motion formulas and calibration

`../VirtualBrains/motions.js` and `main/procedural_motion.c` contain matching formulas.
When changing a motion, update both and run the cross-language tests. No sampled
motion tables are linked into firmware. Run `tools/export_presets.py` after changing
rig limits or calibration: despite its historical name, it now generates only the
20 calibration records in `main/presets_generated.h`. Existing calibration is
preserved, and the generator checks the joint ordering used by the C formulas.

The ESP32 samples formulas at 20 Hz and blends entries using the viewer's quintic
curve.
The main task now has an 8192-byte stack for command parsing and floating-point
servo diagnostics; sdkconfig.defaults preserves this on fresh configurations.

Blending starts from the last generated target, initially CAD zero, not a measured
physical pose. The default 90 degrees/second per-joint cap can change the timing
and shape of fast gestures. It is provisional, not a measured servo capability.
There is no acceleration or torque model in this first draft.

The viewer's global root lean, translation and foot-ground anchoring are excluded.
This is NOT a balance solution or proof the robot can stand or perform a jig.
The browser previews the source motion, not live feedback from these targets.

Proposed mappings (all currently uncalibrated):

| Servos | Addresses |
| --- | --- |
| Left hip roll, hip pitch, knee, ankle pitch, ankle roll | LX-224 IDs 1-5 |
| Right leg, same order | LX-224 IDs 6-10 |
| Left shoulder yaw/pitch and elbow | PCA9685 channels 0-2 |
| Right shoulder yaw/pitch and elbow | PCA9685 channels 3-5 |
| Waist | PCA9685 channel 6 |
| Head yaw/pitch and jaw | PCA9685 channels 7-9 |

`target = center + direction * units_per_degree * joint_angle`.
LX-224 uses 0-1000 for 0-240 degrees, with a provisional CAD-zero center of 500.
PWM examples use 1500 us at CAD zero and 10 us/degree; these are placeholders,
NOT verified MG996R/SG90 endpoints. `ticks50` assumes a nominal 50 Hz PCA9685
period; its oscillator must also be calibrated before real output.
Changing `calibrated` alone does not enable output: there is no hardware driver.
See [LX-224 specifications](https://www.hiwonder.com/products/lx-224).

The 20 Hz target rate leaves some headroom for the Hiwonder controller's 9600-baud
host interface: ten positions would occupy 37 bytes, approximately 38.5 ms at 8N1.
This build does not send those packets. See the
[controller protocol](https://wiki.hiwonder.com/projects/Bus-Servo-Controller/en/latest/docs/2.Bus_Servo_Controller_Secondary_Development.html).

`sample` accepts 0-60000 ms and prints the unblended trajectory converted into
native units. `targets` includes entry blending and speed limiting; `limited`
counts joints currently constrained. Neither command moves hardware. Stop freezes
targets; it does not command a return to neutral or release torque.

If you have the separate Virtual Brains viewer, connect the USB port there
and use **Send & play** and **Inspect servo targets**.

## Verification

The calibration header and reference samples are included. To regenerate the
header after calibration changes, run `python tools/export_presets.py`.
If the JavaScript formulas change, install Playwright for Python and Microsoft
Edge, then run `python tools/export_motion_reference.py`. The reference samples
are used only by the tests.

Use a Python environment with pySerial installed. Flash the dry-run firmware,
close other serial monitors and stop Pi motion commands before running both tests.

```powershell
python tools/test_console.py COM4
python tools/test_servo_targets.py COM4
```

The console test first checks that the firmware reports dry-run mode. It tests valid
expressions, intensity bounds, wave arms, malformed input, overflow recovery,
backspace, fragmented input, CR/LF endings, state preservation and stop. It leaves
the request cleared, closes the port, and records results in `console-test-results.json`.
The target test compares 216 board samples against `tools/preset_reference.json`
and checks transitions, scheduling and stop. It writes `servo-target-test-results.json`.

The inherited ESP-IDF `sram_seg` size warning is separate from application compile
errors. Do not treat its memory totals as a validated hardware capacity. The linker
configuration should be reviewed before the firmware grows substantially.
