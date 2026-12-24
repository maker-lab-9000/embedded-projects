#include "MotionDetector.h"

#include <algorithm>
#include <cstdlib>

namespace rvf {

MotionReading MotionDetector::update(const uint16_t* pixels, int width, int height, uint32_t nowMs) {
    MotionReading reading;
    if (pixels == nullptr || width < kGridWidth || height < kGridHeight) {
        return reading;
    }

    Grid current;
    shrink(pixels, width, height, current);

    if (_hasPrevious && nowMs - _previousAtMs <= kMaxGapMs) {
        std::array<int16_t, kCellCount> diffs;
        for (int i = 0; i < kCellCount; ++i) {
            diffs[i] = static_cast<int16_t>(current[i] - _previous[i]);
        }
        // The median is the exposure change: unlike the mean, a large moving
        // object barely affects it.
        std::array<int16_t, kCellCount> sorted = diffs;
        std::nth_element(sorted.begin(), sorted.begin() + kCellCount / 2, sorted.end());
        const int shift = sorted[kCellCount / 2];

        reading.valid = true;
        for (const int16_t diff : diffs) {
            if (std::abs(diff - shift) > kCellDelta) ++reading.changedCells;
        }
    }

    _previous = current;
    _previousAtMs = nowMs;
    _hasPrevious = true;
    return reading;
}

void MotionDetector::shrink(const uint16_t* pixels, int width, int height, Grid& out) {
    for (int gridY = 0; gridY < kGridHeight; ++gridY) {
        const int top = gridY * height / kGridHeight;
        const int bottom = (gridY + 1) * height / kGridHeight;
        for (int gridX = 0; gridX < kGridWidth; ++gridX) {
            const int left = gridX * width / kGridWidth;
            const int right = (gridX + 1) * width / kGridWidth;
            uint32_t sum = 0;
            for (int y = top; y < bottom; ++y) {
                const uint16_t* row = pixels + y * width;
                for (int x = left; x < right; ++x) {
                    const uint16_t pixel = static_cast<uint16_t>((row[x] << 8) | (row[x] >> 8));
                    const uint32_t red = (pixel >> 11) << 3;
                    const uint32_t green = ((pixel >> 5) & 0x3F) << 2;
                    const uint32_t blue = (pixel & 0x1F) << 3;
                    sum += (77 * red + 150 * green + 29 * blue) >> 8;
                }
            }
            out[gridY * kGridWidth + gridX] =
                static_cast<uint8_t>(sum / static_cast<uint32_t>((bottom - top) * (right - left)));
        }
    }
}

}  // namespace rvf
