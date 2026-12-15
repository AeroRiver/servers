"""Loopback harness for the compiled relay. Only synthetic messages."""
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import time
import unittest


ROOT = Path(__file__).resolve().parents[2]
LEGACY = os.environ.get("LEGACY_SINGLE_PORT") == "1"
OUTPUT = {"pfd": 12345, "mfd": 12346}
INPUT = OUTPUT if LEGACY else {"pfd": 12355, "mfd": 12356}


def now():
    return time.time_ns() // 1_000_000


def frame(channel="pfd", stamp=None, **changes):
    obj = json.loads((ROOT / "tests" / "fixtures" / (channel + ".json")).read_text())
    obj["sample_time_ms"] = now() - 50 if stamp is None else stamp
    return dict(obj, **changes)


def line(obj):
    return (json.dumps(obj, separators=(",", ":"), ensure_ascii=False) + "\n").encode()


class Relay(unittest.TestCase):
    config = {}

    def setUp(self):
        self.sockets = []
        self.buffers = {}
        env = dict(os.environ, **self.config)
        self.process = subprocess.Popen([str(ROOT / "server")], cwd=ROOT, env=env,
                                        stdout=subprocess.DEVNULL)
        self.addCleanup(self.shutdown)

    def shutdown(self):
        for sock in self.sockets:
            sock.close()
        if self.process.poll() is None:
            self.process.send_signal(signal.SIGINT)
        try:
            status = self.process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
            self.fail("Server did not stop")
        self.assertEqual(status, 0, "Server failed")

    def connect(self, port):
        deadline = time.monotonic() + 3
        while True:
            self.assertIsNone(self.process.poll(), "Listener failed at startup")
            try:
                sock = socket.create_connection(("127.0.0.1", port), timeout=1)
                self.sockets.append(sock)
                self.buffers[sock] = bytearray()
                if LEGACY:
                    time.sleep(0.08)
                return sock
            except ConnectionRefusedError:
                if time.monotonic() >= deadline:
                    raise
                time.sleep(0.02)

    def pair(self, channel="pfd"):
        return self.connect(INPUT[channel]), self.connect(OUTPUT[channel])

    def read(self, sock, timeout=1.5):
        buf = self.buffers[sock]
        deadline = time.monotonic() + timeout
        while b"\n" not in buf:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError("No complete line")
            sock.settimeout(remaining)
            data = sock.recv(32768)
            if not data:
                return None
            buf.extend(data)
            self.assertLess(len(buf), 65536)
        record, _, tail = buf.partition(b"\n")
        self.buffers[sock] = bytearray(tail)
        return json.loads(record)

    def expect_loss(self, target, timeout=1.0):
        # The relay signals loss by EOF. A few already delivered lines may be in flight.
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if self.read(target, max(0.01, end - time.monotonic())) is None:
                return
        self.fail("Stale telemetry kept flowing")
