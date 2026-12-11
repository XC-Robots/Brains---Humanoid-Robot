# Brains firmware and camera

The ESP32-P4 turns motion commands into targets for 20 joints. The Raspberry Pi
Zero 2 W sends those commands over UART and streams the AI Camera preview to a
browser over SSH. **Version 0.4 runs in dry-run mode.** You can inspect servo
targets, but the board does not drive motors or perform the simulated gait.

| Folder | Contents |
| --- | --- |
| [ESP32](ESP32/) | ESP-IDF project, motion formulas, calibration and USB tests |
| [RaspberryPi](RaspberryPi/) | UART controller, camera preview and IMX500 person detection |
| [VirtualBrains](VirtualBrains/) | Joint limits and JavaScript formulas used to generate test data |

## Try the ESP32 on its own

Use a Waveshare ESP32-P4-WIFI6-DEV-KIT with P4 revision 3.1 and ESP-IDF 5.5.5.
In an ESP-IDF terminal, start in this `Firmware` folder and run the following
commands for a fresh checkout. Replace `COM4` with your USB-to-UART port.

```sh
cd ESP32
idf.py set-target esp32p4
idf.py build
idf.py -p COM4 flash monitor
```

Enter `status` and look for `mode=dry_run servo_outputs=disabled`.
Try `wave 2 left`, then `targets` and `stop`. Exit the monitor with Ctrl+].
See the [motion and test guide](ESP32/README.md) for intensity, variation,
joint mapping and the two board tests. The build includes the generated
calibration header, so it requires neither the Pi nor a browser.

## Connect the Pi

Use 3.3 V UART at 115200 baud, 8N1, with no flow control. The numbers in
parentheses identify physical header pins. UART0 stays available for USB.

| Pi Zero 2 W | ESP32-P4 header P6 |
| --- | --- |
| BCM14 TX (8) | GPIO20 RX (13) |
| BCM15 RX (10) | GPIO21 TX (11) |
| GND | GND |

On Raspberry Pi OS, enable SSH. In `sudo raspi-config`, select **Interface
Options → Serial Port**, disable the serial login shell, enable the serial
hardware and reboot. Attach the AI Camera with the Pi powered off.
After reboot, run these commands on the Pi.

```sh
sudo apt update
sudo apt install python3-serial python3-picamera2 imx500-all rpicam-apps-lite
rpicam-hello --list-cameras
ls -l /dev/serial0
```

## Run the camera and controls

On your computer, open a new terminal in `Firmware`. Replace
`youruser@brains.local` with the Pi account and hostname or IP address.
The installer checks the UART with a dry-run wave and stop, then checks
the camera libraries and model. It may offer to install missing packages.

```sh
scp -r RaspberryPi youruser@brains.local:
ssh -t youruser@brains.local "python3 RaspberryPi/install.py"
ssh -t -o ExitOnForwardFailure=yes -L 127.0.0.1:8766:127.0.0.1:8766 youruser@brains.local "python3 -u RaspberryPi/preview.py"
```

Keep the last terminal open. Visit [the local preview](http://127.0.0.1:8766/)
and click **Start preview**. **Detect people** uses the IMX500 model.
Stop the preview before switching modes. Press Ctrl+C in the terminal to quit.

The **Open virtual Brains** link requires the separate 3D viewer on port 8765.
The camera and UART controls work independently. The viewer, CAD meshes and
physics simulator are outside this firmware package.

To check the link without the preview, stop the server and run
`python3 RaspberryPi/controller.py status` on the Pi. Expect `LINK via=pi`
followed by a dry-run status line.
