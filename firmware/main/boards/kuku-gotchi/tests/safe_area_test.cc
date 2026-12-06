// Checks the rounded-corner geometry. Build with any C++ compiler:  c++ -std=c++17 safe_area_test.cc && ./a.out
#include <cassert>
#include <cstdio>

#include "../safe_area.h"

int main() {
    using namespace kuku;
    constexpr int kHeight = 240;
    // The measured reading: the edge row (rows 0 to 7) shows from about 38 px in.
    assert(CornerInset(4, kHeight) >= 36 && CornerInset(4, kHeight) <= 40);
    assert(CornerInset(0, kHeight) == kCornerRadius);
    assert(CornerInset(kHeight - 1, kHeight) == kCornerRadius);
    // The middle of the screen has no corner.
    assert(CornerInset(58, kHeight) == 0 && CornerInset(120, kHeight) == 0 && CornerInset(181, kHeight) == 0);
    // Symmetric top and bottom.
    for (int y = 0; y < 60; ++y) assert(CornerInset(y, kHeight) == CornerInset(kHeight - 1 - y, kHeight));
    // Never closer to the edge than asked, never more than the radius.
    for (int y = 0; y < kHeight; ++y) assert(SafeInset(y, y, kHeight) >= 8 && SafeInset(y, y, kHeight) <= kCornerRadius + 2);
    // Every corner of a box placed at its safe inset is on the screen (inside the circle).
    for (int top = 0; top < kHeight - 30; top += 3) {
        const int bottom = top + 30, left = SafeInset(top, bottom, kHeight);
        for (int y : {top, bottom}) {
            const int dy = y < kCornerRadius ? kCornerRadius - y : y > kHeight - kCornerRadius ? y - (kHeight - kCornerRadius) : 0;
            const int dx = left < kCornerRadius && dy > 0 ? kCornerRadius - left : 0;
            assert(dx * dx + dy * dy <= kCornerRadius * kCornerRadius);
        }
    }
    // The values used by the panel.
    std::printf("Top row (6..36): %d px   Title (13..27): %d px   Bottom row (201..233): %d px   Keyboard (86..230): %d px\n",
                SafeInset(6, 36, kHeight), SafeInset(13, 27, kHeight, 12), SafeInset(201, 233, kHeight), SafeInset(86, 230, kHeight));
    std::puts("safe area checks passed");
    return 0;
}
