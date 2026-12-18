/*
 * WrisFlick core: C API.
 *
 * One engine for every platform. Android calls it through JNI and watchOS
 * through Swift's C interop. It is a plain C API (not C++) because both of those
 * bridges speak C natively, and a C ABI hides all C++ types behind opaque handles.
 *
 * Two independent engines:
 *   wf_gesture: sensor samples in, gesture events out (aim, select, delete)
 *   wf_text:    gesture/UI actions in, typing state out (word in progress,
 *               candidates, committed text)
 * The platform app connects them: an AIM event updates the highlighted group,
 * a SELECT event calls wf_text_select() with that group, and so on. They are kept
 * separate so each can be tested alone, and so the text engine can be driven
 * by other input methods (e.g. crown-only accessibility mode).
 *
 * Contract for every function:
 *   - Units and frames follow docs/trace-format.md: time is int64 nanoseconds
 *     on a monotonic clock; quaternion rotates device -> world (Z up), scalar
 *     last; acceleration in m/s^2 with gravity included (Android sign).
 *   - The library never reads a clock and never allocates per sample. Same
 *     inputs, same outputs (this is what makes replay tests possible).
 *   - Handles are not thread-safe. Use each handle from one thread at a time
 *     (Android: the sensor callback thread; Apple: the CMMotionManager queue).
 *   - Passing NULL for a handle is a safe no-op that returns 0/empty, so a
 *     binding that outlives its engine can't crash the process.
 *   - No C++ exception ever crosses this boundary.
 *   - Strings are UTF-8. String getters copy into a caller-owned buffer
 *     snprintf-style: they write at most `cap` bytes including the
 *     terminating NUL and return the full length (excluding NUL), so a
 *     caller can size a buffer, call again, and never free memory it didn't
 *     allocate.
 */
#ifndef WRISFLICK_H
#define WRISFLICK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Version of this header's API. Bumped on any incompatible change.
 * 2: wf_gesture_config gained fields in the 1C bug fixes (changes its size).
 */
#define WF_API_VERSION 2

/** WF_API_VERSION of the compiled library (to detect header/library mismatches). */
uint32_t wf_api_version(void);

/* ====================================================================== */
/* Shared types                                                            */
/* ====================================================================== */

/*
 * Enumerations are fixed-width int32_t with named constants, not C enum types:
 * the size of a C enum is compiler-defined, and in C++ loading an out-of-range
 * value into an enum is undefined behavior. With int32_t, any value a JNI
 * (jint) or Swift (Int32) caller passes is well-defined, and the engine
 * range-checks it.
 */

/** The four letter groups. The values double as ring/arc indexes 0..3. */
typedef int32_t wf_direction;
enum {
  WF_DIR_NONE = -1, /* no aim yet */
  WF_DIR_UP = 0,    /* ABCDEF */
  WF_DIR_RIGHT = 1, /* GHIJKL */
  WF_DIR_DOWN = 2,  /* MNOPQR */
  WF_DIR_LEFT = 3   /* STUVWXYZ */
};

/** Letters of a group, e.g. "ABCDEF". Static storage; "" for any other value. */
const char* wf_group_letters(wf_direction dir);

/** Status codes; failures are negative. */
typedef int32_t wf_status;
enum {
  WF_OK = 0,
  WF_ERR_INVALID_ARG = -1, /* NULL pointer, or an output buffer too small */
  WF_ERR_INTERNAL = -2     /* unexpected failure inside the engine */
};

/* ====================================================================== */
/* Gesture engine                                                          */
/* ====================================================================== */

/**
 * Tunables. wf_gesture_config_default() returns the values the Wear OS
 * prototype shipped with, plus defaults for fields added in the 1C fixes.
 * All angles in radians, accelerations in m/s^2, times in nanoseconds.
 *
 * Filters are time-based: orient_alpha, shake_decay and the shake energy are
 * defined per reference interval (orient_ref_ns, shake_ref_ns) and scaled by
 * each sample's actual interval, so the behavior doesn't depend on the
 * sensor rate. At the reference intervals they equal the prototype exactly.
 */
