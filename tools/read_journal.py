#!/usr/bin/env python3
"""Read the on-device journal + battery log from FFat over serial.

The board writes diagnostics to FFat because USB-CDC resets the chip and drops
output. There is no way to mount the FAT partition from Windows without extra
tooling, so the firmware exposes the files via a tiny serial command protocol:
send 'L' to dump /journal.log, 'B' for /battery.csv, 'C' to clear.
"""
import sys
import time

import serial

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM3"
CMD = sys.argv[2] if len(sys.argv) > 2 else "L"

# The firmware must implement this; until it does, print nothing gracefully.


def main() -> int:
    try:
        s = serial.Serial(PORT, 115200, timeout=0.5)
    except Exception as e:
        print(f"cannot open {PORT}: {e}")
        return 1
    time.sleep(0.3)
    s.reset_input_buffer()
    s.write((CMD + "\n").encode())
    s.flush()

    buf = ""
    end = time.time() + 12
    while time.time() < end:
        chunk = s.read(1024)
        if chunk:
            buf += chunk.decode("utf-8", "replace")
            if "END" in buf:
                break
    s.close()
    print(f"--- {CMD} ---")
    print(buf.strip() or "(no data)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
