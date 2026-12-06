"""Push a prepared 960x540 raw grayscale frame to the board over serial."""
from __future__ import annotations

import struct
import sys
import time
from pathlib import Path

import serial

PORT = "COM3"
BAUD = 115200
MAGIC = 0x31445045


def main() -> int:
    raw_path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("out/frame.raw")
    data = raw_path.read_bytes()
    print(f"frame: {raw_path} {len(data)} bytes")

    s = None
    for _ in range(30):
        try:
            s = serial.Serial(PORT, BAUD, timeout=1)
            break
        except Exception:
            time.sleep(0.5)
    if s is None:
        print("cannot open", PORT)
        return 1

    time.sleep(0.5)
    s.reset_input_buffer()

    # Wake the sketch: it prints READY on boot; we just push the frame.
    header = struct.pack("<II", MAGIC, len(data))
    s.write(header)
    t0 = time.time()
    s.write(data)
    s.flush()
    dt = time.time() - t0
    print(f"sent in {dt*1000:.0f} ms ({len(data)/dt/1024:.0f} KB/s)")

    # Read acknowledgement
    s.timeout = 20
    lines = []
    end = time.time() + 25
    while time.time() < end:
        try:
            line = s.readline().decode("utf-8", "replace").strip()
        except Exception:
            break
        if line:
            lines.append(line)
            if "DRAW" in line or "bad" in line:
                break
    s.close()
    print("board says:")
    for l in lines:
        print("  ", l)
    return 0


if __name__ == "__main__":
    sys.exit(main())
