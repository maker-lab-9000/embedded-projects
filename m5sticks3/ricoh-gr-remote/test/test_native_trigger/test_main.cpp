#include <cstdint>
#include <vector>

#include <unity.h>

#include "trigger/MotionDetector.h"
#include "trigger/TriggerController.h"

void setUp(void) {}
void tearDown(void) {}

namespace {

using rvf::MotionDetector;
using rvf::MotionReading;
using rvf::TriggerController;
using rvf::TriggerInput;
using rvf::TriggerMode;
using rvf::TriggerState;
using rvf::TriggerView;

constexpr int kWidth = 216;
constexpr int kHeight = 144;
using Frame = std::vector<uint16_t>;

uint16_t grayPixel(uint8_t gray) {
  const uint16_t rgb565 = static_cast<uint16_t>(((gray >> 3) << 11) | ((gray >> 2) << 5) | (gray >> 3));
  return static_cast<uint16_t>((rgb565 << 8) | (rgb565 >> 8));  // big-endian, as decoded
}

Frame frame(uint8_t gray) { return Frame(kWidth * kHeight, grayPixel(gray)); }

void fillRect(Frame& target, int x, int y, int w, int h, uint8_t gray) {
  for (int row = y; row < y + h; ++row) {
    for (int column = x; column < x + w; ++column) {
      target[row * kWidth + column] = grayPixel(gray);
    }
  }
}

MotionReading feed(MotionDetector& detector, const Frame& input, uint32_t nowMs) {
  return detector.update(input.data(), kWidth, kHeight, nowMs);
}

void testFirstFrameIsNotAReading() {
  MotionDetector detector;
  TEST_ASSERT_FALSE(feed(detector, frame(100), 1000).valid);
}

void testStillSceneHasNoChange() {
  MotionDetector detector;
  feed(detector, frame(100), 1000);
  const MotionReading reading = feed(detector, frame(100), 1150);
  TEST_ASSERT_TRUE(reading.valid);
  TEST_ASSERT_EQUAL_UINT16(0, reading.changedCells);
}

void testMovingBlockChangesItsCells() {
  MotionDetector detector;
  Frame before = frame(60);
  fillRect(before, 0, 0, 36, 36, 200);
  Frame after = frame(60);
  fillRect(after, 108, 0, 36, 36, 200);
  feed(detector, before, 1000);
  const MotionReading reading = feed(detector, after, 1150);
  TEST_ASSERT_TRUE(reading.valid);
  TEST_ASSERT_EQUAL_UINT16(32, reading.changedCells);  // 16 cells left, 16 entered
}

void testBrightnessShiftIsIgnored() {
  MotionDetector detector;
  feed(detector, frame(100), 1000);
  const MotionReading reading = feed(detector, frame(140), 1150);
  TEST_ASSERT_TRUE(reading.valid);
  TEST_ASSERT_EQUAL_UINT16(0, reading.changedCells);
}

void testBlockIsSeenDuringBrightnessShift() {
  MotionDetector detector;
  Frame before = frame(60);
  fillRect(before, 0, 0, 36, 36, 200);
  Frame after = frame(90);
  fillRect(after, 108, 0, 36, 36, 230);
  feed(detector, before, 1000);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT16(24, feed(detector, after, 1150).changedCells);
}

void testGapRestartsTheComparison() {
  MotionDetector detector;
  feed(detector, frame(100), 1000);
  TEST_ASSERT_FALSE(feed(detector, frame(100), 2001).valid);
  TEST_ASSERT_TRUE(feed(detector, frame(100), 2150).valid);
}

void testResetRestartsTheComparison() {
  MotionDetector detector;
  feed(detector, frame(100), 1000);
  detector.reset();
  TEST_ASSERT_FALSE(feed(detector, frame(100), 1150).valid);
}

void testBadInputIsNotAReading() {
  MotionDetector detector;
  const Frame input = frame(100);
  feed(detector, input, 1000);
  TEST_ASSERT_FALSE(detector.update(nullptr, kWidth, kHeight, 1150).valid);
  TEST_ASSERT_FALSE(detector.update(input.data(), 0, kHeight, 1150).valid);
}

constexpr uint32_t kTickMs = 150;
constexpr uint16_t kMoving = 100;
constexpr uint16_t kStill = 0;

MotionReading reading(uint16_t cells) {
  MotionReading result;
  result.valid = true;
  result.changedCells = cells;
  return result;
}

// Runs a controller the way the app does: one motion reading and one tick per
// frame, and an immediate result for every photo.
struct Sim {
  TriggerController controller;
  TriggerInput input;
  std::vector<uint32_t> shots;
  bool shotSucceeds = true;
  bool captureFinishesAtOnce = true;

