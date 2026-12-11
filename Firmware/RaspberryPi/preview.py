"""Private browser preview for the Pi camera and dry-run UART controller."""

import argparse
from collections import deque
import json
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from controller import Brains, MOTIONS


PORT = 8766
PAGE = Path(__file__).with_name("preview.html").read_bytes()
CAMERA = ["rpicam-vid", "--nopreview", "--timeout", "0", "--codec", "mjpeg",
          "--width", "640", "--height", "480", "--framerate", "12",
          "--quality", "75", "--output", "-"]


def camera_log(stream, recent, server):
    with stream:
        for raw in stream:
            message = raw.decode("utf-8", errors="replace").strip()
            if message.startswith("BRAINS_TRACK "):
                sample = json.loads(message.split(" ", 1)[1])
                now = time.monotonic()
                if sample["inference"]:
                    server.last_inference = now
                server.detection = (now, sample["target"])
                continue
            if message:
                print(message, file=sys.stderr, flush=True)
                recent.append(message[-320:])


def camera_failure(messages):
    details = next((line for line in reversed(messages)
                    if "error" in line.lower() or "failed" in line.lower()), None)
    if details is None:
        details = messages[-1] if messages else "No frames received. Run rpicam-hello --list-cameras."
    return f"Camera stopped: {details}"


def jpeg_frames(stream):
    buffer = bytearray()
    while chunk := stream.read1(32768):
        buffer.extend(chunk)
        while True:
            start = buffer.find(b"\xff\xd8")
            if start == -1:
                del buffer[:-1]
                break
            if start:
                del buffer[:start]
            end = buffer.find(b"\xff\xd9", 2)
            if end == -1:
                if len(buffer) > 2_000_000:
                    raise RuntimeError("Invalid MJPEG frame")
                break
            yield bytes(buffer[:end + 2])
            del buffer[:end + 2]


class Handler(BaseHTTPRequestHandler):
    def allowed(self):
        host = self.headers.get("Host")
        if host not in (f"localhost:{PORT}", f"127.0.0.1:{PORT}", f"[::1]:{PORT}"):
            return False
        return self.headers.get("Sec-Fetch-Site") in (None, "same-origin", "none")

    def respond(self, body, content_type="application/json", status=200):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("Cross-Origin-Resource-Policy", "same-origin")
        if self.path == "/tracking":
            self.send_header("Access-Control-Allow-Origin", "http://127.0.0.1:8765")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/tracking":
            if self.headers.get("Host") not in (f"127.0.0.1:{PORT}", f"localhost:{PORT}"):
                return self.send_error(403)
            origin = self.headers.get("Origin")
            if origin not in (None, "http://127.0.0.1:8765", f"http://127.0.0.1:{PORT}", f"http://localhost:{PORT}"):
                return self.send_error(403)
            timestamp, target = self.server.detection
            now = time.monotonic()
            live = self.server.tracking and self.server.camera_status == "Live"
            return self.respond({"enabled": self.server.tracking, "camera": self.server.camera_status,
                                 "inference": live and now - self.server.last_inference < 1.5,
                                 "target": target if live and now - timestamp < 0.7 else None})
        if not self.allowed():
            return self.send_error(403)
        if self.path == "/":
            return self.respond(PAGE, "text/html; charset=utf-8")
        if self.path == "/state":
            return self.respond({"link": self.server.link, "motions": MOTIONS,
                                 "camera": self.server.camera_status})
        if self.path in ("/stream", "/stream?people=1"):
            return self.stream_camera(self.path.endswith("?people=1"))
        self.send_error(404)

    def do_POST(self):
        if not self.allowed() or self.headers.get("Content-Type") != "application/json":
            return self.send_error(403)
        if self.path != "/control":
            return self.send_error(404)
        board = self.server.board
        if not board:
            return self.respond({"error": self.server.link}, status=503)
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 512:
                raise ValueError("Invalid request length")
            payload = json.loads(self.rfile.read(length))
            if not isinstance(payload, dict):
                raise ValueError("Expected a motion request")
            if payload == {"command": "stop"}:
                result = board.stop()
            elif payload == {"command": "status"}:
                result = board.status()
            else:
                result = board.move(**payload)
            self.respond({"reply": result})
        except (ValueError, TypeError) as error:
            self.respond({"error": str(error)}, status=400)
        except (RuntimeError, OSError) as error:
            self.respond({"error": str(error)}, status=503)

    def stream_camera(self, tracking):
        if not self.server.camera_lock.acquire(blocking=False):
            return self.send_error(409, "Close the other preview first")
        camera = None
        started = False
        try:
            self.server.camera_status = "Starting camera"
            self.server.tracking = tracking
            self.server.detection = (0, None)
            self.server.last_inference = 0
            command = [sys.executable, "-u", str(Path(__file__).with_name("people.py"))] if tracking else CAMERA
            camera = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                      stdin=subprocess.DEVNULL)
            messages = deque(maxlen=12)
            logger = threading.Thread(target=camera_log, args=(camera.stderr, messages, self.server), daemon=True)
            logger.start()
            self.connection.settimeout(5)
            for frame in jpeg_frames(camera.stdout):
                if not started:
                    self.send_response(200)
                    self.send_header("Content-Type", "multipart/x-mixed-replace; boundary=frame")
                    self.send_header("Cache-Control", "no-store")
                    self.send_header("Cross-Origin-Resource-Policy", "same-origin")
                    self.end_headers()
                    started = True
                    self.server.camera_status = "Live"
                self.wfile.write(b"--frame\r\nContent-Type: image/jpeg\r\nContent-Length: " +
                                 str(len(frame)).encode() + b"\r\n\r\n" + frame + b"\r\n")
            logger.join(timeout=1)
            self.server.camera_status = camera_failure(messages.copy())
        except FileNotFoundError:
            self.server.camera_status = "Install rpicam-apps-lite and imx500-all, then reboot."
        except (ConnectionError, TimeoutError):
            self.server.camera_status = "Off"
            return
        except (OSError, RuntimeError) as error:
            self.server.camera_status = str(error)
        finally:
            self.server.tracking = False
            self.server.detection = (0, None)
            if camera:
                camera.stdout.close()
                camera.terminate()
                try:
                    camera.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    camera.kill()
                    camera.wait()
            self.server.camera_lock.release()
        if not started:
            self.send_error(503, "Camera unavailable")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/serial0", help="ESP32 serial port")
    args = parser.parse_args()
    with ThreadingHTTPServer(("127.0.0.1", PORT), Handler) as server:
        server.camera_lock = threading.Lock()
        server.camera_status = "Off"
        server.tracking = False
        server.last_inference = 0
        server.detection = (0, None)
        server.board = None
        try:
            server.board = Brains(args.port)
            server.link = server.board.link
        except (OSError, RuntimeError) as error:
            server.link = f"Controller unavailable: {error}"
        print(server.link, flush=True)
        print("Open http://localhost:8766/ on your computer. Ctrl+C to close.", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            if server.board:
                server.board.close()


if __name__ == "__main__":
    main()
