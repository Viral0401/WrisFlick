"""Self-tests for the generator:  python3 -m unittest discover tools/tracegen"""

import math
import unittest

import scenarios
from tracegen import G, Scenario, android_pitch_roll, f32, fmt, quat_from_pitch_roll


class OrientationMath(unittest.TestCase):
    def test_pitch_roll_round_trip_through_android_formulas(self):
        # The quaternion we write must decode, with Android's own formulas,
        # to the pose we asked for. Otherwise every aim scenario would be wrong.
        for p in range(-40, 41, 5):
            for r in range(-40, 41, 5):
                q = quat_from_pitch_roll(math.radians(p), math.radians(r))
                self.assertAlmostEqual(sum(c * c for c in q), 1.0, places=12)
                self.assertGreaterEqual(q[3], 0.0)
                pitch, roll = android_pitch_roll(q)
                self.assertAlmostEqual(pitch, math.radians(p), places=9)
                self.assertAlmostEqual(roll, math.radians(r), places=9)

    def test_neutral_is_identity(self):
        self.assertEqual(quat_from_pitch_roll(0.0, 0.0), (0.0, 0.0, 0.0, 1.0))


class Formatting(unittest.TestCase):
    def test_nine_digits_round_trip_float32(self):
        for x in (G, 0.1, -1e-7, 123.456, math.pi):
            self.assertEqual(f32(float(fmt(x))), f32(x))


class Traces(unittest.TestCase):
    def test_header_and_row_shape(self):
        for make in scenarios.ALL:
            text = make().render()
            lines = text.splitlines()
            self.assertEqual(lines[0], "# wrisflick-trace v1")
            header = next(i for i, l in enumerate(lines) if not l.startswith("#"))
            self.assertEqual(lines[header], "t_ns,kind,v0,v1,v2,v3,v4,v5")
            last = {}
            for line in lines[header + 1:]:
                cols = line.split(",")
                self.assertEqual(len(cols), 8, line)
                t, kind = int(cols[0]), cols[1]
                self.assertIn(kind, ("ROT", "ACC", "UI", "NOTE"))
                self.assertGreaterEqual(t, last.get(kind, t), f"{kind} time went backwards")
                last[kind] = t

    def test_deterministic(self):
        for make in scenarios.ALL:
            self.assertEqual(make().render(), make().render())

    def test_resting_accel_is_one_g(self):
        s = Scenario("t", "rest", acc_noise=0.0, duration_s=0.1)
        accs = [r for r in s.rows() if r[1] == "ACC"]
        for r in accs:
            mag = math.sqrt(sum(float(v) ** 2 for v in r[2:5]))
            self.assertAlmostEqual(mag, G, places=5)

    def test_committed_files_are_current(self):
        self.assertEqual(scenarios.main(["--check"]), 0)


if __name__ == "__main__":
    unittest.main()
