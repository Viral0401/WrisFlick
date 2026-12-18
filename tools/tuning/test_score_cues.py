"""Tests:  python3 -m unittest discover -s tools/tuning"""

import os
import tempfile
import unittest

from score_cues import GRACE_NS, Window, score, windows_of

S = 1_000_000_000


class Windows(unittest.TestCase):
    def test_reads_cue_windows_from_notes(self):
        text = "\n".join([
            "# wrisflick-trace v1",
            "t_ns,kind,v0,v1,v2,v3,v4,v5",
            f"{1*S},NOTE,cue_start:clench:1,,,,,",
            f"{3*S},NOTE,cue_end:clench:1,,,,,",
            f"{5*S},NOTE,cue_start:move:1,,,,,",
            f"{9*S},NOTE,cue_end:move:1,,,,,",
            f"{10*S},NOTE,mark,,,,,",
        ]) + "\n"
        with tempfile.NamedTemporaryFile("w", suffix=".trace.csv", delete=False) as f:
            f.write(text)
        try:
            self.assertEqual(windows_of(f.name), [Window("clench", 1, 1 * S, 3 * S), Window("move", 1, 5 * S, 9 * S)])
        finally:
            os.unlink(f.name)


class Scoring(unittest.TestCase):
    W = [Window("clench", 1, 10 * S, 12 * S), Window("shake", 1, 20 * S, 22 * S),
         Window("move", 1, 30 * S, 40 * S)]

    def test_hits_count_once_per_window(self):
        s = score(self.W, [(11 * S, "SELECT"), (21 * S, "DELETE")])
        self.assertEqual((s.clench_hits, s.shake_hits, s.false_total), (1, 1, 0))

    def test_detection_just_after_the_window_still_counts(self):
        s = score(self.W, [(12 * S + GRACE_NS - 1, "SELECT")])
        self.assertEqual(s.clench_hits, 1)

    def test_extra_events_in_a_window_are_false(self):
        s = score(self.W, [(11 * S, "SELECT"), (11 * S + 300_000_000, "SELECT")])
        self.assertEqual((s.clench_hits, s.false_select), (1, 1))

    def test_wrong_event_kind_is_false_not_a_hit(self):
        s = score(self.W, [(11 * S, "DELETE"), (21 * S, "SELECT")])
        self.assertEqual((s.clench_hits, s.shake_hits), (0, 0))
        self.assertEqual((s.false_delete, s.false_select), (1, 1))
        self.assertEqual(s.false_by_place, {"clench": 1, "shake": 1})

    def test_triggers_during_movement_and_rests_are_false(self):
        s = score(self.W, [(35 * S, "SELECT"), (25 * S, "DELETE")])
        self.assertEqual(s.false_by_place, {"move": 1, "rest": 1})

    def test_events_before_the_first_cue_are_ignored(self):
        s = score(self.W, [(5 * S, "SELECT")])
        self.assertEqual(s.false_total, 0)

    def test_aim_events_are_never_false_triggers(self):
        s = score(self.W, [(35 * S, "AIM")])
        self.assertEqual(s.false_total, 0)


if __name__ == "__main__":
    unittest.main()
