"""Compare two expected-output files (docs/trace-format.md, "Comparing outputs").

    python3 tools/expected/compare_expected.py EXPECTED ACTUAL [--tol 1e-6]

Discrete outputs (AIM, SELECT, DELETE, STATE, SUMMARY) must match exactly.
Continuous outputs (ORI angles) must match within an absolute tolerance,
because JVM, C++ and Swift math (asin/atan2, float rounding, fused
multiply-add) may differ in the last few bits.

Exit status: 0 = match, 1 = mismatch, 2 = bad input.
Standard library only.
"""

from __future__ import annotations

import argparse
import math
import sys
from dataclasses import dataclass

VERSION_LINE = "# wrisflick-expected v1"
COLUMNS = "t_ns,event,a0,a1,a2,a3"
DEFAULT_TOL_RAD = 1e-6
CONTINUOUS = {"ORI"}          # events whose a0..a3 are floats
MAX_REPORTS = 10


class BadInput(Exception):
    pass


@dataclass
class Row:
    line_no: int
    fields: list[str]

    @property
    def t_ns(self) -> str:
        return self.fields[0]

    @property
    def event(self) -> str:
        return self.fields[1]

    def text(self) -> str:
        return ",".join(self.fields)


def read_rows(path: str) -> list[Row]:
    with open(path, encoding="utf-8") as f:
        lines = f.read().splitlines()
    if not lines or lines[0] != VERSION_LINE:
        raise BadInput(f"{path}: first line must be '{VERSION_LINE}'")
    rows, header_seen = [], False
    for i, line in enumerate(lines[1:], start=2):
        if line.startswith("#"):
            continue                      # metadata (producer etc.) may differ
        if not header_seen:
            if line != COLUMNS:
                raise BadInput(f"{path}:{i}: column header must be '{COLUMNS}'")
            header_seen = True
            continue
        fields = line.split(",")
        if len(fields) != 6:
            raise BadInput(f"{path}:{i}: expected 6 fields, got {len(fields)}")
        rows.append(Row(i, fields))
    if not header_seen:
        raise BadInput(f"{path}: missing column header")
    return rows


def _floats(row: Row, path: str) -> list[float]:
    try:
        vals = [float(v) for v in row.fields[2:6]]
    except ValueError:
        raise BadInput(f"{path}:{row.line_no}: {row.event} needs 4 numbers") from None
    if not all(math.isfinite(v) for v in vals):
        raise BadInput(f"{path}:{row.line_no}: non-finite value")
    return vals


def compare(exp_path: str, act_path: str, tol: float) -> list[str]:
    """Return a list of human-readable problems; empty means the files match."""
    exp, act = read_rows(exp_path), read_rows(act_path)
    problems: list[str] = []
    worst = 0.0
    last_ori: tuple[Row | None, Row | None] = (None, None)

    for e, a in zip(exp, act):
        if e.t_ns != a.t_ns or e.event != a.event:
            problems.append(_discrete(e, a, last_ori,
                                      "different event or time (outputs out of step)"))
            return problems               # later rows are misaligned anyway
        if e.event in CONTINUOUS:
            ev, av = _floats(e, exp_path), _floats(a, act_path)
            diff = max(abs(x - y) for x, y in zip(ev, av))
            worst = max(worst, diff)
            if diff > tol and len(problems) < MAX_REPORTS:
                problems.append(f"expected line {e.line_no}, actual line {a.line_no}: "
                                f"{e.event} differs by {diff:.3g} > {tol:g}\n"
                                f"  expected: {e.text()}\n  actual:   {a.text()}")
            last_ori = (e, a)
        elif e.fields[2:] != a.fields[2:]:
            problems.append(_discrete(e, a, last_ori, "discrete values differ"))
            return problems

    if len(exp) != len(act):
        problems.append(f"row count differs: expected {len(exp)}, actual {len(act)}")
    return problems


def _discrete(e: Row, a: Row, last_ori, why: str) -> str:
    msg = (f"expected line {e.line_no}, actual line {a.line_no}: {why}\n"
           f"  expected: {e.text()}\n  actual:   {a.text()}")
    if last_ori[0] is not None:
        # Helps spot a "boundary tie": an angle within tolerance of a threshold.
        msg += (f"\n  last ORI before it:\n    expected: {last_ori[0].text()}"
                f"\n    actual:   {last_ori[1].text()}")
    return msg


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("expected")
    ap.add_argument("actual")
    ap.add_argument("--tol", type=float, default=DEFAULT_TOL_RAD,
                    help=f"absolute tolerance for ORI values, radians (default {DEFAULT_TOL_RAD:g})")
    args = ap.parse_args(argv)
    try:
        problems = compare(args.expected, args.actual, args.tol)
    except (BadInput, OSError) as err:
        print(f"compare_expected: {err}", file=sys.stderr)
        return 2
    for p in problems:
        print(p, file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
