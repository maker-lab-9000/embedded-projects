#pragma once

#include <cstddef>
#include <cstdint>

#include "MotionDetector.h"

namespace rvf {

enum class TriggerMode : uint8_t { Manual, Motion, Group };
enum class TriggerState : uint8_t { Idle, Starting, Countdown, Watching, Settling, Burst };

struct TriggerInput {
    uint32_t nowMs = 0;
    bool previewRunning = false;
    bool cameraReady = false;
    bool captureBusy = false;
    uint32_t capturesFinished = 0;  // running count, from the camera
};

struct TriggerView {
    TriggerMode mode = TriggerMode::Manual;
    TriggerState state = TriggerState::Idle;
    uint8_t secondsLeft = 0;  // Countdown only, rounded up
    uint8_t photosTaken = 0;
    uint16_t changedCells = 0;
};

// Decides when an automatic photo is due. Owns no hardware: the caller passes
// in the time, the camera's condition and the movement level.
class TriggerController {
public:
    static constexpr uint32_t kStartTimeoutMs = 15000;
    static constexpr uint32_t kMotionCountdownMs = 3000;
    static constexpr uint32_t kMotionGapMs = 3000;
    static constexpr uint8_t kMotionMaxPhotos = 50;
    static constexpr uint32_t kGroupCountdownMs = 10000;
    static constexpr uint32_t kGroupStillMs = 1000;
    static constexpr uint32_t kGroupMaxWaitMs = 10000;
    static constexpr uint32_t kGroupGapMs = 2000;
    static constexpr uint8_t kGroupPhotos = 3;
    static constexpr uint8_t kMaxFailuresInARow = 2;
    // Focusing took up to 3.3 s on a GR III.
    static constexpr uint32_t kCaptureTimeoutMs = 8000;

    // Out of MotionDetector::kCellCount. Measured on a GR III: an empty scene
    // peaks at 4, people sitting still at 7, a person walking through at 250+.
    static constexpr uint16_t kMovingCells = 16;
    static constexpr uint16_t kStillCells = 8;
    static constexpr uint8_t kMovingReadings = 2;

    // Stops, then Manual -> Motion -> Group -> Manual.
    void cycleMode();
    // Front button: starts or stops the current mode. No effect in Manual.
    void toggle(uint32_t nowMs);
    void stop() { _state = TriggerState::Idle; }

    void onMotion(const MotionReading& reading, uint32_t nowMs);
    // Returns true when a photo should be taken now. The caller then reports
    // the outcome through onShotResult().
    bool tick(const TriggerInput& input);
    void onShotResult(bool success, uint32_t nowMs);

    bool active() const { return _state != TriggerState::Idle; }
    TriggerView view(uint32_t nowMs) const;

private:
    uint32_t countdownMs() const;
    void enter(TriggerState state, uint32_t nowMs);
    void trackCapture(const TriggerInput& input);
    bool gapElapsed(uint32_t gapMs, uint32_t nowMs) const;
    bool photoDue(uint32_t nowMs) const;

    TriggerMode _mode = TriggerMode::Manual;
    TriggerState _state = TriggerState::Idle;
    uint32_t _stateSinceMs = 0;
    uint32_t _lastShotAtMs = 0;
    uint32_t _stillSinceMs = 0;
    uint16_t _changedCells = 0;
    uint8_t _movingStreak = 0;
    uint8_t _photosTaken = 0;
    uint8_t _failuresInARow = 0;
    bool _shotAttempted = false;
    bool _awaitingCapture = false;
    uint32_t _capturesFinished = 0;
    bool _still = false;
    bool _captureBusy = false;
};

const char* triggerStateName(TriggerState state);

// Writes the on-screen label; empty in Manual.
void formatTriggerLabel(const TriggerView& view, char* out, size_t size);

}  // namespace rvf