typedef struct wf_gesture_config {
  /* Orientation -> aim */
  float orient_alpha;      /* EMA weight per orient_ref_ns (0..1]            0.25 */
  float aim_thresh_pitch;  /* pitch change that selects UP/DOWN   0.12 (~6.9 deg) */
  float aim_thresh_roll;   /* roll change that selects LEFT/RIGHT 0.12 (~6.9 deg) */
  float aim_dead_zone;     /* below this on both axes, keep the
                              current aim                        0.06 (~3.4 deg) */

  /* Clench -> SELECT. |a| includes gravity: a still wrist reads ~9.81 (1 g). */
  float clench_open;       /* |a| above this opens a clench window  10.0 (~1.02 g) */
  float clench_peak;       /* peak needed inside the window to fire 14.0 (~1.43 g);
                              a peak above shake_thresh is a shake, not a clench */
  float clench_close;      /* |a| below this closes the window early 9.0 (~0.92 g) */
  int64_t clench_window_ns;   /* window length                             150 ms */
  int64_t clench_cooldown_ns; /* quiet time after a SELECT                 300 ms */
  float clench_max_tilt;   /* a clench jolts the watch without rotating it:
                              if "up" moved more than this (radians) from
                              clench_tilt_lookback_ns before the jolt until
                              the decision, it was arm movement, not a
                              clench. 0 = off (v0)                            0 */
  int64_t clench_tilt_lookback_ns; /* see clench_max_tilt                150 ms */

  /* Shake -> DELETE */
  float shake_thresh;      /* |a| above this adds (|a| - thresh) per
                              shake_ref_ns to the energy           16.0 (~1.63 g) */
  float shake_energy;      /* energy above this fires DELETE                  18.0 */
  float shake_decay;       /* energy multiplier per quiet shake_ref_ns         0.9 */
  int64_t shake_quiet_ns;  /* after a DELETE, calm time (no |a| above
                              shake_thresh) before another shake counts  300 ms */

  /* Sample timing */
  int64_t orient_ref_ns;     /* interval orient_alpha refers to              10 ms */
  int64_t shake_ref_ns;      /* interval shake energy/decay refer to         20 ms */
  int64_t max_sample_gap_ns; /* longer intervals (e.g. after a pause) count
                                as this long, so one late sample can't jump  25 ms */

  /* Screen orientation */
  int32_t display_rotation;  /* 0 or 180: how the UI is drawn relative to the
                                sensor axes (watchOS turns the UI 180 degrees
                                when the crown side is switched). Aim
                                directions are screen-relative. Any other
                                value counts as 0.                              0 */
} wf_gesture_config;

/** Fill `out` with the defaults above. No-op if out is NULL. */
void wf_gesture_config_default(wf_gesture_config* out);

/**
 * Fill `out` with settings tuned on real Apple Watch recordings (phase 2.2):
 * the defaults plus the clench tilt gate, a lower clench peak (your
 * clenches measured 12-14 m/s^2) and a higher clench_open. Tuned with
 * tools/tuning/score_cues.py on testdata/traces/watchos. No-op if NULL.
 */
void wf_gesture_config_watchos(wf_gesture_config* out);

typedef int32_t wf_event_type;
enum {
  WF_EVT_AIM = 1,    /* aim changed; `dir` holds the new group */
  WF_EVT_SELECT = 2, /* clench recognised */
  WF_EVT_DELETE = 3  /* shake recognised */
};

typedef struct wf_event {
  wf_event_type type;
  wf_direction dir; /* WF_EVT_AIM only; WF_DIR_NONE otherwise */
  int64_t t_ns;     /* timestamp of the sample that caused it */
} wf_event;

/**
 * Most events one sample can produce. Event buffers passed to the feed
 * functions must have room for at least this many.
 */
#define WF_MAX_EVENTS_PER_SAMPLE 4

typedef struct wf_gesture wf_gesture; /* opaque */

/** Create an engine. `cfg` NULL means defaults. Returns NULL on failure. */
wf_gesture* wf_gesture_create(const wf_gesture_config* cfg);

/** Destroy an engine. NULL is a no-op. */
void wf_gesture_destroy(wf_gesture* g);

/** Make the current smoothed pose the neutral pose and clear the current aim. */
void wf_gesture_calibrate(wf_gesture* g);

/**
 * Feed one orientation sample.
 * Writes produced events to `out` (capacity `cap`, which must be at least
 * WF_MAX_EVENTS_PER_SAMPLE) and returns how many, or a negative wf_status;
 * on error the sample is not processed.
 */
int wf_gesture_feed_rotation(wf_gesture* g, int64_t t_ns,
                             float qx, float qy, float qz, float qw,
                             wf_event* out, size_t cap);

/** Feed one accelerometer sample. Same output contract as feed_rotation. */
int wf_gesture_feed_accel(wf_gesture* g, int64_t t_ns,
                          float ax, float ay, float az,
                          wf_event* out, size_t cap);

/** Continuous state after the latest rotation sample (radians). */
typedef struct wf_orientation {
  float pitch;          /* from the latest quaternion */
  float roll;
  float pitch_smoothed; /* filter state the aim decision uses */
  float roll_smoothed;
} wf_orientation;

/** Copy the current orientation state. Returns WF_OK or WF_ERR_INVALID_ARG. */
int wf_gesture_orientation(const wf_gesture* g, wf_orientation* out);

/* ====================================================================== */
/* Text engine                                                             */
/* ====================================================================== */

typedef struct wf_text wf_text; /* opaque */

/** Create a text engine with the built-in lexicon. NULL on failure. */
wf_text* wf_text_create(void);

/** Destroy a text engine. NULL is a no-op. */
void wf_text_destroy(wf_text* t);

/* Actions. `t_ns` is the time of the action (it timestamps the session). */

/** Clench: add the group `dir` to the word in progress. Ignores values outside 0..3. */
void wf_text_select(wf_text* t, wf_direction dir, int64_t t_ns);

