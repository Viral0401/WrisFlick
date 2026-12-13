"""Hand-written synthetic scenarios and the CLI that writes them.

    python3 tools/tracegen/scenarios.py            # (re)write testdata/traces/synthetic/
    python3 tools/tracegen/scenarios.py --check    # fail if committed files are stale

Thresholds these scenarios aim around (today's Kotlin FlickClassifier):
  aim threshold 0.12 rad = 6.9 deg, dead zone 0.06 rad = 3.4 deg
  UP = wrist extension (negative pitch), RIGHT = positive roll
  clench: |a| opens window > 10, fires if peak >= 14, closes < 9 or after 150 ms
  shake: sum of (|a| - 16) over samples > 18

NOTE rows say what we *intend* each gesture to do. They are not assertions:
the expected outputs come from running the real Kotlin code (step 1.2), so
known bugs, such as a shake also triggering a select, show up as they really behave.
"""

from __future__ import annotations

import argparse
import pathlib
import sys

from tracegen import Scenario

UP, DOWN = -10.0, 10.0      # pitch, degrees
RIGHT, LEFT = 10.0, -10.0   # roll, degrees


def idle_neutral():
    s = Scenario("idle_neutral", "Calibrate then hold still for 10 s; nothing should fire",
                 seed=101, duration_s=10.0)
    s.ui(0.5, "CALIBRATE").note(0.6, "expect no events")
    return s


def aim_four_directions():
    s = Scenario("aim_four_directions", "Tilt up then right then down then left with returns to neutral",
                 seed=102, duration_s=7.0)
    s.ui(0.5, "CALIBRATE")
    s.hold(1.0).pose(1.2, pitch_deg=UP).note(1.2, "expect AIM UP").hold(2.0).pose(2.2)
    s.hold(2.5).pose(2.7, roll_deg=RIGHT).note(2.7, "expect AIM RIGHT").hold(3.5).pose(3.7)
    s.hold(4.0).pose(4.2, pitch_deg=DOWN).note(4.2, "expect AIM DOWN").hold(5.0).pose(5.2)
    s.hold(5.5).pose(5.7, roll_deg=LEFT).note(5.7, "expect AIM LEFT").hold(6.5).pose(6.7)
    return s


def aim_threshold_edges():
    s = Scenario("aim_threshold_edges", "Tilts just inside and just past the dead zone and aim threshold",
                 seed=103, duration_s=9.0)
    s.ui(0.5, "CALIBRATE")
    s.hold(1.0).pose(1.3, pitch_deg=-6.0).note(1.3, "between dead zone and threshold: no event")
    s.hold(2.0).pose(2.3)
    s.hold(2.8).pose(3.1, pitch_deg=-7.5).note(3.1, "just past threshold: expect AIM UP")
    s.hold(3.8).pose(4.1)
    s.hold(4.6).pose(4.9, roll_deg=3.0).note(4.9, "inside dead zone: no event")
    s.hold(5.4).pose(5.7, roll_deg=6.0).note(5.7, "hysteresis band: stays UP")
    s.hold(6.4).pose(6.7, roll_deg=7.5).note(6.7, "just past threshold: expect AIM RIGHT")
    s.hold(7.6).pose(7.9)
    return s


def aim_axis_dominance():
    s = Scenario("aim_axis_dominance", "Diagonal tilts where the larger axis should win",
                 seed=104, duration_s=5.0)
    s.ui(0.5, "CALIBRATE")
    s.hold(1.0).pose(1.3, pitch_deg=-9.0, roll_deg=8.0).note(1.3, "pitch larger: expect AIM UP")
    s.hold(2.2).pose(2.5, pitch_deg=-8.0, roll_deg=9.0).note(2.5, "roll larger: expect AIM RIGHT")
    s.hold(3.4).pose(3.7)
    return s


def clench_single_and_weak():
    s = Scenario("clench_single_and_weak", "One strong clench aimed right then one too weak to count",
                 seed=105, duration_s=4.0)
    s.ui(0.5, "CALIBRATE")
    s.hold(0.8).pose(1.0, roll_deg=RIGHT).hold(4.0)
    s.clench(1.5).note(1.5, "strong clench: expect SELECT")
    s.clench(2.5, peak=3.0).note(2.5, "weak bump (peak about 12.8): no event")
    return s


def clench_cooldown():
    s = Scenario("clench_cooldown", "Three clenches; the second falls inside the 300 ms cooldown",
                 seed=106, duration_s=3.5)
    s.ui(0.5, "CALIBRATE")
    s.clench(1.0).note(1.0, "expect SELECT")
    s.clench(1.25).note(1.25, "inside cooldown: no event")
    s.clench(1.9).note(1.9, "after cooldown: expect SELECT")
    return s


def clench_cooldown_aimed():
    """clench_cooldown with an aim first (since fix #7 a clench needs an aim)."""
    s = Scenario("clench_cooldown_aimed", "Aim right then three clenches with the second inside the cooldown",
                 seed=112, duration_s=3.5)
    s.ui(0.5, "CALIBRATE")
    s.hold(0.6).pose(0.8, roll_deg=RIGHT).hold(3.5).note(0.8, "expect AIM RIGHT")
    s.clench(1.0).note(1.0, "expect SELECT")
    s.clench(1.25).note(1.25, "inside cooldown: no event")
    s.clench(1.9).note(1.9, "after cooldown: expect SELECT")
    return s


