#!/usr/bin/env bash
# Regenerate the *current* expected outputs (testdata/traces/**/*.expected.csv)
# with the C++ core, then summarise how they differ from the frozen v0
# baseline. Run after an intentional behavior change; review the diff before
# committing. The v0 baseline itself is never touched.
#
#   tools/expected/regen_current.sh
#
# Uses core/build/dev/wf_replay (builds it if needed).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
REPLAY="$ROOT/core/build/dev/wf_replay"

if [[ ! -x "$REPLAY" ]]; then
  (cd "$ROOT/core" && cmake --preset dev >/dev/null)
fi
cmake --build "$ROOT/core/build/dev" --target wf_replay >/dev/null

while IFS= read -r trace; do
  "$REPLAY" "$trace" "${trace%.trace.csv}.expected.csv"
done < <(find "$ROOT/testdata/traces" -name '*.trace.csv' | sort)

python3 "$ROOT/tools/expected/diff_vs_v0.py"
