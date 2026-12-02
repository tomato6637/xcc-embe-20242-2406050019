"""One serial owner, in-memory cache and a phone-friendly HTTP interface."""
import argparse
from collections import deque
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import logging
from pathlib import Path
import queue
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'python-packages'))


def time_packet(now):
    return bytes([now.year % 100, now.month, now.day, now.isoweekday(), now.hour, now.minute, now.second])


class Lines:
    def __init__(self):
        self.buffer = b''

    def feed(self, data):
        self.buffer += data
        parts = self.buffer.split(b'\n')
        self.buffer = parts.pop()[-2048:]
        result = []
        for part in parts:
            try:
                text = part.rstrip(b'\r').decode('ascii')
            except UnicodeDecodeError:
                continue
            # Opening the bridge can leave old noise ahead of the first frame.
            starts = [text.find(p) for p in ('ENV,', 'ERR,', 'ACK,', 'TIME,') if p in text]
            if starts:
                result.append(text[min(starts):])
        return result


class State:
    def __init__(self):
        self.lock = threading.RLock()
        self.connected = False
        self.sample = None
        self.history = deque(maxlen=180)
        self.error = None
        self.count = 0
        self.last_ack = None
        self.time_generation = 0
        self.last_time = ('', 0)
        self.sync = {'status': 'idle', 'message': '尚未校时'}

    def accept(self, line, received=None):
        received = time.time() if received is None else received
        parts = line.split(',')
        with self.lock:
            try:
                if parts[0] == 'ENV' and len(parts) == 5:
                    stamp = datetime.strptime(parts[1], '%y-%m-%d %H:%M:%S')
                    temp, humidity, status = map(int, parts[2:])
                    if status:
                        self.error = f'DHT11 状态 {status}'
                        return True
                    if not -400 <= temp <= 800 or not 0 <= humidity <= 1000:
                        return False
                    self.count += 1
                    self.sample = dict(temperature=temp / 10, humidity=humidity / 10,
                                       device_time=stamp.isoformat(' '), received_at=received,
                                       sequence=self.count)
                    self.history.append(self.sample.copy())
                    self.error = None
                    return True
                if parts[0] == 'ERR':
                    self.error = ','.join(parts[1:]) or '传感器错误'
                    return True
                if parts[0] == 'ACK' and len(parts) == 2:
                    self.last_ack = int(parts[1]) % 256
                    return True
                if parts[0] == 'TIME':
                    self.last_time = (line, received)
                    self.time_generation += 1
                    return True
            except (ValueError, OverflowError):
                return False
        return False

    def snapshot(self, now=None):
        now = time.time() if now is None else now
        with self.lock:
            result = dict(self.sample or dict(temperature=None, humidity=None, received_at=None,
                                              device_time=None, sequence=0))
            age = None if not self.sample else max(0, now - self.sample['received_at'])
            if not self.connected:
                status = 'disconnected'
            elif age is None:
                status = 'waiting'
            elif age > 7:
                status = 'stale'
            elif self.error:
                status = 'sensor_error'
            else:
                status = 'normal'
            result.update(status=status, connected=self.connected, age=age, error=self.error,
                          history=list(self.history), sync=self.sync.copy())
            return result


