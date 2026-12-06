// The screen is a rectangle with rounded corners, so things drawn in the corners are cut off.
// Measured on the device on 6 December 2026 with the corner ruler (CONFIG_KUKU_CORNER_TEST): along the edge row only
// 2.25 of the 7 eight-pixel squares showed, which fits a corner radius of about 58 px.
#pragma once

#include <algorithm>
#include <cmath>

namespace kuku {

constexpr int kCornerRadius = 58;

// How far in from the left or right edge the screen starts at row y (0 in the middle of the screen).
inline int CornerInset(int y, int height, int radius = kCornerRadius) {
    int into = 0;
    if (y < radius) into = radius - y;
    else if (y + 1 > height - radius) into = y + 1 - (height - radius);
    if (into <= 0) return 0;
    const double d = std::min(into, radius);
    return static_cast<int>(std::ceil(radius - std::sqrt(radius * radius - d * d)));
}

// The smallest distance from the side edges for something that covers rows top to bottom (inclusive),
// at least `minimum`, with 2 px to spare where a corner matters.
inline int SafeInset(int top, int bottom, int height, int minimum = 8, int radius = kCornerRadius) {
    const int corner = std::max(CornerInset(top, height, radius), CornerInset(bottom, height, radius));
    return std::max(minimum, corner > 0 ? corner + 2 : 0);
}

}  // namespace kuku
