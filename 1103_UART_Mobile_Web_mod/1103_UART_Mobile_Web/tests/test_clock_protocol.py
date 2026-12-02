import ctypes
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]

class FirmwareCalendarTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        library = ROOT / 'tests' / 'clock_protocol.dll'
        subprocess.run(['gcc', '-shared', str(ROOT/'Core/Src/clock_protocol.c'), '-o', str(library)], check=True)
        cls.valid = ctypes.CDLL(str(library)).Clock_Valid
        cls.valid.argtypes = [ctypes.POINTER(ctypes.c_uint8)]

    def check(self, fields):
        return bool(self.valid((ctypes.c_uint8*7)(*fields)))

    def test_real_calendar_boundaries(self):
        self.assertTrue(self.check([24,2,29,4,23,59,59]))
        self.assertTrue(self.check([0,2,29,2,0,0,0]))
        for fields in ([26,2,29,7,1,1,1], [26,4,31,1,1,1,1],
                       [26,0,1,1,1,1,1], [26,12,2,0,1,1,1],
                       [26,12,2,3,24,0,0], [255]*7):
            self.assertFalse(self.check(fields))
