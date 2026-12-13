// Session glue: the small piece of app logic every platform needs between
// the gesture engine and the text engine. Owns calibration state, the
// highlighted (aimed) group, and turning gesture events into text actions.
// Screens and navigation stay in each app.
#pragma once

#include <cstddef>
#include <cstdint>

#include "gesture_engine.hpp"
#include "text_engine.hpp"
#include "wrisflick/wrisflick.h"

namespace wrisflick {

class SessionGlue {
 public:
  void calibrate(GestureEngine& gesture);

  /// Applies each event to the text engine (SELECT types the aimed group,
  /// DELETE deletes, AIM moves the highlight). SELECT and DELETE are ignored
  /// until calibration (fix #6); SELECT is ignored while nothing is
  /// highlighted (fix #7). Ignored events are removed from `ev`; returns how
  /// many remain.
  size_t apply(wf_event* ev, size_t n, TextEngine& text);

  bool calibrated() const { return calibrated_; }
  wf_direction aim() const { return aim_; }

 private:
  bool calibrated_ = false;
  wf_direction aim_ = WF_DIR_NONE;  // fix #7: nothing highlighted until the user aims (v0: UP)
};

}  // namespace wrisflick
