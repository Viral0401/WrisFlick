"""Tests for the expected-file comparator:  python3 -m unittest discover tools/expected"""

import os
import tempfile
import unittest

from compare_expected import BadInput, compare

HEAD = "# wrisflick-expected v1\n# producer=PRODUCER\nt_ns,event,a0,a1,a2,a3\n"
BASE = [
    "0,ORI,0.0016520043,0.0022196984,0.0016520043,0.0022196984",
    "1170000000,AIM,UP,0,,",
    "1170000000,ORI,-0.1525416,0.0016770309,-0.12228083,-7.172611E-4",
    "1603000000,SELECT,,,,",
    "1603000000,STATE,hello,B,G,0",
    "5000000000,SUMMARY,1,0,0,1603-",
]


class CompareExpected(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.exp = self._write("exp.csv", BASE, producer="kotlin-reference")

    def tearDown(self):
        self.dir.cleanup()

    def _write(self, name, rows, producer="cpp-core"):
        path = os.path.join(self.dir.name, name)
        with open(path, "w") as f:
            f.write(HEAD.replace("PRODUCER", producer) + "\n".join(rows) + "\n")
        return path

    def _with(self, i, row):
        rows = list(BASE)
        rows[i] = row
        return self._write("act.csv", rows)

    def test_identical_rows_match_even_with_different_producer(self):
        self.assertEqual(compare(self.exp, self._write("act.csv", BASE), 1e-6), [])

    def test_float_text_form_does_not_matter(self):
        # -7.172611E-4 (Kotlin) and -0.0007172611 (e.g. C++ %.9g) are the same number.
        act = self._with(2, "1170000000,ORI,-0.1525416,0.0016770309,-0.12228083,-0.0007172611")
        self.assertEqual(compare(self.exp, act, 1e-6), [])

    def test_last_bit_differences_are_within_tolerance(self):
        act = self._with(2, "1170000000,ORI,-0.15254161,0.0016770309,-0.12228084,-7.172611E-4")
        self.assertEqual(compare(self.exp, act, 1e-6), [])

    def test_real_angle_error_fails(self):
        act = self._with(2, "1170000000,ORI,-0.1525516,0.0016770309,-0.12228083,-7.172611E-4")
        problems = compare(self.exp, act, 1e-6)
        self.assertEqual(len(problems), 1)
        self.assertIn("ORI differs by 1e-05", problems[0])

    def test_discrete_values_must_match_exactly(self):
        act = self._with(4, "1603000000,STATE,hullo,B,G,0")
        problems = compare(self.exp, act, 1e-6)
        self.assertEqual(len(problems), 1)
        self.assertIn("discrete values differ", problems[0])
        self.assertIn("last ORI before it", problems[0])

    def test_extra_or_missing_event_fails(self):
        act = self._write("act.csv", BASE[:1] + BASE[2:])     # AIM missing
        problems = compare(self.exp, act, 1e-6)
        self.assertIn("out of step", problems[0])

    def test_event_time_must_match_exactly(self):
        act = self._with(3, "1603000001,SELECT,,,,")
        self.assertIn("out of step", compare(self.exp, act, 1e-6)[0])

    def test_row_count_difference_fails(self):
        act = self._write("act.csv", BASE[:-1])
        self.assertIn("row count differs", compare(self.exp, act, 1e-6)[0])

    def test_wrong_version_is_rejected(self):
        bad = os.path.join(self.dir.name, "bad.csv")
        with open(bad, "w") as f:
            f.write("# wrisflick-expected v2\nt_ns,event,a0,a1,a2,a3\n")
        with self.assertRaises(BadInput):
            compare(self.exp, bad, 1e-6)

    def test_non_finite_angle_is_rejected(self):
        act = self._with(0, "0,ORI,nan,0.0022196984,0.0016520043,0.0022196984")
        with self.assertRaises(BadInput):
            compare(self.exp, act, 1e-6)


if __name__ == "__main__":
    unittest.main()
