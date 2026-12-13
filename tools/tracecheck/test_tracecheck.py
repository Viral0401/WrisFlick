"""Tests:  python3 -m unittest discover -s tools/tracecheck"""

import math
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tracegen"))
from tracegen import Scenario  # noqa: E402

from tracecheck import check, verdict  # noqa: E402


def tilted_still_trace():
    """Still periods at four 20-degree tilts (no clenches, no shakes)."""
    s = Scenario("t", "tilted holds", seed=7, duration_s=6.0)
    for i, (p, r) in enumerate([(-20, 0), (0, 20), (20, 0), (0, -20)]):
        s.pose(0.5 + 1.4 * i, pitch_deg=p, roll_deg=r).hold(1.5 + 1.4 * i)
    return s.render()


def conjugated(text):
    out = []
    for line in text.splitlines():
        c = line.split(",")
        if len(c) == 8 and c[1] == "ROT":
            c[2:5] = [str(-float(v)) for v in c[2:5]]
        out.append(",".join(c))
    return "\n".join(out) + "\n"


class TraceCheck(unittest.TestCase):
    def run_check(self, text):
        with tempfile.NamedTemporaryFile("w", suffix=".trace.csv", delete=False) as f:
            f.write(text)
        try:
            return check(f.name)
        finally:
            os.unlink(f.name)

    def test_consistent_trace_is_ok(self):
        n, w, c = self.run_check(tilted_still_trace())
        self.assertGreater(n, 100)
        self.assertLess(w, 1.0)
        self.assertTrue(verdict(w, c).startswith("OK"))

    def test_conjugated_quaternion_is_detected(self):
        n, w, c = self.run_check(conjugated(tilted_still_trace()))
        self.assertLess(c, 1.0)
        self.assertTrue(verdict(w, c).startswith("CONJUGATE"))

    def test_level_only_trace_is_ambiguous(self):
        s = Scenario("t", "level", seed=8, duration_s=3.0)
        n, w, c = self.run_check(s.render())
        self.assertTrue(verdict(w, c).startswith("AMBIGUOUS"))

    def test_moving_samples_are_skipped(self):
        s = Scenario("t", "shake only", seed=9, duration_s=1.0, acc_noise=0.0)
        s.shake(0.0, dur=1.0, amp=30.0)
        n, _, _ = self.run_check(s.render())
        self.assertLess(n, 15)  # only the few samples near zero crossings


if __name__ == "__main__":
    unittest.main()