/** Shake: clear the word in progress if there is one, otherwise delete the last committed word. */
void wf_text_delete_word(wf_text* t, int64_t t_ns);

/** Crown/bezel: move the selected candidate by `delta` (wraps). No-op without candidates. */
void wf_text_cycle(wf_text* t, int delta);

/** Tap: commit the selected candidate (or the raw expansion). */
void wf_text_commit(wf_text* t, int64_t t_ns);

/** Long press: end the session. The WPM end time stays at the last commit. */
void wf_text_finish(wf_text* t, int64_t t_ns);

/* State getters (snprintf-style for strings, see top of file). */

/** Committed text, words separated by single spaces. */
size_t wf_text_committed(const wf_text* t, char* buf, size_t cap);

/** Word in progress as group tokens 'A'..'D', e.g. "BABBC". */
size_t wf_text_code(const wf_text* t, char* buf, size_t cap);

/** First-letter expansion of the word in progress, e.g. "GAGGM". */
size_t wf_text_raw(const wf_text* t, char* buf, size_t cap);

/** Word to display for the word in progress: the selected candidate, else the raw expansion. */
size_t wf_text_predicted(const wf_text* t, char* buf, size_t cap);

/** Number of candidate words for the word in progress. */
size_t wf_text_candidate_count(const wf_text* t);

/** Candidate `i` (0-based). Returns 0 and writes "" when out of range. */
size_t wf_text_candidate(const wf_text* t, size_t i, char* buf, size_t cap);

/** Index of the selected candidate. */
size_t wf_text_selected(const wf_text* t);

/**
 * Session counters and times, for the summary screen and study logs.
 * Times are milliseconds on the caller's clock: floor(t_ns / 1e6) of the
 * action that set them (same rule as the replay semantics in the spec).
 * start: first select/delete/commit; end: last commit.
 */
typedef struct wf_text_stats {
  int32_t selects;
  int32_t deletes;
  int32_t commits;
  int64_t start_ms; /* -1 if the session hasn't started */
  int64_t end_ms;   /* -1 if not set */
} wf_text_stats;

/** Copy the session stats. Returns WF_OK or WF_ERR_INVALID_ARG. */
int wf_text_get_stats(const wf_text* t, wf_text_stats* out);

/** Words per minute: ((chars - 1) / seconds) * 12, or 0 if undefined. */
double wf_text_wpm(const wf_text* t);

/* ====================================================================== */
/* Session                                                                 */
/* ====================================================================== */

/*
 * A session is what a watch app actually uses: one gesture engine, one text
 * engine, and the small amount of logic between them that every platform
 * would otherwise re-implement:
 *   - calibration state,
 *   - the highlighted (aimed) group,
 *   - turning gesture events into text actions: SELECT types the highlighted
 *     group, DELETE deletes, AIM moves the highlight.
 * Screens and navigation (consent, instructions, survey) stay in the app.
 *
 * Typical use:
 *   wf_session* s = wf_session_create(NULL);
 *   wf_session_calibrate(s);                         // on the calibration tap
 *   n = wf_session_feed_accel(s, t, ax, ay, az, ev, WF_MAX_EVENTS_PER_SAMPLE);
 *   ... react to ev[0..n) (haptics, ring highlight); text is already updated
 *   wf_text_commit(wf_session_text(s), t);           // on tap
 *   wf_session_destroy(s);
 */
typedef struct wf_session wf_session; /* opaque */

/** Create a session. `cfg` NULL means defaults. NULL on failure. */
wf_session* wf_session_create(const wf_gesture_config* cfg);

/** Destroy a session and both of its engines. NULL is a no-op. */
void wf_session_destroy(wf_session* s);

/**
 * The session's engines. Borrowed: owned by the session and valid until
 * wf_session_destroy; never pass them to wf_gesture_destroy/wf_text_destroy.
 * Use them for orientation, text getters and UI actions (commit, cycle,
 * finish). Feed samples through the session, not the gesture engine, or
 * the text won't be updated.
 */
wf_gesture* wf_session_gesture(wf_session* s);
wf_text* wf_session_text(wf_session* s);

/**
 * The calibration tap: current pose becomes neutral and the highlight
 * clears. Until then the session ignores SELECT and DELETE; afterwards a
 * SELECT needs a highlighted group (the user must have aimed).
 */
void wf_session_calibrate(wf_session* s);

/** 1 after wf_session_calibrate, else 0. */
int wf_session_is_calibrated(const wf_session* s);

/** The highlighted group, or WF_DIR_NONE before the first aim after calibrating. */
wf_direction wf_session_aim(const wf_session* s);

/**
 * Feed samples. Same contract as wf_gesture_feed_*, but the returned events
 * have already been applied to the text engine; events the session ignored
 * are not returned.
 */
int wf_session_feed_rotation(wf_session* s, int64_t t_ns, float qx, float qy, float qz, float qw,
                             wf_event* out, size_t cap);
int wf_session_feed_accel(wf_session* s, int64_t t_ns, float ax, float ay, float az,
                          wf_event* out, size_t cap);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* WRISFLICK_H */