def shake_delete():
    s = Scenario("shake_delete", "Select one key then shake to delete",
                 seed=107, duration_s=4.0)
    s.ui(0.5, "CALIBRATE")
    s.hold(0.8).pose(1.0, roll_deg=RIGHT).hold(4.0)
    s.clench(1.3).note(1.3, "expect SELECT")
    s.shake(2.0).note(2.0, "expect DELETE (may also SELECT: known bug)")
    return s


def type_hello_in():
    """'hello' = RIGHT UP RIGHT RIGHT DOWN; 'in' shares code BC with 'go' so needs one crown step."""
    s = Scenario("type_hello_in", "Type hello then in (crown to 2nd candidate) and finish",
                 seed=108, duration_s=10.0)
    s.ui(0.5, "CALIBRATE")
    s.hold(1.0).pose(1.2, roll_deg=RIGHT).clench(1.5).note(1.5, "h")
    s.hold(1.9).pose(2.1, pitch_deg=UP).clench(2.4).note(2.4, "e")
    s.hold(2.7).pose(2.9, roll_deg=RIGHT).clench(3.2).note(3.2, "l")
    s.clench(3.7).note(3.7, "l")
    s.hold(4.0).pose(4.2, pitch_deg=DOWN).clench(4.5).note(4.5, "o")
    s.ui(5.0, "TAP").note(5.0, "commit hello")
    s.hold(5.4).pose(5.6, roll_deg=RIGHT).clench(5.9).note(5.9, "i or g")
    s.hold(6.2).pose(6.4, pitch_deg=DOWN).clench(6.7).note(6.7, "n or o")
    s.ui(7.1, "CROWN", "+1").note(7.1, "go -> in")
    s.ui(7.5, "TAP").note(7.5, "commit in")
    s.ui(8.5, "LONG_PRESS")
    return s


def shake_mid_word():
    """A short shake (one DELETE even in v0) while a word is in progress."""
    s = Scenario("shake_mid_word", "Commit hello then start another word and shake once",
                 seed=109, duration_s=9.0)
    s.ui(0.5, "CALIBRATE")
    s.hold(1.0).pose(1.2, roll_deg=RIGHT).clench(1.5).note(1.5, "h")
    s.hold(1.9).pose(2.1, pitch_deg=UP).clench(2.4).note(2.4, "e")
    s.hold(2.7).pose(2.9, roll_deg=RIGHT).clench(3.2).note(3.2, "l")
    s.clench(3.7).note(3.7, "l")
    s.hold(4.0).pose(4.2, pitch_deg=DOWN).clench(4.5).note(4.5, "o")
    s.ui(5.0, "TAP").note(5.0, "commit hello")
    s.hold(5.4).pose(5.6, roll_deg=RIGHT).clench(5.9).note(5.9, "g")
    s.hold(6.2).pose(6.4, pitch_deg=DOWN).clench(6.7).note(6.7, "o: word in progress")
    s.hold(7.0).pose(7.2)
    s.shake(7.5, dur=0.2, amp=20.0).note(7.5, "one DELETE: should clear only the word in progress")
    return s


def aim_display_rotated():
    """Same tilts as aim_four_directions, but the UI is drawn rotated 180 degrees."""
    s = Scenario("aim_display_rotated", "Four device tilts with the UI rotated 180 degrees",
                 seed=110, duration_s=7.0, display_rotation=180)
    s.ui(0.5, "CALIBRATE")
    s.hold(1.0).pose(1.2, pitch_deg=UP).note(1.2, "device up = screen DOWN").hold(2.0).pose(2.2)
    s.hold(2.5).pose(2.7, roll_deg=RIGHT).note(2.7, "device right = screen LEFT").hold(3.5).pose(3.7)
    s.hold(4.0).pose(4.2, pitch_deg=DOWN).note(4.2, "device down = screen UP").hold(5.0).pose(5.2)
    s.hold(5.5).pose(5.7, roll_deg=LEFT).note(5.7, "device left = screen RIGHT").hold(6.5).pose(6.7)
    return s


def gestures_before_calibration():
    """A clench on the calibration screen, then calibrate and type "hi"."""
    s = Scenario("gestures_before_calibration", "Clench before calibrating then type hi and commit",
                 seed=111, duration_s=4.5)
    s.clench(0.3).note(0.3, "clench on the calibration screen: should not type")
    s.ui(1.0, "CALIBRATE")
    s.hold(1.3).pose(1.5, roll_deg=RIGHT).clench(1.8).note(1.8, "h")
    s.clench(2.3).note(2.3, "i")
    s.ui(2.8, "TAP").note(2.8, "commit hi")
    s.ui(3.5, "LONG_PRESS")
    return s


ALL = [idle_neutral, aim_four_directions, aim_threshold_edges, aim_axis_dominance,
       clench_single_and_weak, clench_cooldown, shake_delete, type_hello_in,
       shake_mid_word, aim_display_rotated, gestures_before_calibration,
       clench_cooldown_aimed]

REPO = pathlib.Path(__file__).resolve().parents[2]
DEFAULT_OUT = REPO / "testdata" / "traces" / "synthetic"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", type=pathlib.Path, default=DEFAULT_OUT)
    ap.add_argument("--check", action="store_true",
                    help="verify committed files match the generator, write nothing")
    args = ap.parse_args(argv)

    stale = []
    for make in ALL:
        sc = make()
        path = args.out / f"{sc.name}.trace.csv"
        text = sc.render()
        if args.check:
            if not path.exists() or path.read_text() != text:
                stale.append(path.name)
        else:
            args.out.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
            rows = sum(1 for line in text.splitlines() if line[:1].isdigit())
            print(f"wrote {path.relative_to(REPO)} ({rows} rows)")
    if stale:
        print("stale or missing (re-run without --check):", ", ".join(stale), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
