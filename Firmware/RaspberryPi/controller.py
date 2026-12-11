"""Send one validated request at a time to Brains firmware v0.4."""

import argparse
import re
import secrets
import threading
import time
from contextlib import closing

import serial


MOTIONS = ("idle", "listen", "curious", "thinking", "nervous", "excited",
           "wave", "nod", "shake", "shrug", "neutral")


def motion_request(motion, level=2, arm=None, variation=35, tempo=100, gaze=0, seed=None):
    if motion not in MOTIONS:
        raise ValueError("Unknown motion")
    if seed is None:
        seed = secrets.randbelow(65536)
    for name, value, low, high in (
        ("level", level, 1, 3), ("variation", variation, 0, 100),
        ("tempo", tempo, 50, 150), ("gaze", gaze, -10, 10), ("seed", seed, 0, 65535)
    ):
        if type(value) is not int or not low <= value <= high:
            raise ValueError(f"{name} must be an integer from {low} to {high}")
    if motion == "wave" and arm is None:
        arm = "right"
    if arm is not None and (motion != "wave" or arm not in ("left", "right")):
        raise ValueError("Only wave accepts an arm: left or right")
    command = f"{motion} {level}" + (f" {arm}" if arm else "")
    command += f" seed={seed} v={variation} speed={tempo} gaze={gaze}"
    expected = f"OK requested motion={motion} level={level}" + (f" arm={arm}" if arm else "")
    expected += f" seed={seed} variation={variation} tempo={tempo} gaze={gaze} mode=dry_run"
    return command, expected


class Brains:
    def __init__(self, port="/dev/serial0"):
        self.lock = threading.Lock()
        self.port = serial.Serial(port=None, baudrate=115200, timeout=0.2,
                                  write_timeout=1, exclusive=True)
        self.port.dtr = self.port.rts = False
        self.port.port = port
        self.port.open()
        try:
            self.port.reset_input_buffer()
            self.port.write(b"\n")
            self.link = self._request("link", r"LINK via=(?:pi|usb) uart1=ready tx=21 rx=20 baud=115200 pi_lines=\d+")
            if port == "/dev/serial0" and "via=pi " not in self.link:
                raise RuntimeError("Unexpected UART: expected Pi link")
            self.status()
        except Exception:
            self.close()
            raise

    def close(self):
        self.port.close()

    def _request(self, command, expected):
        with self.lock:
            self.port.write((command + "\n").encode("ascii"))
            deadline = time.monotonic() + 2
            last = ""
            while time.monotonic() < deadline:
                raw = self.port.read_until(b"\n", size=256)
                if not raw:
                    continue
                last = raw.decode("ascii", errors="replace").strip()
                if not raw.endswith(b"\n"):
                    continue
                if re.fullmatch(expected, last):
                    return last
                if last.startswith("ERR ") and command != "link":
                    raise RuntimeError(last)
            self.close()
            raise RuntimeError(f"No matching ESP32 reply for {command!r}. Last line: {last!r}. Reconnect.")

    def status(self):
        return self._request("status", r"STATUS mode=dry_run servo_outputs=disabled requests=\d+ last_motion=\w+.*")

    def stop(self):
        return self._request("stop", "OK stopped mode=dry_run")

    def move(self, motion, **options):
        command, expected = motion_request(motion, **options)
        return self._request(command, re.escape(expected))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/serial0")
    parser.add_argument("command", nargs="?", choices=(*MOTIONS, "status", "stop", "test"), default="status")
    parser.add_argument("level", nargs="?", type=int, default=2)
    parser.add_argument("--arm", choices=("left", "right"))
    parser.add_argument("--variation", type=int, default=35)
    parser.add_argument("--tempo", type=int, default=100)
    parser.add_argument("--gaze", type=int, default=0)
    parser.add_argument("--seed", type=int)
    args = parser.parse_args()
    try:
        with closing(Brains(args.port)) as board:
            print(board.link)
            if args.command == "status":
                print(board.status())
            elif args.command == "stop":
                print(board.stop())
            elif args.command == "test":
                try:
                    print(board.move("wave", level=2, arm="left", seed=4312))
                    if "last_motion=wave level=2 arm=left" not in board.status():
                        raise RuntimeError("Wave was not recorded")
                finally:
                    if board.port.is_open:
                        print(board.stop())
                if "last_motion=none" not in board.status():
                    raise RuntimeError("Stop was not confirmed")
                print("PASS: wave acknowledged and stopped. Servo outputs disabled.")
            else:
                print(board.move(args.command, level=args.level, arm=args.arm, variation=args.variation,
                                 tempo=args.tempo, gaze=args.gaze, seed=args.seed))
    except (OSError, RuntimeError, ValueError) as error:
        parser.exit(1, f"Brains: {error}\n")


if __name__ == "__main__":
    main()
