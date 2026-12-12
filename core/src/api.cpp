// C API entry points. Every function here is a thin shim over the C++ engine.
#include "wrisflick/wrisflick.h"

extern "C" uint32_t wf_api_version(void) { return WF_API_VERSION; }
