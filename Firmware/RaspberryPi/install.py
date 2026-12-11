"""Check the Pi's UART link and install missing camera dependencies."""
import subprocess
import sys
from pathlib import Path
from people import MODEL


def main():
    controller = Path(__file__).with_name("controller.py")
    subprocess.run([sys.executable, str(controller), "test"], check=True)
    check = [sys.executable, "-c", "from picamera2.devices import IMX500; import simplejpeg"]
    packages = []
    if subprocess.run(check, stderr=subprocess.DEVNULL).returncode:
        packages.append("python3-picamera2")
    if not MODEL.is_file():
        packages.append("imx500-all")
    if packages:
        print("Missing Pi camera dependencies:", ", ".join(packages), flush=True)
        subprocess.run(["sudo", "apt", "install", *packages], check=True)
    subprocess.run(check, check=True)
    if not MODEL.is_file():
        sys.exit(f"Missing model: {MODEL}. Check the imx500-all installation.")
    print("PASS: IMX500 camera libraries and person detection model found.")


if __name__ == "__main__":
    main()
