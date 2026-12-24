# Ricoh GR Remote Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Ricoh GR III remote on the M5StickS3 with Manual, Motion and Group modes, built on the RICOH-GR-Live-View-Shooting firmware.

**Architecture:** Import upstream unchanged, then add two hardware-free classes: `MotionDetector` (frames in, movement out) and `TriggerController` (modes and timing, "shoot now" out). `AppRuntime` connects them to the buttons, the live view lock and the existing `ICameraDriver::shoot()`. `main.cpp` feeds in decoded frames and draws the state.

**Tech Stack:** C++17, Arduino via PlatformIO (`espressif32@6.12.0`), M5Unified 0.2.18, NimBLE-Arduino 2.5.0, Unity host tests.

**Spec:** `docs/superpowers/specs/2026-12-24-ricoh-gr-remote-design.md`

All paths are relative to `m5sticks3/ricoh-gr-remote/`. Upstream: `https://github.com/radium-wang/RICOH-GR-Live-View-Shooting`.

## Global Constraints

- GPL-3: keep `LICENSE` and credits; list our changes in `UPSTREAM.md`.
- Upstream commit `8c4fc0f`; keep its pinned library versions.
- Default build env: `sticks3-ricoh-gr3`. Other models' code stays.
- The stick always starts in Manual. Nothing re-arms by itself.
- Motion: 3 s step-away delay, at least 3 s between photos, disarm after 50.
- Group: 10 s countdown, about 1 s of stillness, wait at most 10 s, 3 photos.
- Detection: 24x16 brightness grid, average brightness change subtracted.
- Manual shutter behaviour and speed stay as upstream.
- Never log the passkey or the Wi-Fi passphrase.
- Commit messages end with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.

Commands used throughout:

- Tests: `pio test -e native` (add `-f test_native_trigger` for one suite)
- Build: `pio run`
- Flash: `pio run -t upload --upload-port /dev/cu.usbmodem2101` (do not erase: that forgets the camera)

## Review Focus

1. **Card full or camera refusing shots:** stop after 2 failures in a row, not one attempt every 3 s forever. (Task 3)
2. **Front button while the camera sleeps, in Motion or Group:** wake the camera, as in Manual; do not arm. (Task 4)
3. **Live view never starts after arming:** give up after 15 s and show the mode as idle. (Task 3)
4. **Side click or pairing reset while armed:** stop immediately, no late photo. (Tasks 3 and 4)
5. **Clock wraparound after 49 days of uptime:** countdowns still finish. (Task 3)

---

### Task 1: Import upstream and check the camera for the freeze

**Files:**
- Create: upstream's `src/`, `test/`, `scripts/`, `docs/`, `platformio.ini`, `LICENSE`, `.gitignore`; new `UPSTREAM.md`
- Skip: `.github/`, `logs/`, `cad/`, `README*.md`, `CLAUDE.md`, `src/CLAUDE.md`
- Modify: `platformio.ini` (`default_envs`)

**Interfaces:**
- Produces: a project that builds and tests; `UPSTREAM.md` with the sections Source, Not imported, Our changes.

- [ ] **Step 1:** Copy the files from a clean clone at `8c4fc0f`. Our own `docs/superpowers/` stays.
- [ ] **Step 2:** Write `UPSTREAM.md`: URL, commit, author credit, GPL-3, skipped paths, and an empty change list.
- [ ] **Step 3:** Set `default_envs = sticks3-ricoh-gr3`.
- [ ] **Step 4:** Run `pio test -e native`. Expected: 170 succeeded. Run `python3 scripts/check_model_includes.py`. Expected: exit 0.
- [ ] **Step 5:** Run `pio run`, then flash. Expected: SUCCESS for both.
- [ ] **Step 6: Camera check with George.** Live view on, 20 photos about 3 s apart while recording serial. Pass: 20 `shot confirmed` lines, live view still running, camera responsive. If the camera freezes, stop and report: Motion and Group both depend on this.
- [ ] **Step 7:** Commit: `ricoh-gr-remote: import RICOH-GR-Live-View-Shooting 8c4fc0f`. Include the spec and this plan.

### Task 2: MotionDetector

**Files:**
- Create: `src/trigger/MotionDetector.h`, `src/trigger/MotionDetector.cpp`
- Create: `test/test_native_trigger/test_main.cpp`
- Modify: `platformio.ini` (add the `.cpp` to `[native_src] common`)

**Interfaces:**
- Produces, in namespace `rvf`:

