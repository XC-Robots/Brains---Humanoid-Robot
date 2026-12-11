"""Exercise the flashed dry-run console over USB UART. Close other monitors first.

Run: python tools/test_console.py COM4
This test submits motion requests, but first checks that firmware reports dry_run.
It does not reset or flash the board. Output is saved to console-test-results.json.
"""
import json
from pathlib import Path
import sys
import time

import serial


def read_reply(port):
    result = bytearray()
    deadline = time.monotonic() + 2
    quiet_since = None
    while time.monotonic() < deadline:
        chunk = port.read(4096)
        if chunk:
            result.extend(chunk)
            quiet_since = time.monotonic()
        elif quiet_since is not None and time.monotonic() - quiet_since > 0.15:
            break
    return result.decode("utf-8", errors="replace").replace("\r", "")


def main():
    results = []
    port = serial.Serial()
    port.port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    port.baudrate = 115200
    port.timeout = 0.05
    port.dtr = False
    port.rts = False
    port.open()
    try:
        time.sleep(0.2)
        port.reset_input_buffer()

        def check(name, payload, expected):
            port.write(payload)
            port.flush()
            reply = read_reply(port)
            passed = reply.strip() == expected
            results.append({"name": name, "passed": passed, "reply": reply.strip()})
            if not passed:
                raise AssertionError(f"{name}: expected {expected!r}, received {reply!r}")

        # Inspect firmware mode before submitting any motion requests.
        port.write(b"\nstatus\n")
        status = read_reply(port)
        if "mode=dry_run servo_outputs=disabled" not in status:
            raise RuntimeError(f"Refusing motion tests: firmware is not dry_run: {status!r}")

        check("hello", b"hello\n", "Hello, human!")
        check("stop", b"stop\n", "OK stopped mode=dry_run")
        for action in ("neutral", "nervous", "excited"):
            for level in (1, 2, 3):
                check(f"{action} level {level}", f"{action} {level}\n".encode(),
                      f"OK requested motion={action} level={level} mode=dry_run")
        check("default level", b"nervous\n", "OK requested motion=nervous level=1 mode=dry_run")
        check("default wave", b"wave\n", "OK requested motion=wave level=1 arm=right mode=dry_run")
        for arm in ("left", "right"):
            for level in (1, 2, 3):
                check(f"wave {level} {arm}", f"wave {level} {arm}\n".encode(),
                      f"OK requested motion=wave level={level} arm={arm} mode=dry_run")

        for level in ("0", "4", "-1", "2foo", "1.5", "99999999999999999999"):
            check(f"reject level {level}", f"nervous {level}\n".encode(),
                  "ERR level must be 1, 2, or 3")
        check("reject arm", b"wave 2 sideways\n", "ERR arm must be left or right")
        check("extra argument", b"nervous 2 left\n", "ERR too many arguments")
        check("too many words", b"wave 2 left extra more\n", "ERR too many arguments")
        check("stop extra argument", b"stop now\n", "ERR this command takes no arguments")
        check("unknown action", b"walk 2\n", "ERR unknown command; type help")
        check("overlong valid prefix", b"hello" + b" " * 100 + b"stop\n",
              "ERR line too long or contains unsupported characters")
        check("embedded null", b"hello\x00\n", "ERR line too long or contains unsupported characters")
        check("non ASCII", b"hello\xff\n", "ERR line too long or contains unsupported characters")
        check("backspace", b"hellx\bo\n", "Hello, human!")
        check("delete", b"hellx\x7fo\n", "Hello, human!")
        check("CR", b"hello\r", "Hello, human!")
        check("CRLF and blank lines", b"\r\nhello\r\n\r\n", "Hello, human!")
        check("whitespace", b" \tnervous\t2 \n", "OK requested motion=nervous level=2 mode=dry_run")

        port.write(b"ner")
        time.sleep(0.05)
        check("fragmented input", b"vous 3\n", "OK requested motion=nervous level=3 mode=dry_run")

        port.write(b"status\n")
        before = read_reply(port)
        check("invalid request preserves state", b"wave 0 left\n", "ERR level must be 1, 2, or 3")
        check("state unchanged", b"status\n", before.strip())
        check("multiple commands", b"hello\nstop\nhello\n",
              "Hello, human!\nOK stopped mode=dry_run\nHello, human!")

        port.write(b"status\n")
        after = read_reply(port)
        assert "last_motion=none" in after, after
        print(f"PASS: {len(results)} checks; final state is stopped (dry run).")
    finally:
        port.close()
        destination = Path(__file__).resolve().parents[1] / "console-test-results.json"
        destination.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
