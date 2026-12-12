/*
 * WrisFlick core: C API.
 */
#ifndef WRISFLICK_H
#define WRISFLICK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Version of this header's API. Bumped on any incompatible change. */
#define WF_API_VERSION 1

/** WF_API_VERSION of the compiled library (to detect header/library mismatches). */
uint32_t wf_api_version(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* WRISFLICK_H */
