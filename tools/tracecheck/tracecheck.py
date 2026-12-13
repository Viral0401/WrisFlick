"""Check that a trace's orientation and accelerometer data agree.

    python3 tools/tracecheck/tracecheck.py TRACE.trace.csv [...]

While the wrist is still, the accelerometer measures only the reaction to
gravity, which points "up". The quaternion predicts "up" in device
coordinates too: the bottom row of R (docs/trace-format.md). If the
recorder converted orientation correctly, the two directions agree within a
few degrees. If the quaternion should have been conjugated (the open
question for CoreMotion), "up" from the conjugate agrees instead.

For every still accelerometer sample (|a| within 3% of 1 g) paired with the
nearest preceding ROT sample, this reports the median angle between the
two "up" directions, for the quaternion as written and for its conjugate,
and gives a verdict. Standard library only.
"""

from __future__ import annotations

import argparse
import math
import statistics
import sys

G = 9.80665
STILL_TOLERANCE = 0.03     # |a| within 3% of 1 g counts as still
AGREE_DEG = 5.0            # median below this: the convention matches


def up_from_quaternion(qx, qy, qz, qw):
    """Bottom row of Android's rotation matrix: world up in device coordinates."""
    return (2 * (qx * qz - qy * qw), 2 * (qy * qz + qx * qw), 1 - 2 * (qx * qx + qy * qy))


def angle_deg(a, b):
    na = math.sqrt(sum(x * x for x in a))
    nb = math.sqrt(sum(x * x for x in b))
    if na == 0 or nb == 0:
        return float("nan")
    dot = sum(x * y for x, y in zip(a, b)) / (na * nb)
    return math.degrees(math.acos(max(-1.0, min(1.0, dot))))


def check(path):
    """Returns (still_samples, median_as_written_deg, median_conjugate_deg)."""
    last_q = None
    as_written, conjugate = [], []
    with open(path, encoding="utf-8") as f:
        if f.readline().strip() != "# wrisflick-trace v1":
            raise ValueError(f"{path}: not a v1 trace")
        for line in f:
            if line.startswith("#") or line.startswith("t_ns"):
                continue
            c = line.rstrip("\n").split(",")
            if c[1] == "ROT":
                last_q = tuple(float(v) for v in c[2:6])
            elif c[1] == "ACC" and last_q is not None:
                a = tuple(float(v) for v in c[2:5])
                if abs(math.sqrt(sum(x * x for x in a)) - G) > STILL_TOLERANCE * G:
                    continue
                qx, qy, qz, qw = last_q
                as_written.append(angle_deg(a, up_from_quaternion(qx, qy, qz, qw)))
                conjugate.append(angle_deg(a, up_from_quaternion(-qx, -qy, -qz, qw)))
    if not as_written:
        return 0, float("nan"), float("nan")
    return len(as_written), statistics.median(as_written), statistics.median(conjugate)


def verdict(med_written, med_conj):
    if med_written <= AGREE_DEG and med_conj <= AGREE_DEG:
        # Level poses look the same under both conventions.
        return "AMBIGUOUS: both conventions fit; record still periods while tilted"
    if med_written <= AGREE_DEG:
        return "OK: quaternion convention matches gravity"
    if med_conj <= AGREE_DEG:
        return "CONJUGATE: the recorder should write the conjugate quaternion"
    return "MISMATCH: neither convention matches gravity (check axes and signs)"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("traces", nargs="+")
    args = ap.parse_args(argv)
    worst = 0
    for path in args.traces:
        n, w, c = check(path)
        if n == 0:
            print(f"{path}: no still samples to check")
            continue
        v = verdict(w, c)
        print(f"{path}: {n} still samples; median angle as written {w:.2f} deg, "
              f"conjugate {c:.2f} deg -> {v}")
        worst = max(worst, 0 if v.startswith("OK") else 1)
    return worst


if __name__ == "__main__":
    sys.exit(main())
