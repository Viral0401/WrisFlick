"""Score the gesture detector against the labeled windows of guided traces.

    python3 tools/tuning/score_cues.py TRACE [TRACE...] [--preset P] [--set name=value ...]
    python3 tools/tuning/score_cues.py TRACE... --sweep clench_peak=11,12,13 --sweep clench_max_tilt=0.04,0.06

A guided trace brackets every cued gesture with NOTE rows
cue_start:<kind>:<n> / cue_end:<kind>:<n> (docs/trace-format.md). This
runs core/build/dev/wf_detect (the gesture engine alone, no session rules)
and counts, per trace:
  - clench windows with at least one SELECT (hit) or none (miss)
  - shake windows with at least one DELETE (hit) or none (miss)
  - false triggers: SELECT or DELETE anywhere it wasn't asked for
    (move/still/tilt windows, rests, and the other gesture's windows)

A detection may land shortly after its window closes (a clench fires when
the jolt settles), so each window counts events up to GRACE_NS after its end.

Standard library only. Exit status 0.
"""

from __future__ import annotations

import argparse
import itertools
import os
import subprocess
import sys
from dataclasses import dataclass, field

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DETECT = os.path.join(REPO, "core", "build", "dev", "wf_detect")
GRACE_NS = 500_000_000


@dataclass
class Window:
    kind: str
    n: int
    start: int
    end: int


@dataclass
class Score:
    clench_hits: int = 0
    clench_total: int = 0
    shake_hits: int = 0
    shake_total: int = 0
    false_select: int = 0
    false_delete: int = 0
    false_by_place: dict = field(default_factory=dict)

    def add(self, other: "Score"):
        for k in ("clench_hits", "clench_total", "shake_hits", "shake_total", "false_select", "false_delete"):
            setattr(self, k, getattr(self, k) + getattr(other, k))
        for k, v in other.false_by_place.items():
            self.false_by_place[k] = self.false_by_place.get(k, 0) + v

    @property
    def false_total(self) -> int:
        return self.false_select + self.false_delete

    def objective(self, false_weight: float = 1.0) -> float:
        """Higher is better: hits minus weighted false triggers."""
        return self.clench_hits + self.shake_hits - false_weight * self.false_total

    def line(self) -> str:
        places = ", ".join(f"{k} {v}" for k, v in sorted(self.false_by_place.items())) or "none"
        return (f"clench {self.clench_hits}/{self.clench_total}  shake {self.shake_hits}/{self.shake_total}  "
                f"false SELECT {self.false_select}  false DELETE {self.false_delete}  (where: {places})")


def windows_of(trace_path: str) -> list[Window]:
    starts, out = {}, []
    with open(trace_path, encoding="utf-8") as f:
        for line in f:
            if not line[:1].isdigit():
                continue
            c = line.rstrip("\n").split(",")
            if c[1] != "NOTE":
                continue
            if c[2].startswith("cue_start:"):
                starts[c[2][len("cue_start:"):]] = int(c[0])
            elif c[2].startswith("cue_end:"):
                key = c[2][len("cue_end:"):]
                kind, n = key.split(":")
                if key in starts:
                    out.append(Window(kind, int(n), starts.pop(key), int(c[0])))
    return out


def score(windows: list[Window], events: list[tuple[int, str]]) -> Score:
    """events: (t_ns, 'SELECT'|'DELETE'|'AIM')."""
    s = Score()
    used = set()
    first = min((w.start for w in windows), default=None)
    for w in windows:
        inside = [i for i, (t, _) in enumerate(events) if w.start <= t < w.end + GRACE_NS]
        if w.kind == "clench":
            s.clench_total += 1
            hits = [i for i in inside if events[i][1] == "SELECT"]
            if hits:
                s.clench_hits += 1
                used.add(hits[0])  # extra SELECTs in the same window count as false
        elif w.kind == "shake":
            s.shake_total += 1
            hits = [i for i in inside if events[i][1] == "DELETE"]
            if hits:
                s.shake_hits += 1
                used.add(hits[0])
    for i, (t, e) in enumerate(events):
        if e not in ("SELECT", "DELETE") or i in used:
            continue
        if first is not None and t < first:
            continue  # before the session's first cue (calibrating): not scored
        place = next((w.kind for w in windows if w.start <= t < w.end + GRACE_NS), "rest")
        s.false_by_place[place] = s.false_by_place.get(place, 0) + 1
        if e == "SELECT":
            s.false_select += 1
        else:
            s.false_delete += 1
    return s


def detect(trace_path: str, preset: str | None, sets: list[str]) -> list[tuple[int, str]]:
    cmd = [DETECT, trace_path]
    if preset:
        cmd += ["--preset", preset]
    for a in sets:
        cmd += ["--set", a]
    out = subprocess.run(cmd, capture_output=True, text=True, check=True).stdout
    return [(int(t), e) for t, e, _ in (line.split(",") for line in out.splitlines() if line)]


def evaluate(traces, preset, sets) -> Score:
    total = Score()
    for path in traces:
        total.add(score(windows_of(path), detect(path, preset, sets)))
    return total


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("traces", nargs="+")
    ap.add_argument("--preset")
    ap.add_argument("--set", action="append", default=[], metavar="name=value")
    ap.add_argument("--sweep", action="append", default=[], metavar="name=v1,v2,...")
    ap.add_argument("--false-weight", type=float, default=1.0,
                    help="cost of one false trigger relative to one missed gesture")
    ap.add_argument("--top", type=int, default=10)
    args = ap.parse_args(argv)

    if not os.path.exists(DETECT):
        print(f"build wf_detect first: {DETECT}", file=sys.stderr)
        return 2

    if not args.sweep:
        print(evaluate(args.traces, args.preset, args.set).line())
        return 0

    names, values = [], []
    for item in args.sweep:
        name, vals = item.split("=", 1)
        names.append(name)
        values.append(vals.split(","))
    results = []
    for combo in itertools.product(*values):
        sets = args.set + [f"{n}={v}" for n, v in zip(names, combo)]
        s = evaluate(args.traces, args.preset, sets)
        results.append((s.objective(args.false_weight), combo, s))
    results.sort(key=lambda r: (-r[0], r[1]))
    print(f"{len(results)} settings tried; best first (objective = hits - {args.false_weight:g} x false):")
    for obj, combo, s in results[: args.top]:
        settings = " ".join(f"{n}={v}" for n, v in zip(names, combo))
        print(f"  {obj:6.1f}  {settings:45}  {s.line()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
