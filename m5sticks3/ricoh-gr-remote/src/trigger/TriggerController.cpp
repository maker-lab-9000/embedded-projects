#include "TriggerController.h"

#include <cstdio>

namespace rvf {

void TriggerController::cycleMode() {
    stop();
    switch (_mode) {
        case TriggerMode::Manual: _mode = TriggerMode::Motion; break;
        case TriggerMode::Motion: _mode = TriggerMode::Group; break;
        case TriggerMode::Group: _mode = TriggerMode::Manual; break;
    }
}

void TriggerController::toggle(uint32_t nowMs) {
    if (active()) {
        stop();
        return;
    }
    if (_mode == TriggerMode::Manual) return;
    _photosTaken = 0;
    _failuresInARow = 0;
    _shotAttempted = false;
    _awaitingCapture = false;
    enter(TriggerState::Starting, nowMs);
}

void TriggerController::enter(TriggerState state, uint32_t nowMs) {
    _state = state;
    _stateSinceMs = nowMs;
    _movingStreak = 0;
    _still = false;
}

uint32_t TriggerController::countdownMs() const {
    return _mode == TriggerMode::Group ? kGroupCountdownMs : kMotionCountdownMs;
}

bool TriggerController::gapElapsed(uint32_t gapMs, uint32_t nowMs) const {
    return !_shotAttempted || (!_awaitingCapture && nowMs - _lastShotAtMs >= gapMs);
}

void TriggerController::onMotion(const MotionReading& reading, uint32_t nowMs) {
    if (!reading.valid) {
        _movingStreak = 0;
        _still = false;
        return;
    }
    _changedCells = reading.changedCells;

    const bool moving = reading.changedCells >= kMovingCells;
    if (!moving || _captureBusy || !gapElapsed(kMotionGapMs, nowMs)) {
        _movingStreak = 0;
    } else if (_movingStreak < kMovingReadings) {
        ++_movingStreak;
    }

    if (reading.changedCells > kStillCells) {
        _still = false;
    } else if (!_still) {
        _still = true;
        _stillSinceMs = nowMs;
    }
}

bool TriggerController::photoDue(uint32_t nowMs) const {
    switch (_state) {
        case TriggerState::Watching:
            return _movingStreak >= kMovingReadings && gapElapsed(kMotionGapMs, nowMs);
        case TriggerState::Settling:
            return (_still && nowMs - _stillSinceMs >= kGroupStillMs) ||
                   nowMs - _stateSinceMs >= kGroupMaxWaitMs;
        case TriggerState::Burst:
            return gapElapsed(kGroupGapMs, nowMs);
        default:
            return false;
    }
}

// The preview blanks while the camera exposes, which looks like movement. So
// the gap runs from the end of the capture, not from the request: focusing can
// delay the capture by seconds.
void TriggerController::trackCapture(const TriggerInput& input) {
    if (input.capturesFinished != _capturesFinished) {
        _capturesFinished = input.capturesFinished;
        _awaitingCapture = false;
        _shotAttempted = true;
        _lastShotAtMs = input.nowMs;
    } else if (_awaitingCapture && !input.captureBusy &&
               input.nowMs - _lastShotAtMs >= kCaptureTimeoutMs) {
        _awaitingCapture = false;
    }
}

bool TriggerController::tick(const TriggerInput& input) {
    _captureBusy = input.captureBusy;
    if (!active()) return false;
    trackCapture(input);

    if (_state == TriggerState::Starting) {
        if (input.previewRunning && input.cameraReady) {
            enter(TriggerState::Countdown, input.nowMs);
        } else if (input.nowMs - _stateSinceMs >= kStartTimeoutMs) {
            stop();
        }
        return false;
    }

    // Once the burst has begun the shutter alone is enough: it runs over
    // Bluetooth and does not need the preview.
    if (!input.cameraReady || (!input.previewRunning && _state != TriggerState::Burst)) {
        stop();
        return false;
    }

    if (_state == TriggerState::Countdown) {
        if (input.nowMs - _stateSinceMs >= countdownMs()) {
            enter(_mode == TriggerMode::Group ? TriggerState::Settling : TriggerState::Watching,
                  input.nowMs);
        }
        return false;
    }

    if (_captureBusy || !photoDue(input.nowMs)) return false;

    _shotAttempted = true;
    _lastShotAtMs = input.nowMs;
    _movingStreak = 0;
    if (_state == TriggerState::Settling) enter(TriggerState::Burst, input.nowMs);
    return true;
}

void TriggerController::onShotResult(bool success, uint32_t nowMs) {
    if (!active()) return;
    // The shutter call can block for seconds, so the gap runs from its end.
    _lastShotAtMs = nowMs;
    if (!success) {
        if (++_failuresInARow >= kMaxFailuresInARow) stop();
        return;
    }
    _awaitingCapture = true;
    _failuresInARow = 0;
    ++_photosTaken;
    if (_photosTaken >= (_mode == TriggerMode::Group ? kGroupPhotos : kMotionMaxPhotos)) stop();
}

TriggerView TriggerController::view(uint32_t nowMs) const {
    TriggerView view;
    view.mode = _mode;
    view.state = _state;
    view.photosTaken = _photosTaken;
    view.changedCells = _changedCells;
    if (_state == TriggerState::Countdown) {
        const uint32_t elapsed = nowMs - _stateSinceMs;
        const uint32_t left = elapsed < countdownMs() ? countdownMs() - elapsed : 0;
        view.secondsLeft = static_cast<uint8_t>((left + 999) / 1000);
    }
    return view;
}

const char* triggerStateName(TriggerState state) {
    switch (state) {
        case TriggerState::Idle: return "Idle";
        case TriggerState::Starting: return "Starting";
        case TriggerState::Countdown: return "Countdown";
        case TriggerState::Watching: return "Watching";
        case TriggerState::Settling: return "Settling";
        case TriggerState::Burst: return "Burst";
    }
    return "Unknown";
}

void formatTriggerLabel(const TriggerView& view, char* out, size_t size) {
    if (out == nullptr || size == 0) return;
    const bool group = view.mode == TriggerMode::Group;
    switch (view.state) {
        case TriggerState::Idle:
            snprintf(out, size, "%s",
                     view.mode == TriggerMode::Manual ? "" : (group ? "GROUP" : "MOTION"));
            break;
        case TriggerState::Starting:
            snprintf(out, size, "STARTING");
            break;
        case TriggerState::Countdown:
            snprintf(out, size, group ? "PHOTO IN %u" : "ARMED IN %u",
                     static_cast<unsigned>(view.secondsLeft));
            break;
        case TriggerState::Watching:
            snprintf(out, size, "ARMED %u/%u", static_cast<unsigned>(view.photosTaken),
                     static_cast<unsigned>(TriggerController::kMotionMaxPhotos));
            break;
        case TriggerState::Settling:
            snprintf(out, size, "HOLD STILL");
            break;
        case TriggerState::Burst:
            snprintf(out, size, "PHOTO %u/%u", static_cast<unsigned>(view.photosTaken + 1),
                     static_cast<unsigned>(TriggerController::kGroupPhotos));
            break;
    }
}

}  // namespace rvf
