"""CTest driver for one replay test: run wf_replay on a trace, then compare its
output with the Kotlin reference's expected file using the shared comparator
(tools/expected/compare_expected.py), so C++ and Kotlin follow one set of rules.

    run_replay.py --replay PATH --trace X.trace.csv --expected X.expected.csv [--mode full|text]

full: C++ computes every row (gesture + text engines).
text: gesture rows are taken from the Kotlin file; only the text engine is tested.
"""

import argparse
import os
import subprocess
import sys
import tempfile

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "expected"))
from compare_expected import BadInput, DEFAULT_TOL_RAD, compare  # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--replay", required=True)
    ap.add_argument("--trace", required=True)
    ap.add_argument("--expected", required=True)
    ap.add_argument("--mode", choices=("full", "text"), default="full")
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as tmp:
        actual = os.path.join(tmp, "actual.csv")
        cmd = [args.replay, args.trace, actual]
        if args.mode == "text":
            cmd += ["--gestures-from", args.expected]
        proc = subprocess.run(cmd, capture_output=True, text=True)
        if proc.returncode != 0:
            print(f"wf_replay failed ({proc.returncode}):\n{proc.stderr}", file=sys.stderr)
            return 1
        try:
            problems = compare(args.expected, actual, DEFAULT_TOL_RAD)
        except BadInput as err:
            print(f"bad file: {err}", file=sys.stderr)
            return 1
        for p in problems:
            print(p, file=sys.stderr)
        if not problems:
            print(f"OK ({args.mode}): {os.path.basename(args.trace)} matches the Kotlin reference")
        return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
