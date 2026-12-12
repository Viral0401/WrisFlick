#!/usr/bin/env bash
# Build the Kotlin reference from the Android app's own logic sources, replay
# every trace under testdata/traces/, and check the results against the frozen
# v0 baseline (testdata/baseline-v0/). The baseline is never written by this
# script: it records the prototype's behavior and must not change.
#
#   tools/kotlin-reference/reference.sh              # check against baseline-v0
#   tools/kotlin-reference/reference.sh --out DIR    # also write outputs to DIR
#
# A trace with no baseline file yet (e.g. a new recording) is reported, and
# with --out its v0 output is written to DIR for review.
#
# Traces are compared with tools/expected/compare_expected.py (discrete
# outputs exactly, angles within 1e-6 rad); the decoder table byte for byte.
#
# Needs: kotlinc (brew install kotlin) and a JDK. No Android SDK required.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
HERE="$ROOT/tools/kotlin-reference"
LOGIC="$ROOT/android/app/src/main/java/io/github/viral0401/wrisflick/logic"
BASE="$ROOT/testdata/baseline-v0"
JAR="$HERE/build/reference.jar"
OUT=""
if [[ "${1:-}" == "--out" ]]; then
  OUT="${2:?--out needs a directory}"
  mkdir -p "$OUT"
elif [[ $# -gt 0 ]]; then
  echo "usage: $0 [--out DIR]" >&2
  exit 2
fi

sources=("$LOGIC"/*.kt "$HERE"/src/*.kt)

# Rebuild when the jar is missing or any source is newer.
needs_build=0
[[ -f "$JAR" ]] || needs_build=1
if [[ $needs_build -eq 0 ]]; then
  for s in "${sources[@]}"; do [[ "$s" -nt "$JAR" ]] && needs_build=1 && break; done
fi
if [[ $needs_build -eq 1 ]]; then
  echo "building reference.jar from ${#sources[@]} sources..." >&2
  mkdir -p "$HERE/build"
  rm -f "$JAR"   # so a failed compile can't leave a stale jar behind
  kotlinc "${sources[@]}" -include-runtime -nowarn -d "$JAR" 2>&1 | grep -v '^warning:' >&2 || true
  [[ -f "$JAR" ]] || { echo "build failed" >&2; exit 2; }
fi

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
failed=()
missing=()
while IFS= read -r trace; do
  rel="${trace#$ROOT/testdata/}"                       # traces/<suite>/<name>.trace.csv
  rel="${rel%.trace.csv}.expected.csv"
  out="$tmp/$(basename "$rel")"
  java -cp "$JAR" ReferenceKt "$trace" "$out"
  if [[ -n "$OUT" ]]; then mkdir -p "$OUT/$(dirname "$rel")"; cp "$out" "$OUT/$rel"; fi
  if [[ ! -f "$BASE/$rel" ]]; then
    missing+=("$rel")
  elif ! python3 "$ROOT/tools/expected/compare_expected.py" "$BASE/$rel" "$out"; then
    failed+=("$rel")
  fi
done < <(find "$ROOT/testdata/traces" -name '*.trace.csv' | sort)

java -cp "$JAR" DecoderTableKt "$tmp/candidates.csv"
if [[ -n "$OUT" ]]; then mkdir -p "$OUT/decoder"; cp "$tmp/candidates.csv" "$OUT/decoder/"; fi
cmp -s "$tmp/candidates.csv" "$BASE/decoder/candidates.csv" || failed+=("decoder/candidates.csv")

if [[ ${#missing[@]} -gt 0 ]]; then
  printf 'no v0 baseline yet (not checked): %s\n' "${missing[@]}" >&2
fi
if [[ ${#failed[@]} -gt 0 ]]; then
  printf 'Kotlin reference differs from baseline-v0: %s\n' "${failed[@]}" >&2
  exit 1
fi
echo "Kotlin reference matches baseline-v0" >&2