```cpp
struct MotionReading {
    bool valid = false;         // false for the first frame after a reset or gap
    uint16_t changedCells = 0;  // 0..384
};

class MotionDetector {
public:
    static constexpr int kGridWidth = 24;
    static constexpr int kGridHeight = 16;
    static constexpr int kCellDelta = 12;       // brightness steps out of 255
    static constexpr uint32_t kMaxGapMs = 1000;
    // Pixels are RGB565 big-endian, as JpegDecoder outputs them.
    MotionReading update(const uint16_t* pixels, int width, int height, uint32_t nowMs);
    void reset();
};
```

- [ ] **Step 1: Write the failing tests.** Frames are 216x144, made by a helper `frame(uint8_t gray)` and `fillRect(frame, x, y, w, h, gray)` that write big-endian RGB565.

```cpp
void testFirstFrameIsNotAReading();       // update(gray 100) -> valid == false
void testStillSceneHasNoChange();         // same frame twice -> valid, changedCells == 0
void testMovingBlockChangesItsCells();    // 36x36 block (4x4 cells), gray 200 on 60, moved
                                          // from x=0 to x=108 -> changedCells == 32
void testBrightnessShiftIsIgnored();      // gray 100 -> gray 140 everywhere -> changedCells == 0
void testBlockIsSeenDuringBrightnessShift();  // both at once -> changedCells >= 24
void testGapRestartsTheComparison();      // second frame 1001 ms later -> valid == false
void testResetRestartsTheComparison();    // reset() between frames -> valid == false
void testBadInputIsNotAReading();         // nullptr, or width 0 -> valid == false
```

- [ ] **Step 2:** Run `pio test -e native -f test_native_trigger`. Expected: build fails, `MotionDetector.h` missing.
- [ ] **Step 3:** Implement. Average each cell's brightness, `(77R + 150G + 29B) >> 8`. Shift = the **median** of the per-cell differences, not the mean, so a large moving object doesn't look like a brightness change. A cell changed when `abs(diff - shift) > kCellDelta`.
- [ ] **Step 4:** Run the suite. Expected: 8 passed.
- [ ] **Step 5:** Commit: `ricoh-gr-remote: add motion detector`.

### Task 3: TriggerController

**Files:**
- Create: `src/trigger/TriggerController.h`, `src/trigger/TriggerController.cpp`
- Modify: `platformio.ini` (native sources), `test/test_native_trigger/test_main.cpp`

**Interfaces:**
- Consumes: `MotionReading` from Task 2.
- Produces, in namespace `rvf`:

```cpp
enum class TriggerMode : uint8_t { Manual, Motion, Group };
enum class TriggerState : uint8_t { Idle, Starting, Countdown, Watching, Settling, Burst };

struct TriggerInput {
    uint32_t nowMs = 0;
    bool previewRunning = false;
    bool cameraReady = false;
    bool captureBusy = false;
};

struct TriggerView {
    TriggerMode mode = TriggerMode::Manual;
    TriggerState state = TriggerState::Idle;
    uint8_t secondsLeft = 0;    // Countdown only, rounded up
    uint8_t photosTaken = 0;
    uint16_t changedCells = 0;  // latest movement level
};

class TriggerController {
public:
    void cycleMode();                      // stops, then Manual -> Motion -> Group -> Manual
    void toggle(uint32_t nowMs);           // front button: start or stop; no effect in Manual
    void stop();
    void onMotion(const MotionReading& reading, uint32_t nowMs);
    bool tick(const TriggerInput& input);  // true: take a photo now
    void onShotResult(bool success, uint32_t nowMs);
    bool active() const;                   // state != Idle
    TriggerView view(uint32_t nowMs) const;
};

// Writes the on-screen label; empty in Manual.
void formatTriggerLabel(const TriggerView& view, char* out, size_t size);
```

State rules:

| State | Leaves when |
|---|---|
| Starting | `previewRunning` -> Countdown; 15 s -> Idle |
| Countdown | 3 s (Motion) -> Watching; 10 s (Group) -> Settling |
| Watching | 2 moving readings in a row -> shoot, stay; 50 photos -> Idle |
| Settling | 1000 ms of still readings, or 10 s in total -> shoot, Burst |
| Burst | shoots 2 s after the previous photo; 3 photos -> Idle |

Constants: moving is `changedCells >= 8`, still is `<= 4`; both are starting values, tuned in Task 6. Every state except Starting goes to Idle when `cameraReady` is false. Countdown, Watching and Settling also go to Idle when `previewRunning` is false; Burst carries on, because the shutter doesn't need live view. No state shoots while `captureBusy`. Movement seen while busy or within 3 s of the last photo is discarded. An invalid reading clears both the moving and the still streak. Only successful photos count; 2 failures in a row go to Idle, and one failure retries after the normal gap.

- [ ] **Step 1: Write the failing tests.** Helper `run(controller, fromMs, toMs, input, cells)` ticks every 150 ms, feeds a valid reading each time, answers each shot with `onShotResult(true)`, and returns the shot times.

