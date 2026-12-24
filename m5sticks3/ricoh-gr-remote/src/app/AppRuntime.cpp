#include "AppRuntime.h"

#include <cstdio>

#include "../ui/UiCoordinator.h"

namespace rvf {

void AppRuntime::startCamera() {
    _camera.runStartupFlow(_pairingGuide.active());
    if (_pairingGuide.active()) {
        _camera.onModelSelectionShown();
        _platform.refreshUi();
    }
}

void AppRuntime::tick() {
    if (_camera.provisioningActive()) {
        serviceProvisioning();
        return;
    }
    if (_camera.beginTick(_platform.nowMs())) {
        handleButtons();
    }
    if (_pairingGuide.active()) {
        _platform.serviceDevicePower();
        _platform.refreshUi();
        _platform.idle();
        return;
    }
    if (_camera.autoPowerOffDue()) {
        _platform.logLine("Power: CameraSleep idle timeout reached");
        _platform.shutdown();
        return;
    }
    _camera.serviceFlowTick();
    _platform.superviseSystem();
    _camera.serviceBackgroundTick();
    serviceTrigger();
    _platform.serviceDevicePower();
    _platform.refreshUi();
    _platform.idle();
}

UiOrientation AppRuntime::applyPreviewOrientation(UiOrientation sensed) {
    const UiOrientation orientation =
        UiCoordinator::resolvePreviewOrientation(sensed, _liveViewLocked);
    _camera.setUiPreviewIntent(orientation == UiOrientation::Landscape,
                               _pairingGuide.active());
    return orientation;
}

void AppRuntime::requestModelSelection(CameraModelId defaultModel) {
    stopTrigger();
    _pairingGuide.activate(defaultModel);
}

void AppRuntime::handleButtons() {
    ButtonEvents events = _platform.pollButtons();

    if (events.powerOff || _platform.pollPowerButtonHold()) {
        stopTrigger();
        _platform.shutdown();
        return;
    }

    if (_pairingGuide.active()) {
        const PairingGuideAction action = _pairingGuide.handle(events);
        // Never forward guide A/B input into the global UI command/animation
        // pipeline. This prevents shutter, mirror, LiveView lock and reset actions.
        if (action == PairingGuideAction::Confirmed) {
            (void)_camera.confirmModel(_pairingGuide.selection());
        } else {
            _platform.refreshUi(ButtonEvents{});
        }
        return;
    }

    const UserCommand command = ButtonInput::commandFromEvents(events);

    if (command == UserCommand::ResetPairing) {
        releaseLiveViewLock();
        _camera.resetPairing();
        return;
    }

    if (command == UserCommand::CycleTriggerMode) {
        _trigger.cycleMode();
        restoreLockIfStopped();
        // In a group photo the stick is in the picture, so show a mirror image.
        _platform.setDisplayMirrored(_trigger.view(_platform.nowMs()).mode == TriggerMode::Group);
    }

    if (command == UserCommand::ToggleLiveViewLock) {
        toggleLiveViewLock();
    }

    if (command == UserCommand::Shoot) {
        handleFrontButton();
    }
    if (_trigger.view(_platform.nowMs()).mode != TriggerMode::Manual) {
        // Here the front button arms, so it must not show the focus animation.
        events.buttonA = false;
        events.buttonADown = false;
        events.buttonAHeld = false;
        events.buttonAReleased = false;
        events.buttonAHoldMs = 0;
    }
    _platform.refreshUi(events);
}

void AppRuntime::serviceProvisioning() {
    _camera.serviceProvisioningPortal();
    const ButtonEvents events = _platform.pollButtons();

    if (events.powerOff || _platform.pollPowerButtonHold()) {
        _camera.stopProvisioning();
        _platform.shutdown();
        return;
    }

    if (_camera.handleProvisioningInput(events.resetPairing)) {
        _platform.refreshUi(ButtonEvents{});
        return;
    }

    _platform.serviceDevicePower();
    _platform.refreshUi(events);
    _platform.idle();
}

void AppRuntime::handleFrontButton() {
    if (_trigger.active()) {
        stopTrigger();
        return;
    }
    const CameraStatus status = _camera.status();
    const bool manual = _trigger.view(_platform.nowMs()).mode == TriggerMode::Manual;
    if (manual || status.sleepGuardActive || !status.shutterReady) {
        // The driver wakes or reconnects the camera when it cannot shoot.
        _camera.shoot();
        return;
    }
    _motion.reset();
    _lockedBeforeTrigger = _liveViewLocked;
    _triggerHoldsLock = true;
    _liveViewLocked = true;
    _trigger.toggle(_platform.nowMs());
}

void AppRuntime::onPreviewFrame(const uint16_t* pixels, int width, int height) {
    const uint32_t nowMs = _platform.nowMs();
    if (_trigger.view(nowMs).mode == TriggerMode::Manual) return;
    _trigger.onMotion(_motion.update(pixels, width, height, nowMs), nowMs);
}

void AppRuntime::onShotResult(bool success) {
    if (_automaticShot) _trigger.onShotResult(success, _platform.nowMs());
}

void AppRuntime::serviceTrigger() {
    if (!_trigger.active()) return;
    const CameraStatus status = _camera.status();
    TriggerInput input;
    input.nowMs = _platform.nowMs();
    input.previewRunning = _camera.previewRunning();
    input.cameraReady = status.shutterReady && !status.sleepGuardActive;
    input.captureBusy = status.captureBusy;
    input.capturesFinished = status.capturesFinished;
    if (_trigger.tick(input)) {
        _platform.logLine("TRIGGER: automatic photo");
        _motion.reset();
        _automaticShot = true;
        _camera.shoot();
        _automaticShot = false;
    }
    restoreLockIfStopped();
}

void AppRuntime::stopTrigger() {
    _trigger.stop();
    restoreLockIfStopped();
}

void AppRuntime::restoreLockIfStopped() {
    if (!_triggerHoldsLock || _trigger.active()) return;
    _triggerHoldsLock = false;
    _liveViewLocked = _lockedBeforeTrigger;
}

void AppRuntime::releaseLiveViewLock() {
    stopTrigger();
    _liveViewLocked = false;
}

void AppRuntime::toggleLiveViewLock() {
    if (_trigger.active()) return;  // the trigger needs the preview
    // The UI may already have rendered the portrait remote scene one loop before
    // serviceCameraFlowIfNeeded() acts on the orientation change. Keep that
    // one-loop handoff available for a Button B double-click while the underlying
    // LiveView session is still active.
    if (!_liveViewLocked && !_camera.previewActive()) {
        _platform.logLine("LiveView lock: ignored outside LiveView");
        return;
    }
    _liveViewLocked = !_liveViewLocked;
    char line[40];
    std::snprintf(line, sizeof(line), "LiveView lock: enabled=%d\n", _liveViewLocked ? 1 : 0);
    _platform.log(line);
}

}  // namespace rvf