  explicit Sim(TriggerMode mode = TriggerMode::Manual) {
    input.previewRunning = true;
    input.cameraReady = true;
    while (controller.view(0).mode != mode) controller.cycleMode();
  }

  bool step(uint32_t nowMs, uint16_t cells) {
    controller.onMotion(reading(cells), nowMs);
    input.nowMs = nowMs;
    if (!controller.tick(input)) return false;
    shots.push_back(nowMs);
    controller.onShotResult(shotSucceeds, nowMs);
    if (shotSucceeds && captureFinishesAtOnce) ++input.capturesFinished;
    return true;
  }

  void run(uint32_t fromMs, uint32_t toMs, uint16_t cells) {
    for (uint32_t offset = 0; offset <= toMs - fromMs; offset += kTickMs) step(fromMs + offset, cells);
  }

  TriggerState state() const { return controller.view(input.nowMs).state; }
};

// A controller started at 0 and advanced until it is in `state`.
Sim simIn(TriggerState state) {
  const bool motion = state == TriggerState::Watching;
  Sim sim(motion ? TriggerMode::Motion : TriggerMode::Group);
  sim.controller.toggle(0);
  if (state == TriggerState::Starting) return sim;
  sim.run(0, 1500, kStill);
  if (state == TriggerState::Countdown) return sim;
  if (motion) {
    sim.run(1650, 4500, kStill);
    return sim;
  }
  sim.run(1650, 10500, kMoving);
  if (state == TriggerState::Settling) return sim;
  sim.run(10650, 12000, kStill);
  return sim;
}

const TriggerState kRunningStates[] = {TriggerState::Countdown, TriggerState::Watching,
                                       TriggerState::Settling, TriggerState::Burst};

void assertState(TriggerState expected, TriggerState actual) {
  TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(actual));
}

void assertShotGapsAtLeast(const std::vector<uint32_t>& shots, uint32_t gapMs) {
  for (size_t i = 1; i < shots.size(); ++i) {
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(gapMs, shots[i] - shots[i - 1]);
  }
}

void testStartsInManualAndCycles() {
  TriggerController controller;
  TEST_ASSERT_TRUE(controller.view(0).mode == TriggerMode::Manual);
  controller.cycleMode();
  TEST_ASSERT_TRUE(controller.view(0).mode == TriggerMode::Motion);
  controller.cycleMode();
  TEST_ASSERT_TRUE(controller.view(0).mode == TriggerMode::Group);
  controller.cycleMode();
  TEST_ASSERT_TRUE(controller.view(0).mode == TriggerMode::Manual);
}

void testManualNeverShoots() {
  Sim sim;
  sim.controller.toggle(0);
  sim.run(0, 60000, kMoving);
  TEST_ASSERT_EQUAL_UINT32(0, sim.shots.size());
  TEST_ASSERT_FALSE(sim.controller.active());
}

void testMotionWaitsBeforeWatching() {
  Sim sim(TriggerMode::Motion);
  sim.controller.toggle(0);
  sim.run(0, 6000, kMoving);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1, sim.shots.size());
  TEST_ASSERT_GREATER_THAN_UINT32(3000, sim.shots[0]);
  TEST_ASSERT_LESS_THAN_UINT32(3600, sim.shots[0]);
}

void testMotionNeedsTwoMovingReadings() {
  Sim sim = simIn(TriggerState::Watching);
  sim.step(4650, kMoving);
  sim.step(4800, kStill);
  sim.step(4950, kMoving);
  sim.step(5100, kStill);
  TEST_ASSERT_EQUAL_UINT32(0, sim.shots.size());
  sim.step(5250, kMoving);
  TEST_ASSERT_TRUE(sim.step(5400, kMoving));
}

