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
| 1C Bug fixes in the core (below) | next |

## 1C: core bug fixes (test-first)

Rules:
- The Kotlin reference outputs are frozen as the **v0 baseline**
  (`testdata/baseline-v0/`) and never regenerated.
- Each fix is one commit containing its own test, the regenerated
  current expected files, and a line in `docs/behavior-changes.md`
  explaining how it differs from v0.

| # | Bug (v0 behavior) | Where |
|---|---|---|
| 1 | A shake also counts as a clench (stray SELECTs) | gesture engine |
| 2 | Shake has no cooldown: one shake deletes several words | gesture engine |
| 3 | Shake deletes the previous word *and* the word in progress | text engine |
| 4 | Filters are tuned per sample (EMA α = 0.25, shake decay 0.9), so behavior depends on sample rate; Apple delivers a different rate. Convert to time constants (≈35 ms and ≈190 ms) | gesture engine |
| 5 | `clench_open` = 10 m/s² is only ~1.02 g, so ordinary motion opens clench windows; the code comments claim ~1.4 g. Retune with real Apple Watch traces | gesture engine config |
| 6 | A clench before any tilt types the UP group (highlight starts on UP) | app glue / replay rules |
| 7 | Gestures on the calibration screen already change the typed text and start the WPM clock | app flow (both apps) / replay rules |
| 8 | No wrist/crown-side setting: a right-wrist watch swaps LEFT and RIGHT | gesture engine config |
| 9 | WPM end time moves to the long press, so idle time counts | text engine |

## Phase 2: watchOS (primary platform)

1. Minimal **trace recorder** app for Apple Watch. It converts CoreMotion data to
   trace format v1: acceleration `−(gravity + userAcceleration) × 9.80665`,
   time in ns, and the quaternion convention verified against gravity
   (open question: does it need conjugating?).
2. Record your traces; add them under `testdata/traces/watchos/`; the Kotlin
   reference and the C++ replay must both handle them.
3. SwiftUI app on the core via the C API (SwiftPM C target), Digital
   Crown for candidates, haptics.
   - The ring must draw **UP at the top**: add a UI test, because the Android ring
     has this bug.
4. XCTest (including replay of the shared traces) and an Xcode build in CI.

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
