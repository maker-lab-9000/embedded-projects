#pragma once

#include "../camera/ICameraDriver.h"
#include "../trigger/MotionDetector.h"
#include "../trigger/TriggerController.h"
#include "../ui/ButtonInput.h"
#include "../ui/PairingGuide.h"
#include "../ui/UiTypes.h"

namespace rvf {

// Device services the app needs: input, screen, power and logging. main.cpp
// implements it on the StickS3; native tests use a recording fake.
class IAppPlatform {
public:
    virtual ~IAppPlatform() = default;

    virtual uint32_t nowMs() = 0;
    virtual ButtonEvents pollButtons() = 0;
    virtual bool pollPowerButtonHold() = 0;
    // Releases the camera and powers the device off; does not return on hardware.
    virtual void shutdown() = 0;
    virtual void serviceDevicePower() = 0;
    // Redraws the UI with the last input, or with `input`.
    virtual void refreshUi() = 0;
    virtual void refreshUi(const ButtonEvents& input) = 0;
    virtual void superviseSystem() = 0;
    virtual void setDisplayMirrored(bool mirrored) = 0;
    // Yields once at the end of a loop pass.
    virtual void idle() = 0;
    virtual void log(const char* text) = 0;      // as-is
    virtual void logLine(const char* text) = 0;  // with a line ending
};

// Brand-neutral app logic: one loop pass, button routing, the model picker,
// the LiveView lock, the preview intent and the automatic triggers. Owns no
// hardware.
class AppRuntime {
public:
    AppRuntime(ICameraDriver& camera, IAppPlatform& platform)
        : _camera(camera), _platform(platform) {}

    // After ICameraDriver::begin() and attachPreviewBuffer().
    void startCamera();
    // One Arduino loop() pass.
    void tick();

    // Resolves the orientation the UI renders in and tells the driver whether
    // a preview is wanted. Called on every UI refresh.
    UiOrientation applyPreviewOrientation(UiOrientation sensed);

    void requestModelSelection(CameraModelId defaultModel);
    void releaseLiveViewLock();
    bool liveViewLocked() const { return _liveViewLocked; }
    // Every decoded preview frame, RGB565 big-endian.
    void onPreviewFrame(const uint16_t* pixels, int width, int height);
    // Outcome of any shutter request; only automatic photos are counted.
    void onShotResult(bool success);
    TriggerView triggerView() { return _trigger.view(_platform.nowMs()); }

    const PairingGuide& pairingGuide() const { return _pairingGuide; }

private:
    void handleButtons();
    void serviceProvisioning();
    void toggleLiveViewLock();
    void handleFrontButton();
    void serviceTrigger();
    void stopTrigger();
    void restoreLockIfStopped();

    ICameraDriver& _camera;
    IAppPlatform& _platform;
    PairingGuide _pairingGuide;
    bool _liveViewLocked = false;

    MotionDetector _motion;
    TriggerController _trigger;
    bool _triggerHoldsLock = false;
    bool _lockedBeforeTrigger = false;
    bool _automaticShot = false;
};

}  // namespace rvf