void testMotionKeepsThreeSecondsBetweenShots() {
  Sim sim(TriggerMode::Motion);
  sim.controller.toggle(0);
  sim.run(0, 60000, kMoving);
  TEST_ASSERT_GREATER_THAN_UINT32(10, sim.shots.size());
  assertShotGapsAtLeast(sim.shots, 3000);
}

void testMotionStopsAfterFiftyPhotos() {
  Sim sim(TriggerMode::Motion);
  sim.controller.toggle(0);
  sim.run(0, 600000, kMoving);
  TEST_ASSERT_EQUAL_UINT32(50, sim.shots.size());
  assertState(TriggerState::Idle, sim.state());
}

void testStillSceneNeverShoots() {
  Sim sim(TriggerMode::Motion);
  sim.controller.toggle(0);
  sim.run(0, 600000, kStill);
  TEST_ASSERT_EQUAL_UINT32(0, sim.shots.size());
  assertState(TriggerState::Watching, sim.state());
}

void testBusyCameraIsNotAsked() {
  Sim motion = simIn(TriggerState::Watching);
  motion.input.captureBusy = true;
  motion.run(4650, 60000, kMoving);
  TEST_ASSERT_EQUAL_UINT32(0, motion.shots.size());

  Sim group = simIn(TriggerState::Settling);
  group.input.captureBusy = true;
  group.run(10650, 60000, kStill);
  TEST_ASSERT_EQUAL_UINT32(0, group.shots.size());
}

void testGroupWaitsForStillness() {
  Sim sim(TriggerMode::Group);
  sim.controller.toggle(0);
  sim.run(0, 14000, kMoving);
  TEST_ASSERT_EQUAL_UINT32(0, sim.shots.size());
  sim.run(14100, 16000, kStill);
  TEST_ASSERT_EQUAL_UINT32(1, sim.shots.size());
  TEST_ASSERT_UINT32_WITHIN(150, 15150, sim.shots[0]);
}

void testGroupShootsAnywayAfterTenSeconds() {
  Sim sim(TriggerMode::Group);
  sim.controller.toggle(0);
  sim.run(0, 21000, kMoving);
  TEST_ASSERT_EQUAL_UINT32(1, sim.shots.size());
  TEST_ASSERT_UINT32_WITHIN(150, 20150, sim.shots[0]);
}

void testGroupTakesThreePhotosThenStops() {
  Sim sim(TriggerMode::Group);
  sim.controller.toggle(0);
  sim.run(0, 60000, kStill);
  TEST_ASSERT_EQUAL_UINT32(3, sim.shots.size());
  assertShotGapsAtLeast(sim.shots, 2000);
  assertState(TriggerState::Idle, sim.state());
  TEST_ASSERT_TRUE(sim.controller.view(60000).mode == TriggerMode::Group);
}

void testBurstSurvivesLostPreview() {
  Sim sim = simIn(TriggerState::Burst);
  assertState(TriggerState::Burst, sim.state());
  sim.input.previewRunning = false;
  sim.run(12150, 30000, kStill);
  TEST_ASSERT_EQUAL_UINT32(3, sim.shots.size());
}

void testLostPreviewStopsWatching() {
  for (const TriggerState state :
       {TriggerState::Countdown, TriggerState::Watching, TriggerState::Settling}) {
    Sim sim = simIn(state);
    assertState(state, sim.state());
    sim.input.previewRunning = false;
    sim.step(12150, kMoving);
    assertState(TriggerState::Idle, sim.state());
    sim.input.previewRunning = true;
    sim.run(12300, 40000, kMoving);
    assertState(TriggerState::Idle, sim.state());
    TEST_ASSERT_EQUAL_UINT32(0, sim.shots.size());
  }
}

void testLostCameraStopsEveryRunningState() {
  for (const TriggerState state : kRunningStates) {
    Sim sim = simIn(state);
    assertState(state, sim.state());
    sim.input.cameraReady = false;
    TEST_ASSERT_FALSE(sim.step(12150, kMoving));
    assertState(TriggerState::Idle, sim.state());
  }
}