```cpp
void testStartsInManualAndCycles();             // Manual, Motion, Group, Manual
void testManualNeverShoots();                   // toggle + 60 s of cells=100 -> 0 shots
void testMotionWaitsBeforeWatching();           // cells=100 from the start -> first shot after 3000 ms
void testMotionNeedsTwoMovingReadings();        // one reading of 100 between zeros -> 0 shots
void testMotionKeepsThreeSecondsBetweenShots(); // constant movement -> every gap >= 3000 ms
void testMotionStopsAfterFiftyPhotos();         // 10 min of movement -> 50 shots, Idle
void testStillSceneNeverShoots();               // 10 min of cells=0 -> 0 shots
void testBusyCameraIsNotAsked();                // captureBusy=true -> 0 shots
void testGroupWaitsForStillness();              // moving until 14 s, then still -> first shot 15000..15300 ms
void testGroupShootsAnywayAfterTenSeconds();    // always moving -> first shot 20000..20300 ms
void testGroupTakesThreePhotosThenStops();      // 3 shots, gaps >= 2000 ms, Idle, mode still Group
void testBurstSurvivesLostPreview();            // previewRunning=false after shot 1 -> still 3 shots
void testLostPreviewStopsWatching();            // false -> Idle; true again -> stays Idle
void testLostCameraStopsEveryRunningState();    // cameraReady=false in each -> Idle
void testStartingGivesUpAfterFifteenSeconds();  // previewRunning never true -> Idle
void testTwoFailuresInARowStop();               // false, false -> Idle; false, true, false -> active
void testToggleAndCycleStopWithoutALatePhoto(); // in each state, stop -> tick returns false for 30 s
void testCountdownSurvivesClockWraparound();    // start at 0xFFFFFC00 -> shot 3 s later, not at once
void testLabels();
```

`testLabels` pins the exact text: `MOTION`, `GROUP`, `STARTING`, `ARMED IN 3`, `ARMED 12/50`, `PHOTO IN 7`, `HOLD STILL`, `PHOTO 2/3` (the photo about to be taken), and empty in Manual.

- [ ] **Step 2:** Run the suite. Expected: build fails, `TriggerController.h` missing.
- [ ] **Step 3:** Implement. Measure all durations as unsigned `nowMs - startMs`.
- [ ] **Step 4:** Run the suite. Expected: 27 passed.
- [ ] **Step 5:** Commit: `ricoh-gr-remote: add trigger controller`.

### Task 4: Connect to the buttons, live view lock and shutter

**Files:**
- Modify: `src/app/AppRuntime.h`, `src/app/AppRuntime.cpp`, `src/ui/ButtonInput.h`, `src/ui/ButtonInput.cpp`, `src/ui/UserCommand.h`
- Modify: `src/camera/ICameraDriver.h`, `src/brands/ricoh/RicohDriver.cpp`, `src/services/BleCameraService.*`, `src/ricoh_ble_client.*`
- Modify: `src/main.cpp` (compile fixes and the shot result)
- Test: `test/test_native_app_runtime/test_main.cpp`, `SimCameraDriver.h`, `test/test_native_ui/test_main.cpp`

**Interfaces:**
- Consumes: Tasks 2 and 3.
- Produces:
  - `CameraStatus::captureBusy` (bool, default false)
  - `bool RicohBleClient::captureBusy() const`, forwarded by `BleCameraService`
  - `ButtonEvents::cycleTriggerMode`, `UserCommand::CycleTriggerMode`, replacing the two `toggleDisplayMirror` names
  - `IAppPlatform::setDisplayMirrored(bool)`, replacing `toggleDisplayMirror()`
  - `void AppRuntime::onPreviewFrame(const uint16_t* pixels, int width, int height)`
  - `void AppRuntime::onShotResult(bool success)`
  - `TriggerView AppRuntime::triggerView()`

Behaviour:
- Manual: the front button calls `shoot()` exactly as before.
- Motion and Group: the front button calls `toggle()`. While `status().sleepGuardActive`, or `!shutterReady` and not active, it calls `shoot()` instead, which wakes or reconnects the camera.
- In those modes, pass the front button's events to `refreshUi` cleared, so no focus animation shows.
- Starting saves the live view lock and sets it; stopping for any reason restores it. Double-click is ignored while active.
- Triggers are serviced after `serviceBackgroundTick()`. Pairing reset, `requestModelSelection` and shutdown call `stop()`.
- A photo resets the detector. `onShotResult` reaches the controller only for automatic photos.
- Mirroring is on in Group and off otherwise, set when the mode changes.
- `captureBusy` is byte 0 or byte 1 of the CaptureStatus notification being non-zero, held in an atomic because notifications arrive on the BLE task. `onDisconnect` clears it.

