import socket
import subprocess
import os
import time

from relay import Relay, ROOT, INPUT, OUTPUT, frame, line, now


class StreamTest(Relay):
    def until_stamp(self, dest, timestamp):
        deadline = time.monotonic() + 1.5
        while time.monotonic() < deadline:
            msg = self.read(dest)
            self.assertIsNotNone(msg)
            if msg["sample_time_ms"] == timestamp:
                return msg
        self.fail("No new acquisition")

    def test_parallel_channels_and_readers(self):
        pfd, panel = self.pair()
        mfd, engines = self.pair("mfd")
        second = self.connect(OUTPUT["pfd"])
        a = frame()
        b = frame("mfd", suggestion="Teste ç { }")
        pfd.sendall(line(a))
        mfd.sendall(line(b))
        self.assertEqual(a, self.read(panel))
        self.assertEqual(b, self.read(engines))
        self.assertEqual(a, self.read(second))
        pfd.close()
        self.expect_loss(panel)
        self.expect_loss(second)
        self.assertEqual(b, self.read(engines))

    def test_source_identity_and_recovery(self):
        src, panel = self.pair()
        t = now() - 200
        src.sendall(line(frame(stamp=t)))
        self.assertEqual(t, self.read(panel)["sample_time_ms"])
        other = self.connect(INPUT["pfd"])
        self.assertEqual(b"", other.recv(1))
        src.close()
        self.expect_loss(panel)
        src, panel = self.pair()
        src.sendall(line(frame(stamp=t)))
        self.assertIsNone(self.read(panel))
        target = self.connect(OUTPUT["pfd"])
        src.sendall(line(frame(stamp=t+1)))
        self.assertEqual(t+1, self.read(target)["sample_time_ms"])

    def test_batched_frames_invalid_recovery_and_overflow(self):
        src, target = self.pair()
        t = now() - 200
        src.sendall(line(frame(stamp=t)) + line(frame(stamp=t+1)))
        self.assertEqual(frame(stamp=t+1), self.until_stamp(target, t+1))
        src.sendall(b"x" * 18000 + b"\n")
        self.expect_loss(target)
        target = self.connect(OUTPUT["pfd"])
        src.sendall(line(frame(stamp=t+2)))
        self.assertEqual(t+2, self.read(target)["sample_time_ms"])
        src.sendall(b"{}\n")
        self.expect_loss(target)
        target = self.connect(OUTPUT["pfd"])
        src.sendall(line(frame(stamp=t+3)))
        self.assertEqual(t+3, self.read(target)["sample_time_ms"])

    def test_repetition_expires_and_no_stale_cache(self):
        src, target = self.pair()
        sample = frame(stamp=now() - 4400)
        src.sendall(line(sample))
        self.assertEqual(sample, self.read(target))
        for _ in range(8):
            time.sleep(0.1)
            src.sendall(line(sample))
        self.expect_loss(target)
        fresh = self.connect(OUTPUT["pfd"])
        with self.assertRaises(socket.timeout):
            self.read(fresh, 0.15)
        data = frame()
        src.sendall(line(data))
        self.assertEqual(data, self.read(fresh))

    def test_older_acquisition_is_not_a_recovery(self):
        src, target = self.pair()
        sent = frame()
        src.sendall(line(sent))
        self.assertEqual(sent, self.read(target))
        src.sendall(line(frame(stamp=sent["sample_time_ms"]-1)))
        self.expect_loss(target)

    def test_mfd_group_time_and_pressure_unit(self):
        src, target = self.pair("mfd")
        t = now() - 100
        times = dict.fromkeys(["motors", "electrical", "fuel", "doors", "alerts"], t)
        times["electrical"] -= 10000
        sent = frame("mfd", t, group_time_ms=times)
        src.sendall(line(sent))
        self.assertEqual(sent, self.read(target))
        bad = frame("mfd", t+1)
        del bad["oil_press_unit"]
        src.sendall(line(bad))
        self.expect_loss(target)

    def test_malformed_after_valid(self):
        src, target = self.pair()
        src.sendall(line(frame()))
        self.assertIsNotNone(self.read(target))
        src.sendall(b'{"bad":\xff}\n')
        self.expect_loss(target)


class Timeouts(Relay):
    config = {"MAX_AGE_MS": "350", "SOURCE_IDLE_MS": "750"}

    def test_silence_ends_session_and_releases_input(self):
        src, panel = self.pair()
        src.sendall(line(frame()))
        self.assertIsNotNone(self.read(panel))
        self.expect_loss(panel)
        src.settimeout(2)
        self.assertEqual(b"", src.recv(1))
        replacement, target = self.pair()
        replacement.sendall(line(frame()))
        self.assertIsNotNone(self.read(target))


class SlowReader(Relay):
    config = {"WRITE_TIMEOUT_MS": "100", "PFD_HZ": "250"}

    def test_nonreading_peer_does_not_stall_other_displays(self):
        src, slow = self.pair()
        slow.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2048)
        fast = self.connect(OUTPUT["pfd"])
        mfd, other = self.pair("mfd")
        large = frame(extra="a" * 12000)
        src.sendall(line(large))
        start = time.monotonic()
        count = 0
        while time.monotonic() - start < 0.6:
            self.assertEqual(large, self.read(fast))
            count += 1
        self.assertGreater(count, 10)
        data = frame("mfd")
        mfd.sendall(line(data))
        self.assertEqual(data, self.read(other))


class Startup(Relay):
    def test_invalid_settings_and_bind_failure(self):
        src, target = self.pair()
        src.sendall(line(frame()))
        self.assertIsNotNone(self.read(target))
        for overrides in ({}, {"PFD_IN_PORT": "12345"}, {"MFD_OUT_PORT": "0"},
                          {"PFD_HZ": "xyz"}, {"SOURCE_BIND": "invalid"}, {"MAX_AGE_MS": "5001"}):
            result = subprocess.run([str(ROOT / "server")], env=dict(os.environ, **overrides),
                                    capture_output=True, timeout=2)
            self.assertEqual(1, result.returncode)
            if overrides:
                self.assertNotIn(b"bind:", result.stderr)
            else:
                self.assertIn(b"bind:", result.stderr)
