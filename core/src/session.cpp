#include "session.hpp"

namespace wrisflick {

void SessionGlue::calibrate(GestureEngine& gesture) {
  gesture.calibrate();
  calibrated_ = true;
  aim_ = WF_DIR_NONE;  // fix #7: the user aims afresh from the new neutral pose
}

size_t SessionGlue::apply(wf_event* ev, size_t n, TextEngine& text) {
  size_t kept = 0;
  for (size_t i = 0; i < n; ++i) {
    const wf_event e = ev[i];
    const int64_t now_ms = ms_from_ns(e.t_ns);
    switch (e.type) {
      case WF_EVT_AIM:
        aim_ = e.dir;
        break;
      case WF_EVT_SELECT:
        if (!calibrated_) continue;          // fix #6: not before calibration
        if (aim_ == WF_DIR_NONE) continue;   // fix #7: nothing highlighted yet
        text.select(aim_, now_ms);
        break;
      case WF_EVT_DELETE:
        if (!calibrated_) continue;  // fix #6: not before calibration
        text.delete_word(now_ms);
        break;
      default:
        continue;  // unknown: drop
    }
    ev[kept++] = e;
  }
  return kept;
}

}  // namespace wrisflick
