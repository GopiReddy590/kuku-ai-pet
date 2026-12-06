// Checks the countdown timer. Build with any C++ compiler:  c++ -std=c++17 timer_test.cc && ./a.out
#include <cassert>
#include <cstdio>

#include "../timer.h"

int main() {
    using kuku::Timer;
    Timer timer;
    assert(timer.state() == Timer::State::kIdle && timer.RemainingSeconds(0) == 0);
    timer.Start(0);  // nothing set yet
    assert(timer.state() == Timer::State::kIdle);
    const auto v0 = timer.version();
    timer.Add(60, 0);
    timer.Add(300, 0);
    assert(timer.version() != v0);
    assert(timer.RemainingSeconds(0) == 360);
    timer.Start(1000);
    assert(timer.state() == Timer::State::kRunning && timer.RemainingSeconds(1000) == 360);
    assert(timer.RemainingSeconds(1001) == 360);  // rounded up
    assert(timer.RemainingSeconds(31000) == 330);
    assert(!timer.Update(100000));
    const auto v1 = timer.version();
    assert(!timer.Update(100001) && timer.version() == v1);  // counting down is not a change
    timer.Add(60, 31000);  // extends while running
    assert(timer.RemainingSeconds(31000) == 390);
    timer.Pause(61000);
    assert(timer.state() == Timer::State::kPaused && timer.RemainingSeconds(500000) == 360);
    timer.Start(70000);
    assert(timer.RemainingSeconds(70000) == 360 && !timer.Update(70000 + 359999));
    assert(timer.Update(70000 + 360000));
    assert(!timer.Update(70000 + 360001));  // reported once
    assert(timer.state() == Timer::State::kDone && timer.RemainingSeconds(999999999) == 0);
    timer.Add(60, 0);  // a new time after one finished starts fresh
    assert(timer.state() == Timer::State::kIdle && timer.RemainingSeconds(0) == 60);
    timer.Reset();
    assert(timer.RemainingSeconds(0) == 0);
    // Capped at 99 minutes.
    for (int i = 0; i < 20; ++i) timer.Add(600, 0);
    assert(timer.RemainingSeconds(0) == Timer::kMaxSeconds);
    timer.Start(0);
    timer.Add(600, 0);
    assert(timer.RemainingSeconds(0) == Timer::kMaxSeconds);
    std::puts("timer checks passed");
    return 0;
}
