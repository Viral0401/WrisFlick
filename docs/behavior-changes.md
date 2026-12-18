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
| 3 | **One shake = one delete.** After a DELETE, shake energy is ignored until no sample has passed the shake threshold for `shake_quiet_ns` (new config field, default 300 ms, to be tuned on Apple Watch traces). `WF_API_VERSION` → 2 (config struct grew). | `shake_delete`: DELETE 4 → 1 (the extra DELETEs at 2.263, 2.363 and 2.543 s removed). With fix #1, one shake: v0 = 4 DELETE + 2 stray SELECT, now = 1 DELETE |
| 4 | **Time-based filters.** `orient_alpha`, `shake_decay` and shake energy are now per reference interval (`orient_ref_ns` 10 ms, `shake_ref_ns` 20 ms) and scaled by each sample's actual interval; duplicate/out-of-order timestamps count as zero time; gaps are clamped to `max_sample_gap_ns` (25 ms). Changes behavior only at non-reference sample rates (e.g. Apple Watch's single 50–100 Hz stream) and after gaps. | None: all traces byte-identical to before (they are sampled at exactly the reference rates). At 100 Hz accel, a shake now fires after the same 60 ms as at 50 Hz (v0: 30 ms) |
| 5 | **Screen-relative directions.** New config field `display_rotation` (0 or 180, default 0): when the UI is drawn rotated 180° relative to the sensor axes (watchOS crown-side setting), pitch and roll are negated exactly, so UP/DOWN and LEFT/RIGHT match the screen. (Wrist side alone does not swap directions: they were already screen-relative.) | None at rotation 0 (all existing traces byte-identical). `aim_display_rotated` (added with this fix, `display_rotation=180`): AIM sequence v0 = UP, RIGHT, DOWN, LEFT → now DOWN, LEFT, UP, RIGHT; ORI pitch/roll negated |
| 6 | **No typing before calibration.** `wf_session` ignores SELECT and DELETE until the calibration tap; ignored events are not returned. | `gestures_before_calibration`: committed word `'AGG'` → `'hi'`; SELECT 3 → 2 (the clench at 0.403 s ignored); session clock start 403 ms → 1903 ms |
| 7 | **No typing before the first aim.** `wf_session`'s highlight starts as `WF_DIR_NONE` and clears on calibration; a SELECT is ignored until the user has aimed. Calibration also clears the gesture engine's current aim, so the next tilt in any direction emits AIM. | `clench_cooldown` (never aims): SELECT 2 → 0, typed `'AA'` → nothing, no session started. End-to-end cooldown coverage moves to `clench_cooldown_aimed` |
| 8 | **WPM ends at the last commit.** The long press no longer moves the session end time (and so no longer produces a STATE row). | `type_hello_in`: session end 8500 → 7500 ms, WPM 12.18 → 14.24; `gestures_before_calibration`: end 3500 → 2800 ms. STATE rows at the long press removed in both |
| 9 | **Comments only.** Corrected the threshold comments (10 m/s² is ≈ 1.02 g, not 1.4 g; 14 ≈ 1.43 g; 16 ≈ 1.63 g) in `GestureLogic.kt` and added g/degree equivalents to `wf_gesture_config`. No value changed. | None |
| 10 | **watchOS preset (phase 2.2 tuning).** `wf_gesture_config_watchos()`: the defaults plus the clench tilt gate (`clench_max_tilt` 0.045 rad ≈ 2.6°), `clench_peak` 14 → 12, `clench_open` 10 → 11. Tuned with `tools/tuning/score_cues.py` on `guided_ultra2_1` (detector level: clench 1/10 → 8/10, shake 6/6, false triggers 6 → 2). `wf_replay` uses it for `source=watchos` traces, as the watch app will. The default config (and every synthetic trace) is unchanged. | `gestures_ultra2_1`: SELECT 27 → 7 (false selects while tilting). `guided_ultra2_1`: SELECT 6 → 1 at session level (the session rules still drop clenches cued before any aim). `orientation_check_ultra2`: unchanged |

## Seen on real Apple Watch data

`watchos/orientation_check_ultra2` (Apple Watch Ultra 2, watchOS 26.5, 100 Hz):
- **Fix #1:** v0 fired 2 SELECTs while the wrist was only tilting
  firmly (bumps peaking at 19.3 and 17.7 m/s², above the shake threshold);
  the current core fires none.
- **Fix #4:** raw pitch/roll are bit-identical to v0; smoothed angles differ
  by at most 0.044°, because the watch samples every 10.02 ms (not exactly
  10 ms) and smoothing now scales with the real interval.

`watchos/gestures_ultra2_1` (same watch; 214 s; the prompts asked for 5
clenches and 3 shakes, but the actual numbers performed were not counted):
- **Shake (fixes #1 and #3):** during the shake step, v0 fired 210 DELETEs
  and 21 SELECTs; the current core fires 5 DELETEs and 2 SELECTs on the
  same movements. Over the whole trace: DELETE 217 → 8, SELECT 57 → 27.
- **Fix #7:** one more AIM than v0 (93 → 94): calibration clears the
  aim, so the first tilt after it emits AIM again.
- Not usable for tuning detection accuracy: the true number of clenches
  and shakes is unknown. What it does show: firm tilting alone fires 17
  SELECTs and 3 DELETEs (no clenches or shakes were asked for in those
  steps). Tuning needs recordings with known gestures (cued protocol).

`watchos/guided_ultra2_1` (guided session; every gesture window labeled,
so these are measured against known truth):
- **Shake:** 6 cued shakes → v0 54 DELETEs (and 6 SELECTs); now exactly one
  DELETE in each of the 6 windows (fixes #1, #3).
- **Clench:** 10 cued clenches → v0 1 SELECT, now 0. The clenches peaked at
  12–14 m/s² against the 14 m/s² threshold, so only one was strong enough,
  and the session rules dropped it because no group had been aimed at yet
  (fix #7; the guided session cues clenches before any tilt). Natural arm
  movement reached 22 m/s², so lowering the threshold alone can't
  separate clenches from movement. To be addressed in phase 2.2.
