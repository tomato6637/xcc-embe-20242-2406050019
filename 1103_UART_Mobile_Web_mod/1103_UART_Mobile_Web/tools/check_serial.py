"""Read the real board and optionally issue a seven-byte clock packet."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent / 'python-packages'))
import serial
from datetime import datetime
import time

with serial.Serial('COM3', 115200, timeout=0.1) as port:
    port.reset_input_buffer()
    if '--sync' in sys.argv:
        port.write(bytes([255]) * 14)
    end = time.monotonic() + 3
    while time.monotonic() < end:
        line = port.readline()
        if line:
            print(repr(line), flush=True)
    if '--sync' in sys.argv:
        now = datetime.now()
        packet = bytes([now.year % 100, now.month, now.day, now.isoweekday(), now.hour, now.minute, now.second])
        print('TX', packet.hex(' '), flush=True)
        port.write(packet)
        end = time.monotonic() + 4
        while time.monotonic() < end:
            line = port.readline()
            if line:
                print(repr(line), flush=True)
