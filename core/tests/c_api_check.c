/*
 * Compiled as C11, not C++. Proves wrisflick.h is a valid C header and the
 * library links from C, which is how JNI and Swift's C interop consume it.
 * Exit code 0 = pass.
 */
#include <stdio.h>
#include <string.h>

#include "wrisflick/wrisflick.h"

int main(void) {
  wf_gesture_config cfg;
  wf_event events[WF_MAX_EVENTS_PER_SAMPLE];
  wf_orientation ori;
  wf_text_stats stats;
  char buf[16];
  wf_gesture* g;
  wf_text* t;
  int failures = 0;

  if (wf_api_version() != WF_API_VERSION) failures++;
  if (strcmp(wf_group_letters(WF_DIR_LEFT), "STUVWXYZ") != 0) failures++;

  wf_gesture_config_default(&cfg);
  g = wf_gesture_create(&cfg);
  if (g == NULL) return 1;
  wf_gesture_calibrate(g);
  if (wf_gesture_feed_rotation(g, 0, 0.0f, 0.0f, 0.0f, 1.0f, events, WF_MAX_EVENTS_PER_SAMPLE) < 0) failures++;
  if (wf_gesture_feed_accel(g, 3000000, 0.0f, 0.0f, 9.81f, events, WF_MAX_EVENTS_PER_SAMPLE) < 0) failures++;
  if (wf_gesture_orientation(g, &ori) != WF_OK) failures++;
  wf_gesture_destroy(g);

  t = wf_text_create();
  if (t == NULL) return 1;
  wf_text_select(t, WF_DIR_RIGHT, 0);
  wf_text_commit(t, 0);
  (void)wf_text_committed(t, buf, sizeof buf);
  if (wf_text_get_stats(t, &stats) != WF_OK) failures++;
  wf_text_destroy(t);

  {
    wf_session* s = wf_session_create(NULL);
    if (s == NULL) return 1;
    wf_session_calibrate(s);
    if (wf_session_is_calibrated(s) != 1) failures++;
    if (wf_session_feed_accel(s, 0, 0.0f, 0.0f, 9.81f, events, WF_MAX_EVENTS_PER_SAMPLE) < 0) failures++;
    if (wf_session_text(s) == NULL || wf_session_gesture(s) == NULL) failures++;
    wf_text_commit(wf_session_text(s), 0);  /* borrowed handle: never destroyed directly */
    wf_session_destroy(s);
  }

  if (failures != 0) fprintf(stderr, "c_api_check: %d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}
