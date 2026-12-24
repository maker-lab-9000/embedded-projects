#pragma once

#include <array>
#include <cstdint>

namespace rvf {

struct MotionReading {
    bool valid = false;         // false for the first frame after a reset or gap
    uint16_t changedCells = 0;  // 0..MotionDetector::kCellCount
};

// Compares consecutive preview frames on a coarse brightness grid. Pixels are
// RGB565 big-endian, as JpegDecoder outputs them.
class MotionDetector {
public:
    static constexpr int kGridWidth = 24;
    static constexpr int kGridHeight = 16;
    static constexpr int kCellCount = kGridWidth * kGridHeight;
    static constexpr int kCellDelta = 12;  // brightness steps out of 255
    static constexpr uint32_t kMaxGapMs = 1000;

    MotionReading update(const uint16_t* pixels, int width, int height, uint32_t nowMs);
    void reset() { _hasPrevious = false; }

private:
    using Grid = std::array<uint8_t, kCellCount>;

    static void shrink(const uint16_t* pixels, int width, int height, Grid& out);

    Grid _previous{};
    uint32_t _previousAtMs = 0;
    bool _hasPrevious = false;
};

}  // namespace rvf
