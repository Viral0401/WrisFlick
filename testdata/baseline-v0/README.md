# v0 baseline (frozen; never regenerate)

These are the outputs of the **original Wear OS prototype's logic**, produced
by the Kotlin reference (`tools/kotlin-reference`) from the app's own source
before any bug was fixed. They record "v0 behavior" exactly, bugs included.

- `traces/<suite>/<name>.expected.csv`: v0 outputs for each trace in
  `testdata/traces/<suite>/`
- `decoder/candidates.csv`: v0 decoder answers for all 21,844 codes
- `SHA256SUMS`: checksums; CI fails if any file here changes

**Adding a trace:** a new trace gets its v0 file when it is added, written by
the Kotlin reference (`reference.sh --out DIR`), whose logic is still the
prototype's, and its checksum is appended to `SHA256SUMS`. Once added, a
baseline file never changes.

What they're for:
1. **Kotlin reference check:** `tools/kotlin-reference/reference.sh` must still reproduce
   these files. The Kotlin code is not fixed in 1C, so it stays v0 until the
   Android phase replaces it with the core.
2. **Behavior-change log:** every intentional fix states which rows changed
   versus these files (`docs/behavior-changes.md`).

The *current* expected outputs live next to the traces
(`testdata/traces/<suite>/<name>.expected.csv`). Until the first 1C fix they
are identical to v0; after it, they record the fixed C++ core's behavior.
