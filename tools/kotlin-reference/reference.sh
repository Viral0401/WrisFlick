#!/usr/bin/env bash
# Build the Kotlin reference from the Android app's own logic sources, then
# replay every trace under testdata/traces/ and write <name>.expected.csv next to it,
# and write the decoder table testdata/decoder/candidates.csv.
#
#   tools/kotlin-reference/reference.sh           # (re)write expected files
#   tools/kotlin-reference/reference.sh --check   # fail if any expected file is stale
#
# --check compares with tools/expected/compare_expected.py: discrete outputs
# exactly, angles within a tolerance (JVMs may differ in the last float bit).
#
# Needs: kotlinc (brew install kotlin) and a JDK. No Android SDK required.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
HERE="$ROOT/tools/kotlin-reference"
LOGIC="$ROOT/android/app/src/main/java/io/github/viral0401/wrisflick/logic"
JAR="$HERE/build/reference.jar"
CHECK=0
[[ "${1:-}" == "--check" ]] && CHECK=1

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
stale=()
while IFS= read -r trace; do
  expected="${trace%.trace.csv}.expected.csv"
  out="$tmp/$(basename "$expected")"
  java -cp "$JAR" ReferenceKt "$trace" "$out"
  if [[ $CHECK -eq 1 ]]; then
    python3 "$ROOT/tools/expected/compare_expected.py" "$expected" "$out" || stale+=("${expected#$ROOT/}")
  else
    cp "$out" "$expected"
    echo "wrote ${expected#$ROOT/}" >&2
  fi
done < <(find "$ROOT/testdata/traces" -name '*.trace.csv' | sort)

# Decoder table: no floats, so it must match byte for byte.
table="$ROOT/testdata/decoder/candidates.csv"
java -cp "$JAR" DecoderTableKt "$tmp/candidates.csv"
if [[ $CHECK -eq 1 ]]; then
  cmp -s "$tmp/candidates.csv" "$table" || stale+=("${table#$ROOT/}")
else
  mkdir -p "$(dirname "$table")"
  cp "$tmp/candidates.csv" "$table"
  echo "wrote ${table#$ROOT/}" >&2
fi

if [[ ${#stale[@]} -gt 0 ]]; then
  printf 'stale or missing expected file: %s\n' "${stale[@]}" >&2
  exit 1
fi
