# WrisFlick core

The shared C++17 engine behind both watch apps, exposed as a plain C API in
[`include/wrisflick/wrisflick.h`](include/wrisflick/wrisflick.h).

- **Gesture engine** (`wf_gesture`): orientation and accelerometer samples
  in; aim, select (clench) and delete (shake) events out.
- **Text engine** (`wf_text`): select, delete, crown and commit actions in;
  word in progress, candidates and committed text out.
- **Session** (`wf_session`): what apps use. One of each engine plus the
  rules between them: calibration, the highlighted group, and applying
  gesture events to the text.

Android uses it through JNI; watchOS through Swift's C interop.

## Status

| Step | State |
|---|---|
| 1.3 API, build, tests, CI | done |
| 1.4 Text engine port | done: matches Kotlin on all 21,844 decoder codes and all 8 traces |
| 1.5 Gesture engine port | done: all 8 traces match end to end; all 20,432 angle values bit-identical to Kotlin |

| 1C Bug fixes | done: 9 fixes, each test-first; v0 kept frozen in `testdata/baseline-v0`, changes logged in [docs/behavior-changes.md](../docs/behavior-changes.md) |

Next: the watchOS app. See [docs/roadmap.md](../docs/roadmap.md).

## Build and test

Requires CMake 3.22+ and a C++17 compiler. GoogleTest is downloaded at configure time.

```bash
cmake --preset dev && cmake --build --preset dev && ctest --preset dev
```

| Preset | Use |
|---|---|
| `dev` | Debug, everyday work |
| `ci` | Optimized, warnings are errors (what CI runs) |
| `ubsan` | UndefinedBehaviorSanitizer; works on macOS |
| `asan` | AddressSanitizer + UBSan; use on Linux. Apple clang 17's ASan runtime hangs at startup on macOS 26 |

## Replay tests

`wf_replay` runs a trace through the public C API (gesture engine → text
engine) and writes the expected-file format; `ctest` runs it on every trace in
[`testdata/traces`](../testdata/traces/README.md) and compares the result with
the Kotlin reference using `tools/expected/compare_expected.py`.

```bash
ctest --preset dev -R Replay       # Replay.<trace>: full; TextReplay.<trace>: text engine only
```

## Design rules (see the header for the full contract)

- **C API, opaque handles.** JNI and Swift both bridge C natively; no C++
  types or exceptions cross the boundary.
- **Fixed-width types.** Enumerations are `int32_t`, so the ABI is explicit
  and any value a caller passes is well-defined.
- **No callbacks, no per-sample allocation.** Feed functions write events
  into a caller-provided array.
- **Caller-owned buffers.** String getters are snprintf-style; memory is
  never freed across the boundary.
- **Deterministic.** The engine never reads a clock; time comes only from
  input timestamps. Built with `-ffp-contract=off` so float math matches
  Kotlin and Swift, and checked against the
  [replay traces](../testdata/traces/README.md).
