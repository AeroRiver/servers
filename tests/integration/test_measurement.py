import json
import selectors
import time

from relay import Relay, frame, line, now


class Measurement(Relay):
    def test_synthetic_cadence(self):
        # Characterization only. Do not turn shared-runner timing into deployment thresholds.
        sources = {}
        samples = {}
        buffers = {}
        with selectors.DefaultSelector() as events:
            for name in ("pfd", "mfd"):
                src, dst = self.pair(name)
                sources[name] = src
                samples[name] = []
                buffers[name] = b""
                events.register(dst, selectors.EVENT_READ, name)
            start = due = time.monotonic()
            while time.monotonic() - start < 1.2:
                if time.monotonic() >= due:
                    stamp = now()
                    for name, src in sources.items():
                        src.sendall(line(frame(name, stamp)))
                    due = time.monotonic() + 0.1
                for key, _ in events.select(timeout=0.01):
                    name = key.data
                    chunk = key.fileobj.recv(65536)
                    self.assertTrue(chunk)
                    rows = (buffers[name] + chunk).split(b"\n")
                    buffers[name] = rows.pop()
                    for raw in rows:
                        item = json.loads(raw)
                        self.assertEqual(name == "pfd", "Pitch" in item)
                        t = item["sample_time_ms"]
                        samples[name].append((t, now() - t))
            for name, records in samples.items():
                unique = len({t for t, _ in records})
                ages = sorted(age for _, age in records)
                self.assertGreaterEqual(unique, 2)
                self.assertEqual(sorted(t for t, _ in records), [t for t, _ in records])
                print(f"synthetic {name}: acquired={unique} received={len(records)} "
                      f"repeats={len(records)-unique} age_p95_ms={ages[int((len(ages)-1)*0.95)]}",
                      flush=True)
