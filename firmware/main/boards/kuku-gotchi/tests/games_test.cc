// Checks the rules of the offline toys. Build with any C++ compiler:  c++ -std=c++17 games_test.cc && ./a.out
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../games.h"

using namespace kuku;

static float Length(const Vec2& v) { return std::sqrt(v.x * v.x + v.y * v.y); }

int main() {
    // Dino: it waits for the first tap, jumps, collides, and restarts.
    DinoRun dino;
    dino.Reset(1);
    for (int i = 0; i < 60; ++i) dino.Step(1.0f / 30);
    assert(dino.alive() && dino.obstacle_count() == 0 && dino.score() == 0);  // not started
    dino.Tap(1);
    dino.Step(1.0f / 30);
    assert(dino.height() > 0);
    for (int i = 0; i < 40; ++i) dino.Step(1.0f / 30);
    assert(dino.height() == 0);
    // Standing still, it eventually hits a cactus.
    bool died = false;
    for (int i = 0; i < 30 * 30 && !died; ++i) { dino.Step(1.0f / 30); died = !dino.alive(); }
    assert(died);
    const int final_score = dino.score();
    dino.Step(1.0f / 30);
    assert(dino.score() == final_score);
    dino.Tap(2);
    assert(dino.alive() && dino.score() == 0);
    // A player who jumps when a cactus is near survives a long time and scores.
    dino.Reset(5);
    dino.Tap(5);
    int jumps = 0;
    for (int i = 0; i < 30 * 60 && dino.alive(); ++i) {
        for (int k = 0; k < dino.obstacle_count(); ++k) {
            const auto& o = dino.obstacle(k);
            const float gap = o.x - (DinoRun::kDinoX + DinoRun::kDinoWidth);
            if (gap > 0 && gap < 42 && dino.height() == 0) { dino.Tap(5); ++jumps; }
        }
        dino.Step(1.0f / 30);
    }
    assert(dino.alive() && jumps > 5 && dino.score() > 50);
    std::puts("games checks passed");
    return 0;
}
