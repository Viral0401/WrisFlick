# Apple apps

| Target | Platform | What it does |
|---|---|---|
| `RecorderWatch` | watchOS 10+ | Records sensor traces (trace format v1) with guided prompts |
| `RecorderPhone` | iOS 17+ | Receives traces from the watch; share them to the Mac |
| `TraceKit` (package) | all | CoreMotion → trace v1 conversion; tested on macOS |

The typing app (step 2.3) will join these targets.

## Setup

1. Install XcodeGen once, then generate the project. The `.xcodeproj` is
   generated, not committed; edit `project.yml` instead.

   ```bash
   brew install xcodegen
   ```

   ```bash
   cd apple && xcodegen generate
   ```

2. Signing (needed for your devices, not for the simulator): find your team
   ID in Xcode → Settings → Accounts, then create `apple/Config/Local.xcconfig`
   (gitignored):

   ```
   DEVELOPMENT_TEAM = ABCDE12345
   ```

   A free personal team works; its apps must be reinstalled every 7 days.

3. Open `apple/WrisFlick.xcodeproj`, pick the **RecorderPhone** scheme and
   your iPhone, and run. Then open the **Watch** app on the iPhone → My
   Watch → install **WF Recorder**, or run the **RecorderWatch** scheme on the
   watch directly.

## Recording

1. On the watch, open **WF Recorder** and pick a protocol:
   - **Orientation check** (do this first, about 30 s): answers whether
     CoreMotion's quaternion needs conjugating. Hold each tilt still for
     3 seconds.
   - **Gestures**: tilts, clenches and shakes, each labeled.
   - **Free typing**: tilt, clench, Commit, shake; for realistic sessions.
2. Follow the prompts; **Next** moves on (the first step calibrates), **Mark**
   adds a note at the current moment (e.g. "that clench didn't register"),
   **Stop** saves.
3. The trace goes to the iPhone automatically (WatchConnectivity retries in
   the background). In **WF Recorder** on the iPhone, tap the share button →
   AirDrop to your Mac.

## Checking a recording on the Mac

```bash
python3 tools/tracecheck/tracecheck.py ~/Downloads/watchos-orientation-check-*.trace.csv
```

- `OK`: the convention is right.
- `CONJUGATE`: change `MotionRecorder.quaternionConvention` to `.conjugated`,
  then record again.
- `AMBIGUOUS`: the recording had no still, tilted periods; repeat the
  orientation check and hold each tilt.

Then replay it through the C++ core and the Kotlin v0 reference:

```bash
core/build/dev/wf_replay ~/Downloads/watchos-gestures-*.trace.csv /tmp/out.expected.csv
```

Traces worth keeping go in `testdata/traces/watchos/` (rename them to
describe what they contain).

## Tests

```bash
cd apple/Packages/TraceKit && swift test
```