void testStartingGivesUpAfterFifteenSeconds() {
  Sim sim(TriggerMode::Motion);
  sim.input.previewRunning = false;
  sim.controller.toggle(0);
  sim.run(0, 14850, kStill);
  assertState(TriggerState::Starting, sim.state());
  sim.run(15000, 15150, kStill);
  assertState(TriggerState::Idle, sim.state());
}

void testTwoFailuresInARowStop() {
  Sim failing(TriggerMode::Motion);
  failing.shotSucceeds = false;
  failing.controller.toggle(0);
  failing.run(0, 60000, kMoving);
  TEST_ASSERT_EQUAL_UINT32(2, failing.shots.size());
  assertShotGapsAtLeast(failing.shots, 3000);
  assertState(TriggerState::Idle, failing.state());

  Sim recovering(TriggerMode::Motion);
  recovering.controller.toggle(0);
  uint32_t nowMs = 0;
  for (const bool success : {false, true, false}) {
    recovering.shotSucceeds = success;
    while (!recovering.step(nowMs, kMoving)) nowMs += kTickMs;
    nowMs += kTickMs;
  }
  TEST_ASSERT_TRUE(recovering.controller.active());
  TEST_ASSERT_EQUAL_UINT8(1, recovering.controller.view(nowMs).photosTaken);
}

void testToggleAndCycleStopWithoutALatePhoto() {
  for (const TriggerState state : kRunningStates) {
    Sim toggled = simIn(state);
    const size_t before = toggled.shots.size();
    toggled.controller.toggle(12150);
    TEST_ASSERT_FALSE(toggled.controller.active());
    toggled.run(12150, 42150, kMoving);
    TEST_ASSERT_EQUAL_UINT32(before, toggled.shots.size());

    Sim cycled = simIn(state);
    cycled.controller.cycleMode();
    TEST_ASSERT_FALSE(cycled.controller.active());
    cycled.run(12150, 42150, kMoving);
    TEST_ASSERT_EQUAL_UINT32(before, cycled.shots.size());
  }
}

void testCountdownSurvivesClockWraparound() {
  Sim sim(TriggerMode::Motion);
  const uint32_t start = 0xFFFFFC00u;
  sim.controller.toggle(start);
  sim.run(start, start + 6000, kMoving);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1, sim.shots.size());
  TEST_ASSERT_GREATER_THAN_UINT32(3000, sim.shots[0] - start);
  TEST_ASSERT_LESS_THAN_UINT32(3600, sim.shots[0] - start);
}

void assertLabel(const char* expected, TriggerMode mode, TriggerState state,
                 uint8_t secondsLeft = 0, uint8_t photosTaken = 0) {
  TriggerView view;
  view.mode = mode;
  view.state = state;
  view.secondsLeft = secondsLeft;
  view.photosTaken = photosTaken;
  char label[20];
  rvf::formatTriggerLabel(view, label, sizeof(label));
  TEST_ASSERT_EQUAL_STRING(expected, label);
}

// Measured on a GR III, 2026-12-24: people sitting still peak at 7 cells, a
// person walking through at 250 or more.
void testPeopleSittingStillCountAsStill() {
  constexpr uint16_t kSittingPeak = 7;
  Sim group(TriggerMode::Group);
  group.controller.toggle(0);
  group.run(0, 12000, kSittingPeak);
  TEST_ASSERT_EQUAL_UINT32(1, group.shots.size());

  Sim motion = simIn(TriggerState::Watching);
  motion.run(4650, 60000, 2 * kSittingPeak);
  TEST_ASSERT_EQUAL_UINT32(0, motion.shots.size());
}

// Seen on the GR III: focusing took 3 s, then the preview blanked during the
// exposure and that counted as movement.
void testAPhotoDoesNotTriggerTheNextOne() {
  Sim sim = simIn(TriggerState::Watching);
  sim.captureFinishesAtOnce = false;
  sim.run(4650, 4800, kMoving);
  TEST_ASSERT_EQUAL_UINT32(1, sim.shots.size());
  sim.run(4950, 7950, kStill);  // focusing
  sim.input.captureBusy = true;
  sim.run(8100, 8400, kMoving);  // preview blanks
  sim.input.captureBusy = false;
  ++sim.input.capturesFinished;
  sim.run(8550, 10950, kMoving);  // preview recovers
  sim.run(11100, 20000, kStill);
  TEST_ASSERT_EQUAL_UINT32(1, sim.shots.size());
}