- [ ] **Step 1: Write the failing tests.** Make `FakeAppPlatform::nowMs()` return a settable field, default 1000.

```cpp
void testManualFrontButtonStillShoots();         // one "cam.shoot"
void testSideClickCyclesModeAndMirrorsInGroup(); // setDisplayMirrored(false), then (true), then (false)
void testFrontButtonArmsInsteadOfShooting();     // Motion: no "cam.shoot", liveViewLocked() == true
void testMovementTakesAPhoto();                  // armed, 3 s pass, moving frames -> one "cam.shoot"
void testStoppingRestoresTheLock();              // once from unlocked, once from locked
void testSleepingCameraIsWokenNotArmed();        // sleepGuardActive -> "cam.shoot", state Idle
void testPairingResetStopsTheTrigger();          // state Idle, no "cam.shoot" afterwards
void testBusyStatusBlocksThePhoto();             // statusResult.captureBusy = true -> no "cam.shoot"
```

- [ ] **Step 2:** Run `pio test -e native`. Expected: the new tests fail to build.
- [ ] **Step 3:** Implement. Rename the mirror names in the existing tests; change no other existing assertion.
- [ ] **Step 4:** Run `pio test -e native` and `pio run` in parallel from separate copies. Expected: 205 tests succeeded, build SUCCESS.
- [ ] **Step 5:** Commit: `ricoh-gr-remote: wire triggers to buttons and shutter`.

### Task 5: Feed real frames and show the state

**Files:**
- Modify: `src/jpeg_decoder.h`, `src/jpeg_decoder.cpp`, `src/main.cpp`, `src/display.h`, `src/display.cpp`, `src/ui/UiSnapshot.h`, `src/ui/UiCoordinator.h`, `src/ui/UiCoordinator.cpp`
- Test: `test/test_native_ui/test_main.cpp`

**Interfaces:**
- Consumes: `onPreviewFrame`, `triggerView`, `formatTriggerLabel`.
- Produces: `JpegDecoder::pixels() const`, `outputWidth() const`, `outputHeight() const` (the decoded size, not the JPEG's own size); `TriggerView trigger` in both `UiSnapshot` and `UiViewModel`.

```
+--------------------------------------+
| ARMED 12/50                     82%  |
|              live view               |
|##########                            |  movement level, 4 px, bottom edge
+--------------------------------------+
```

- [ ] **Step 1:** Write the failing test `testTriggerViewReachesTheViewModel`: mode, state and `changedCells` survive `UiCoordinator::update`.
- [ ] **Step 2:** Run `pio test -e native -f test_native_ui`. Expected: build fails.
- [ ] **Step 3:** Implement. After a successful `drawFrame`, call `runtime.onPreviewFrame(...)`. Draw the label top left on a black box: red while active, white while idle. The bar is full width at 96 changed cells and shows in Motion and Group. In the upright screen, draw the mode name.
- [ ] **Step 4:** While active, log `TRIGGER: state=<name> cells=<n>` once a second and one line per automatic photo, for tuning.
- [ ] **Step 5:** Stop restoring and saving the old mirror setting in `main.cpp`.
- [ ] **Step 6:** Run `pio test -e native` and `pio run`. Expected: 206 succeeded, SUCCESS.
- [ ] **Step 7:** Flash and check: live view stays at 6 fps or more in the `stats fps=` lines.
- [ ] **Step 8:** Commit: `ricoh-gr-remote: show trigger state over live view`.

### Task 6: Tune on the camera and document

**Files:**
- Create: `README.md`
- Modify: `src/trigger/TriggerController.h` (thresholds), `UPSTREAM.md` (change list), root `../../README.md` (project row)

- [ ] **Step 1: With George, camera on a steady surface:** record `cells` for 60 s each of an empty scene, people sitting still, and someone walking through.
- [ ] **Step 2:** Set the still threshold just above the sitting-still values and the moving threshold clearly above the empty scene. If the ranges overlap, report it instead of guessing.
- [ ] **Step 3: Acceptance with George:**
  - Motion: 5 minutes of an empty scene gives 0 photos; 5 walk-throughs give at least 1 photo each.
  - Group: 3 full runs with 3 photos each, and one cancelled mid-countdown with none.
  - Camera switched off while armed: the stick disarms, and stays disarmed when the camera returns.
  - Manual: 5 presses, 5 photos.
- [ ] **Step 4:** Write `README.md` in the sibling style: purpose, hardware, build and flash, pairing, modes and buttons, limits, licence and credits. Tell the reader to turn off the camera's Auto Power Off for Motion mode. Add the root README row.
- [ ] **Step 5:** Run `pio test -e native`. Expected: 206 succeeded.
- [ ] **Step 6:** Commit: `ricoh-gr-remote: tune thresholds, add README`.
