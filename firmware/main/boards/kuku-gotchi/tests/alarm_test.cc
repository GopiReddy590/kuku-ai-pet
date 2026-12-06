// Checks the alarm clock. Build with any C++ compiler:  c++ -std=c++17 alarm_test.cc && ./a.out
#include <cassert>
#include <cstdio>

#include "../alarm.h"

int main() {
    using kuku::AlarmClock;
    using Mode = AlarmClock::Mode;
    AlarmClock alarms;
    for (int i = 0; i < 3; ++i) assert(alarms.Get(i).mode == Mode::kOff);
    assert(alarms.Check(100, 7 * 60) == -1);  // off by default

    alarms.Set(0, 7 * 60 + 30, Mode::kDaily);
    alarms.Set(1, 8 * 60, Mode::kOnce);
    assert(alarms.Check(100, 7 * 60 + 29) == -1);
    assert(alarms.Check(100, 7 * 60 + 30) == 0);
    assert(alarms.Check(100, 7 * 60 + 30) == -1);  // only once in its minute
    assert(alarms.Check(101, 7 * 60 + 30) == 0);   // daily comes back
    assert(alarms.Check(101, 8 * 60) == 1);
    assert(alarms.Get(1).mode == Mode::kOff);      // once switches off
    assert(alarms.Check(102, 8 * 60) == -1);

    // Two alarms in the same minute ring one after the other.
    alarms.Set(0, 600, Mode::kDaily);
    alarms.Set(2, 600, Mode::kDaily);
    assert(alarms.Check(5, 600) == 0);
    assert(alarms.Check(5, 600) == 2);
    assert(alarms.Check(5, 600) == -1);

    // Editing.
    alarms.Set(0, 23 * 60 + 55, Mode::kOff);
    alarms.Step(0, 10);
    assert(alarms.Get(0).minute == 5);  // wraps past midnight
    alarms.Step(0, -10);
    assert(alarms.Get(0).minute == 23 * 60 + 55);
    alarms.CycleMode(0);
    assert(alarms.Get(0).mode == Mode::kOnce);
    alarms.CycleMode(0);
    alarms.CycleMode(0);
    assert(alarms.Get(0).mode == Mode::kOff);
    alarms.Set(9, 0, Mode::kDaily);  // out of range is ignored
    alarms.Set(0, 5000, Mode::kDaily);
    assert(alarms.Get(0).mode == Mode::kOff);

    // Saving and loading.
    alarms.Set(0, 425, Mode::kDaily);
    alarms.Set(1, 0, Mode::kOnce);
    alarms.Set(2, 1439, Mode::kOff);
    const std::string saved = alarms.Serialize();
    assert(saved == "425,2;0,1;1439,0");
    AlarmClock other;
    assert(other.Load(saved) && other.Serialize() == saved);
    for (const char* bad : {"", "1,2", "1,2;3,4", "1,2;3,1;4,0;5,0", "1,9;2,0;3,0", "2000,1;2,0;3,0", "a,b;c,d;e,f", "1,0;2,0;3,0x"}) {
        AlarmClock untouched;
        assert(!untouched.Load(bad) && untouched.Serialize() == "420,0;420,0;420,0");
    }
    assert(AlarmClock::TimeText(425) == "07:05");
    std::puts("alarm checks passed");
    return 0;
}
