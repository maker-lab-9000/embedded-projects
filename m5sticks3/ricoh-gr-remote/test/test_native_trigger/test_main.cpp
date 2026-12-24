#include <cstdint>
#include <vector>

#include <unity.h>

#include "trigger/MotionDetector.h"

void setUp(void) {}
void tearDown(void) {}

namespace {

using rvf::MotionDetector;
using rvf::MotionReading;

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
  return UNITY_END();
}