class SerialWorker(threading.Thread):
    def __init__(self, state, port, baud):
        super().__init__(daemon=True)
        self.state, self.port, self.baud = state, port, baud
        self.commands = queue.Queue(maxsize=1)
        self.stopping = threading.Event()
        self.frames = Lines()

    def read(self, device):
        for line in self.frames.feed(device.read(device.in_waiting or 1)):
            logging.info('RX %s', line)
            self.state.accept(line)

    def align(self, device):
        # All date fields exclude 0xFF. Seven sentinels must complete at least
        # one invalid frame. Its TIME response reveals a known packet boundary.
        self.frames = Lines()
        device.reset_input_buffer()
        marker = self.state.time_generation
        device.write(b'\xff' * 7)
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline:
            self.read(device)
            if self.state.time_generation > marker:
                break
        else:
            raise TimeoutError('未收到探测 TIME，无法确定七字节边界')
        # There may be trailing sentinel bytes in the next frame. Add one byte
        # at a time until a new rejection identifies its exact end.
        for _ in range(7):
            old = self.state.time_generation
            device.write(b'\xff')
            deadline = time.monotonic() + 0.18
            while time.monotonic() < deadline:
                self.read(device)
                if self.state.time_generation > old:
                    return
        raise TimeoutError('七字节边界重同步失败')

    def synchronize(self, device):
        with self.state.lock:
            self.state.sync = dict(status='pending', message='正在重同步并等待开发板确认')
        try:
            self.align(device)
            now = datetime.now()
            marker = self.state.time_generation
            packet = time_packet(now)
            logging.info('TX TIME %s %s', now.isoformat(' '), packet.hex(' '))
            device.write(packet)
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline:
                self.read(device)
                event = getattr(self.state, 'last_time', ('', 0))
                if self.state.time_generation > marker:
                    text = event[0]
                    # The expected confirmation contains the exact requested
                    # date/time, plus OK. ACK alone never means success.
                    if 'OK' in text.split(',') and now.strftime('%y-%m-%d %H:%M:%S') in text:
                        with self.state.lock:
                            self.state.sync = dict(status='success', message='开发板已确认：' + now.strftime('%Y-%m-%d %H:%M:%S'))
                        return
                    raise ValueError('开发板未接受本次时间：' + text)
            raise TimeoutError('等待 TIME 确认超时')
        except (ValueError, TimeoutError) as exc:
            logging.warning('SYNC %s', exc)
            with self.state.lock:
                self.state.sync = dict(status='failed', message=str(exc))

    def run(self):
        import serial
        while not self.stopping.is_set():
            try:
                with serial.Serial(self.port, self.baud, timeout=0.05, write_timeout=1) as device:
                    self.frames = Lines()
                    with self.state.lock:
                        self.state.connected = True
                    logging.info('OPEN %s %s', self.port, self.baud)
                    while not self.stopping.is_set():
                        self.read(device)
                        try:
                            self.commands.get_nowait()
                        except queue.Empty:
                            continue
                        self.synchronize(device)
            except (serial.SerialException, OSError) as exc:
                logging.warning('DISCONNECTED %s', exc)
            finally:
                with self.state.lock:
                    self.state.connected = False
                    if self.state.sync['status'] in ('queued', 'pending'):
                        self.state.sync = dict(status='failed', message='串口已断开，校时未确认')
                while not self.commands.empty():
                    try:
                        self.commands.get_nowait()
                    except queue.Empty:
                        break
            self.stopping.wait(1)


def make_handler(state, worker):
    class Handler(BaseHTTPRequestHandler):
        def send_json(self, code, data):
            body = json.dumps(data, ensure_ascii=False).encode('utf-8')
            self.send_response(code)
            self.send_header('Content-Type', 'application/json; charset=utf-8')
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == '/api/data':
                self.send_json(200, state.snapshot())
            elif self.path in ('/', '/index.html'):
                body = (ROOT / 'host' / 'index.html').read_bytes()
                self.send_response(200)
                self.send_header('Content-Type', 'text/html; charset=utf-8')
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            else:
                self.send_json(404, {'error': 'not found'})

        def do_POST(self):
            if self.path != '/api/sync':
                return self.send_json(404, {'error': 'not found'})
            origin = self.headers.get('Origin')
            if origin and origin != 'http://' + self.headers.get('Host', ''):
                return self.send_json(403, {'error': 'invalid origin'})
            with state.lock:
                if not state.connected:
                    return self.send_json(503, {'error': '串口未连接'})
                if state.sync['status'] in ('queued', 'pending'):
                    return self.send_json(409, {'error': '已有校时请求正在处理'})
                state.sync = dict(status='queued', message='校时已排队，等待开发板确认')
                try:
                    worker.commands.put_nowait('sync')
                except queue.Full:
                    state.sync = dict(status='failed', message='校时队列已满')
                    return self.send_json(409, {'error': 'queue full'})
            self.send_json(202, {'status': 'queued'})

        def log_message(self, fmt, *args):
            logging.debug('HTTP %s', fmt % args)
    return Handler


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--port', default='COM3')
    parser.add_argument('--baud', type=int, default=115200)
    parser.add_argument('--bind', default='0.0.0.0')
    parser.add_argument('--http-port', type=int, default=8765)
    args = parser.parse_args()
    (ROOT / 'evidence').mkdir(exist_ok=True)
    logging.basicConfig(level=logging.INFO, format='%(asctime)s %(message)s',
                        handlers=[logging.FileHandler(ROOT / 'evidence' / 'gateway.log', encoding='utf-8')])
    state = State()
    worker = SerialWorker(state, args.port, args.baud)
    server = ThreadingHTTPServer((args.bind, args.http_port), make_handler(state, worker))
    worker.start()
    logging.info('HTTP http://127.0.0.1:%s serial=%s', args.http_port, args.port)
    print(f'Monitor running: http://127.0.0.1:{args.http_port}  ({args.port})', flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        worker.stopping.set()
        server.server_close()
        worker.join(timeout=5)

if __name__ == '__main__':
    main()
