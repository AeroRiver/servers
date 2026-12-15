import time
from relay import Relay, INPUT, OUTPUT, frame, line, now


class ContractRegression(Relay):
    def test_preserve_marker(self):
        src, dst = self.pair()
        sent = frame()
        src.sendall(line(sent))
        self.assertEqual(sent, self.read(dst))

    def test_preserve_motor_data(self):
        src, dst = self.pair("mfd")
        sent = frame("mfd")
        src.sendall(line(sent))
        self.assertEqual(sent, self.read(dst))

    def test_future_is_not_valid(self):
        src, dst = self.pair()
        src.sendall(line(frame(stamp=now() + 60000)))
        self.assertIsNone(self.read(dst))

    def test_source_lost(self):
        src, dst = self.pair()
        src.sendall(line(frame()))
        self.assertIsNotNone(self.read(dst))
        src.close()
        self.expect_loss(dst)

    def test_consumer_first(self):
        dst = self.connect(OUTPUT["pfd"])
        src = self.connect(INPUT["pfd"])
        src.sendall(line(frame()))
        self.assertIsNotNone(self.read(dst))

    def test_split_object(self):
        src, dst = self.pair()
        raw = line(frame())
        src.sendall(raw[:16])
        time.sleep(0.1)
        src.sendall(raw[16:])
        self.assertIsNotNone(self.read(dst))