void testPendingPhotoBlocksTheNextUntilItTimesOut() {
  Sim sim = simIn(TriggerState::Watching);
  sim.captureFinishesAtOnce = false;
  sim.run(4650, 12600, kMoving);
  TEST_ASSERT_EQUAL_UINT32(1, sim.shots.size());
  sim.run(12750, 14000, kMoving);  // 8 s without word from the camera
  TEST_ASSERT_EQUAL_UINT32(2, sim.shots.size());
}

void testLabels() {
  assertLabel("", TriggerMode::Manual, TriggerState::Idle);
  assertLabel("MOTION", TriggerMode::Motion, TriggerState::Idle);
  assertLabel("GROUP", TriggerMode::Group, TriggerState::Idle);
  assertLabel("STARTING", TriggerMode::Motion, TriggerState::Starting);
  assertLabel("ARMED IN 3", TriggerMode::Motion, TriggerState::Countdown, 3);
  assertLabel("ARMED 12/50", TriggerMode::Motion, TriggerState::Watching, 0, 12);
  assertLabel("PHOTO IN 7", TriggerMode::Group, TriggerState::Countdown, 7);
  assertLabel("HOLD STILL", TriggerMode::Group, TriggerState::Settling);
  assertLabel("PHOTO 2/3", TriggerMode::Group, TriggerState::Burst, 0, 1);

  Sim sim(TriggerMode::Motion);
  sim.controller.toggle(0);
  sim.step(0, kStill);
  TEST_ASSERT_EQUAL_UINT8(3, sim.controller.view(1).secondsLeft);
  TEST_ASSERT_EQUAL_UINT8(1, sim.controller.view(2999).secondsLeft);
}

}  // namespace

int main() {
  UNITY_BEGIN();
  RUN_TEST(testFirstFrameIsNotAReading);
  RUN_TEST(testStillSceneHasNoChange);
  RUN_TEST(testMovingBlockChangesItsCells);
  RUN_TEST(testBrightnessShiftIsIgnored);
  RUN_TEST(testBlockIsSeenDuringBrightnessShift);
  RUN_TEST(testGapRestartsTheComparison);
  RUN_TEST(testResetRestartsTheComparison);
  RUN_TEST(testBadInputIsNotAReading);
  RUN_TEST(testStartsInManualAndCycles);
  RUN_TEST(testManualNeverShoots);
  RUN_TEST(testMotionWaitsBeforeWatching);
  RUN_TEST(testMotionNeedsTwoMovingReadings);
  RUN_TEST(testMotionKeepsThreeSecondsBetweenShots);
  RUN_TEST(testMotionStopsAfterFiftyPhotos);
  RUN_TEST(testStillSceneNeverShoots);
  RUN_TEST(testBusyCameraIsNotAsked);
  RUN_TEST(testGroupWaitsForStillness);
  RUN_TEST(testGroupShootsAnywayAfterTenSeconds);
  RUN_TEST(testGroupTakesThreePhotosThenStops);
  RUN_TEST(testBurstSurvivesLostPreview);
  RUN_TEST(testLostPreviewStopsWatching);
  RUN_TEST(testLostCameraStopsEveryRunningState);
  RUN_TEST(testStartingGivesUpAfterFifteenSeconds);
  RUN_TEST(testTwoFailuresInARowStop);
  RUN_TEST(testToggleAndCycleStopWithoutALatePhoto);
  RUN_TEST(testCountdownSurvivesClockWraparound);
  RUN_TEST(testPeopleSittingStillCountAsStill);
  RUN_TEST(testAPhotoDoesNotTriggerTheNextOne);
  RUN_TEST(testPendingPhotoBlocksTheNextUntilItTimesOut);
  RUN_TEST(testLabels);
  return UNITY_END();
}
