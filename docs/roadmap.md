# Roadmap

Order: **Apple Watch first, Android last.** The Galaxy Watch is borrowed at the
end, so every step before the Android phase must be testable on a Mac.

## Phase 1: shared C++ core (Mac-only)

| Step | Status |
|---|---|
| 1.0 Restructure into `android/`, rename package | done |
| 1.1 Trace format v1 + synthetic trace generator | done |
| 1.2 Pure Kotlin logic + Kotlin reference replayer | done |
| 1.3 `core/` skeleton, C API, GoogleTest, CI | done |
| 1.4 Port decoder + typing state; text replay | done: 21,844/21,844 decoder codes, 8/8 traces |
| 1.5 Port gesture engine; full replay | done: 8/8 traces, 20,432/20,432 angles bit-identical |
| 1C Bug fixes in the core (below) | done: all 9, see [behavior-changes.md](behavior-changes.md) |

## 1C: core bug fixes (test-first): done

Fixed in the ranked order below (by impact on the Apple Watch experience).
Every change and the trace rows it moved are in
[behavior-changes.md](behavior-changes.md). Thresholds were not retuned;
new knobs (`shake_quiet_ns`, reference intervals, gap clamp,
`display_rotation`) live in `wf_gesture_config` with documented defaults.

Rules:
- The Kotlin reference outputs are frozen as the **v0 baseline**
  (`testdata/baseline-v0/`) and never regenerated.
- Each fix is one commit containing its own test, the regenerated
  current expected files, and a line in `docs/behavior-changes.md`
  explaining how it differs from v0.

| Rank | Bug (v0 behavior) | Fix |
|---|---|---|
| 1 | A shake also counted as a clench (stray SELECTs) | a peak above the shake threshold is not a clench |
| 2 | Shake deleted the previous word *and* the word in progress | clears only the word in progress |
| 3 | No shake cooldown: one shake deleted several words | one shake = one delete (`shake_quiet_ns`, 300 ms) |
| 4 | Filters tuned per sample (rate-dependent) | time-based, irregular intervals, gap clamp |
| 5 | Directions not tied to how the screen is drawn | `display_rotation` (0/180); wrist side alone never swapped directions (correction) |
| 6 | Gestures on the calibration screen typed and started the WPM clock | `wf_session` ignores SELECT/DELETE until calibration |
| 7 | A clench before any aim typed the UP group | highlight starts as NONE; calibration clears the aim |
| 8 | WPM end moved to the long press | ends at the last commit |
| 9 | Misleading threshold comments | corrected (comments only) |

## Phase 2: watchOS (primary platform)

1. **Done (2.1):** minimal **trace recorder** app for Apple Watch, with an
   iPhone companion that receives traces over WatchConnectivity
   (`apple/`, see its README). It converts CoreMotion data to
   trace format v1: acceleration `−(gravity + userAcceleration) × 9.80665`,
   time in ns, and the quaternion convention verified against gravity
   (open question: does it need conjugating?). Also record the watch's
   wrist and crown settings, and confirm which combinations rotate the UI
   (`display_rotation`).
2. Record your traces; add them under `testdata/traces/watchos/`; the Kotlin
   reference and the C++ replay must both handle them.
3. SwiftUI app on the core via the C API (SwiftPM C target), Digital
   Crown for candidates, haptics.
   - The ring must draw **UP at the top**: add a UI test, because the Android ring
     has this bug.
4. XCTest (including replay of the shared traces) and an Xcode build in CI.
5. **2.2 in progress:** tune per platform with real traces.
   - Done: guided (cued) recording mode with labeled gesture windows;
     `wf_detect` + `tools/tuning/score_cues.py`; clench tilt gate;
     `wf_gesture_config_watchos()` (clench 1/10 → 8/10 on one session,
     shake 6/6, false triggers 6 → 2).
   - Next: validate the preset on a new guided recording it hasn't seen;
     then retune with all sessions together if needed.
   - Later: `shake_quiet_ns`, `max_sample_gap_ns`, per-direction comfort.

## Phase 3: better prediction + user study

- Frequency-ranked lexicon, trie with prefix completion, bigram model.
- Offline evaluation in Python: top-1/top-3 accuracy on a phrase set.
- **Dictionary coverage rule:** every word in the phrase set used for the
  user study must be in the lexicon, or the lexicon is grown first. A test
  fails if any phrase word is missing. Today's lexicon has only 70 words.
- Measurements: sensor-to-screen latency, WPM, accuracy; accessibility
  (VoiceOver); demo video; README with architecture diagram.

## Android phase (last; needs the borrowed Galaxy Watch)

- JNI bridge: the app calls the C++ core instead of the Kotlin logic;
  replay test through JNI on the emulator.
- Record Galaxy Watch traces (with platform pitch/roll for the angle check),
  shadow-run Kotlin vs C++ on live data, then cut over.
- Android-only bugs:
  - **Ring drawn upside down:** `ArcKeyboard` uses `y = cy + r·sin(...)`, but
    screen y points down (UP group drawn at the bottom; left/right correct).
  - **Crown/bezel doesn't change the candidate:** rotary events never reach
    the typing screen, which requests focus without being focusable.
  - `rotv!!` crashes on watches without a rotation-vector sensor.
  - Manifest requires a gyroscope the app doesn't read; deprecated Wear
    Compose APIs.

## Later (stretch)

- iPhone companion (WatchConnectivity, SwiftData, Swift Charts).
- Gesture model trained in Python, inference in the C++ core.
