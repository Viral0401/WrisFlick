// wf_detect: runs only the gesture engine over a trace and prints its raw
// events, with any wf_gesture_config field overridable. This is the tuning
// harness: unlike wf_replay it applies no session rules (calibration gate,
// aim-before-select), so it shows exactly what the detector itself decides.
//
//   wf_detect <in.trace.csv> [--preset default|watchos] [--set name=value ...]
//
// Output (stdout): "t_ns,event,dir" lines (event AIM/SELECT/DELETE; dir for AIM).
// UI CALIBRATE rows calibrate the engine; everything else is ignored.
#include <cstdio>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

#include "config_fields.hpp"
#include "csv.hpp"
#include "wrisflick/wrisflick.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: wf_detect <in.trace.csv> [--preset default|watchos] [--set name=value ...]\n";
    return 2;
  }
  try {
    wf_gesture_config cfg;
    wf_gesture_config_default(&cfg);
    for (int i = 2; i < argc; ++i) {
      const std::string a = argv[i];
      if (a == "--preset" && i + 1 < argc) {
        wfreplay::apply_preset(cfg, argv[++i]);
      } else if (a == "--set" && i + 1 < argc) {
        wfreplay::set_config_field(cfg, argv[++i]);
      } else {
        throw std::runtime_error("unknown argument " + a);
      }
    }
    const auto trace = wfreplay::read_trace(argv[1]);
    wf_gesture* g = wf_gesture_create(&cfg);
    if (g == nullptr) throw std::runtime_error("wf_gesture_create failed");
    wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
    std::string out;
    for (const auto& r : trace) {
      const long long t = r.t();
      int n = 0;
      if (r.f[1] == "ROT") {
        n = wf_gesture_feed_rotation(g, t, std::stof(r.f[2]), std::stof(r.f[3]), std::stof(r.f[4]),
                                     std::stof(r.f[5]), ev, WF_MAX_EVENTS_PER_SAMPLE);
      } else if (r.f[1] == "ACC") {
        n = wf_gesture_feed_accel(g, t, std::stof(r.f[2]), std::stof(r.f[3]), std::stof(r.f[4]), ev,
                                  WF_MAX_EVENTS_PER_SAMPLE);
      } else if (r.f[1] == "UI" && r.f[2] == "CALIBRATE") {
        wf_gesture_calibrate(g);
      }
      for (int k = 0; k < n; ++k) {
        const char* e = ev[k].type == WF_EVT_AIM ? "AIM" : ev[k].type == WF_EVT_SELECT ? "SELECT" : "DELETE";
        out += std::to_string(t) + "," + e + "," + (ev[k].type == WF_EVT_AIM ? std::to_string(ev[k].dir) : "") + "\n";
      }
    }
    wf_gesture_destroy(g);
    std::fwrite(out.data(), 1, out.size(), stdout);
  } catch (const std::exception& e) {
    std::cerr << "wf_detect: " << e.what() << "\n";
    return 2;
  }
  return 0;
}
