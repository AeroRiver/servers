import io
import json
import socket
import unittest
from contextlib import redirect_stderr

import tablets


class MonitorTest(unittest.TestCase):
    def test_address_forms(self):
        self.assertEqual(12345, tablets.arguments([]).port)
        self.assertEqual(12346, tablets.arguments(["mfd"]).port)
        self.assertEqual(4444, tablets.arguments(["-v", "localhost", "4444"]).port)
        with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            tablets.arguments(["localhost", "65536"])

    def test_acquisition_and_receipt(self):
        row = {"sample_time_ms": 100}
        msg, last = tablets.describe(row, 120, None)
        self.assertIn("idade_ms=não_verificada", msg)
        msg, last = tablets.describe(row, 150, last, True)
        self.assertIn("idade_ms=50", msg)
        self.assertIn("repetida", msg)
        msg, last = tablets.describe(row, 90, 110, True)
        self.assertIn("relógio_futuro", msg)
        self.assertIn("fora_de_ordem", msg)
        self.assertEqual(110, last)
        for stamp in [None, 0, True, "100", 1.5, 2**63]:
            with self.assertRaises(ValueError):
                tablets.describe({"sample_time_ms": stamp}, 130, last)

    def collect(self, data):
        a, b = socket.socketpair()
        with a, b:
            a.sendall(data)
            a.shutdown(socket.SHUT_WR)
            return list(tablets.iter_json_from_stream(b))

    def test_stream(self):
        obj = {"suggestion": "Atenção"}
        wire = (json.dumps(obj, ensure_ascii=False) + "\n").encode()
        self.assertEqual([obj, obj], self.collect(wire + wire))
        for data in (b"{}", b"{}\x00\n", b"[]\n", b"\xff\n", b"a" * 16385 + b"\n"):
            with self.assertRaises(ValueError):
                self.collect(data)
