# Behavior changes from v0

**v0** is the original Wear OS prototype's behavior, frozen in
[`testdata/baseline-v0`](../testdata/baseline-v0/README.md). Every intentional
change made to the C++ core is listed here, newest last. Each entry names
the commit, which trace rows changed versus v0, and why.

Regenerate the current outputs and the change summary with:

```bash
tools/expected/regen_current.sh
```

| # | Change | Traces affected (v0 → now) |
|---|---|---|
| 1 | **A shake is not a clench.** A clench window whose peak passes the shake threshold (16 m/s²) no longer fires SELECT. No new threshold. | `shake_delete`: SELECT 3 → 1 (stray SELECTs at 2.183 s and 2.643 s removed; the real clench at 1.403 s kept); summary selects 3 → 1. Also `shake_mid_word` (added with fix #2): SELECT 8 → 7, the stray SELECT at 7.683 s removed |
| 2 | **Delete clears only the word in progress.** If a word is in progress, a shake clears it (code, candidates, selection) and leaves committed text alone; otherwise it deletes the last committed word. A per-letter backspace comes later. | `shake_mid_word`: final text `''` → `'hello'` (the DELETE at 7.663 s no longer removes the committed word) |
