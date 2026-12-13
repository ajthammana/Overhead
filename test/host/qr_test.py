"""Encodes settings-page URLs with the firmware's QR encoder and reads them back
with OpenCV's QR detector."""
import subprocess
import sys
import tempfile
from pathlib import Path

import cv2

HARNESS = sys.argv[1]
URLS = ["HTTP://192.168.86.189/", "HTTP://10.0.0.5/", "HTTP://255.255.255.255/", "HTTP://OVERHEAD.LOCAL/"]
failures = 0
with tempfile.TemporaryDirectory() as tmp:
    img = Path(tmp) / "q.pgm"
    for url in URLS:
        subprocess.run([HARNESS, url, str(img)], check=True)
        text, _, _ = cv2.QRCodeDetector().detectAndDecode(cv2.imread(str(img), cv2.IMREAD_GRAYSCALE))
        if text != url:
            failures += 1
            print(f"FAIL {url!r} decoded as {text!r}")
    # Too long, and lower case (not in alphanumeric mode): refused, not mis-encoded.
    for bad in ["HTTP://192.168.100.200/SETTINGS", "http://10.0.0.5/"]:
        if subprocess.run([HARNESS, bad, str(img)]).returncode != 1:
            failures += 1
            print(f"FAIL {bad!r} should be refused")
print("qr: ok" if not failures else f"qr: {failures} failure(s)")
sys.exit(1 if failures else 0)
