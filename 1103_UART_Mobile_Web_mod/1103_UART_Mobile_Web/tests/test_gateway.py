import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'host'))
from gateway import State, Lines, time_packet
from datetime import datetime

class GatewayTests(unittest.TestCase):
    def test_fragmented_and_coalesced_lines(self):
        frames = Lines()
        self.assertEqual(frames.feed(b'ENV,26-12-02 08:00:00,19'), [])
        self.assertEqual(len(frames.feed(b'4,570,0\r\nACK,1\r\n')), 2)

    def test_error_and_expiry_retain_last_good_value(self):
        s = State()
        s.connected = True
        self.assertTrue(s.accept('ENV,26-12-02 08:00:00,194,570,0', 10))
        self.assertEqual(s.snapshot(11)['temperature'], 19.4)
        s.accept('ERR,DHT11,1', 12)
        self.assertEqual(s.snapshot(12)['status'], 'sensor_error')
        self.assertEqual(s.snapshot(12)['received_at'], 10)
        self.assertEqual(s.snapshot(18)['status'], 'stale')
        s.connected = False
        self.assertEqual(s.snapshot(18)['status'], 'disconnected')

    def test_reject_invalid_measurement_and_limit_history(self):
        s = State()
        self.assertFalse(s.accept('ENV,bad,9999,500,0', 1))
        for i in range(200):
            s.accept('ENV,26-12-02 08:00:00,194,570,0', i)
        self.assertEqual(len(s.history), 180)
        self.assertFalse(s.accept('ENV,26-12-02 08:00:00,nan,570,0', 201))

    def test_clock_packet_order(self):
        self.assertEqual(time_packet(datetime(2026, 12, 2, 8, 41, 33)), bytes([26, 12, 2, 3, 8, 41, 33]))

if __name__ == '__main__':
    unittest.main()
