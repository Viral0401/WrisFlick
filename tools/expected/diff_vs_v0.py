"""Summarise how the current expected outputs differ from the frozen v0 baseline.

    python3 tools/expected/diff_vs_v0.py            # all traces
    python3 tools/expected/diff_vs_v0.py --only shake_delete

For each trace: event counts (v0 -> now) for AIM/SELECT/DELETE, the final
committed text, the SUMMARY row, and how far ORI angles moved. The output is
meant to be pasted into a 1C commit message and docs/behavior-changes.md.
Standard library only.
"""

from __future__ import annotations

import argparse
import os
import struct
import sys
from collections import Counter

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CURRENT = os.path.join(REPO, "testdata", "traces")
BASELINE = os.path.join(REPO, "testdata", "baseline-v0", "traces")
TOL = 1e-6


def f32(text: str) -> float:
    """Parse as the engine's float32: the same float written with different
    digits (Kotlin '0.0016520043', C++ '0.00165200431') compares equal."""
    return struct.unpack("<f", struct.pack("<f", float(text)))[0]


def rows(path):
    with open(path, encoding="utf-8") as f:
        return [line.rstrip("\n").split(",") for line in f if line[:1].isdigit()]


def summarise(v0, now):
    """Return a list of human-readable change lines ([] if no change)."""
    out = []
    c0 = Counter(r[1] for r in v0)
    c1 = Counter(r[1] for r in now)
    for ev in ("AIM", "SELECT", "DELETE"):
        if c0[ev] != c1[ev]:
            out.append(f"{ev}: v0 = {c0[ev]}, now = {c1[ev]}")

    def final_text(rs):
        states = [r for r in rs if r[1] == "STATE"]
        return states[-1][2] if states else ""

    if final_text(v0) != final_text(now):
        out.append(f"final text: v0 = {final_text(v0)!r}, now = {final_text(now)!r}")

    s0 = [r for r in v0 if r[1] == "SUMMARY"]
    s1 = [r for r in now if r[1] == "SUMMARY"]
    if s0 and s1 and s0[-1][2:] != s1[-1][2:]:
        fmt = lambda r: f"selects={r[2]} deletes={r[3]} commits={r[4]} session={r[5]}"
        out.append(f"SUMMARY: v0 {fmt(s0[-1])} -> now {fmt(s1[-1])}")

    # Discrete rows in order, ignoring ORI: the first one that differs.
    d0 = [r for r in v0 if r[1] != "ORI"]
    d1 = [r for r in now if r[1] != "ORI"]
    for a, b in zip(d0, d1):
        if a != b:
            out.append(f"first differing row: v0 {','.join(a)} | now {','.join(b)}")
            break
    else:
        if len(d0) != len(d1):
            out.append(f"discrete rows: v0 = {len(d0)}, now = {len(d1)}")

    o0 = [r for r in v0 if r[1] == "ORI"]
    o1 = [r for r in now if r[1] == "ORI"]
    if len(o0) != len(o1):
        out.append(f"ORI rows: v0 = {len(o0)}, now = {len(o1)}")
    else:
        worst = max((abs(f32(x) - f32(y)) for a, b in zip(o0, o1)
                     for x, y in zip(a[2:6], b[2:6])), default=0.0)
        if worst > 0:
            moved = "within" if worst <= TOL else "BEYOND"
            out.append(f"ORI angles moved by at most {worst:.3g} rad ({moved} the {TOL:g} tolerance)")
    return out


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--only", help="limit to trace names containing this text")
    args = ap.parse_args(argv)

    changed = 0
    for dirpath, _, files in sorted(os.walk(CURRENT)):
        for name in sorted(files):
            if not name.endswith(".expected.csv") or (args.only and args.only not in name):
                continue
            rel = os.path.relpath(os.path.join(dirpath, name), CURRENT)
            base = os.path.join(BASELINE, rel)
            trace = rel.replace(".expected.csv", "")
            if not os.path.exists(base):
                print(f"{trace}: no v0 baseline")
                continue
            lines = summarise(rows(base), rows(os.path.join(CURRENT, rel)))
            if lines:
                changed += 1
                print(f"{trace}:")
                for line in lines:
                    print(f"  - {line}")
    if changed == 0:
        print("no differences from v0")
    return 0


if __name__ == "__main__":
    sys.exit(main())
