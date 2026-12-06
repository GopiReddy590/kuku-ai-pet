// Three alarms at a time of day, each off, once or daily. Counting only: the board reads the clock and
// plays the sound. Shared between the screen task, the input task and the website, so every call locks.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>

namespace kuku {

class AlarmClock {
public:
    enum class Mode { kOff = 0, kOnce = 1, kDaily = 2 };
    static constexpr int kSlots = 3;
    static constexpr int kMinutesPerDay = 24 * 60;
    struct Slot {
        int minute = 7 * 60;  // minutes after midnight
        Mode mode = Mode::kOff;
    };

    Slot Get(int slot) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return slot >= 0 && slot < kSlots ? slots_[slot] : Slot{};
    }

    void Set(int slot, int minute, Mode mode) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (slot < 0 || slot >= kSlots || minute < 0 || minute >= kMinutesPerDay) return;
        slots_[slot] = {minute, mode};
        ++version_;
    }

    // Moves the time of day, wrapping round midnight.
    void Step(int slot, int minutes) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (slot < 0 || slot >= kSlots) return;
        slots_[slot].minute = ((slots_[slot].minute + minutes) % kMinutesPerDay + kMinutesPerDay) % kMinutesPerDay;
        ++version_;
    }

    // Off, then once, then daily, then off again.
    void CycleMode(int slot) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (slot < 0 || slot >= kSlots) return;
        slots_[slot].mode = static_cast<Mode>((static_cast<int>(slots_[slot].mode) + 1) % 3);
        ++version_;
    }

    // Call about once a second with the local day number and minute of the day. Returns the slot that
    // should ring now, or -1. Each alarm rings once in its minute; a once alarm then switches itself off.
    int Check(int day, int minute) {
        std::lock_guard<std::mutex> lock(mutex_);
        const int stamp = day * kMinutesPerDay + minute;
        for (int i = 0; i < kSlots; ++i) {
            if (slots_[i].mode == Mode::kOff || slots_[i].minute != minute || fired_[i] == stamp) continue;
            fired_[i] = stamp;
            if (slots_[i].mode == Mode::kOnce) {
                slots_[i].mode = Mode::kOff;
                ++version_;
            }
            return i;
        }
        return -1;
    }

    // Changes whenever a slot changes, so a saved copy can tell it is out of date.
    uint32_t version() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return version_;
    }

    // "420,0;480,2;1200,1" : minute and mode for each slot.
    std::string Serialize() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::string text;
        for (int i = 0; i < kSlots; ++i) {
            if (i) text += ';';
            text += std::to_string(slots_[i].minute) + ',' + std::to_string(static_cast<int>(slots_[i].mode));
        }
        return text;
    }

    // Ignores anything that is not exactly what Serialize writes.
    bool Load(const std::string& text) {
        Slot loaded[kSlots];
        const char* p = text.c_str();
        for (int i = 0; i < kSlots; ++i) {
            char* end = nullptr;
            const long minute = std::strtol(p, &end, 10);
            if (end == p || *end != ',') return false;
            p = end + 1;
            const long mode = std::strtol(p, &end, 10);
            if (end == p || (i < kSlots - 1 ? *end != ';' : *end != '\0')) return false;
            if (minute < 0 || minute >= kMinutesPerDay || mode < 0 || mode > 2) return false;
            loaded[i] = {static_cast<int>(minute), static_cast<Mode>(mode)};
            p = end + (i < kSlots - 1 ? 1 : 0);
        }
        std::lock_guard<std::mutex> lock(mutex_);
        for (int i = 0; i < kSlots; ++i) slots_[i] = loaded[i];
        ++version_;
        return true;
    }

    static std::string TimeText(int minute) {
        const int clamped = minute < 0 ? 0 : minute >= kMinutesPerDay ? kMinutesPerDay - 1 : minute;
        char text[16];
        std::snprintf(text, sizeof(text), "%02d:%02d", clamped / 60, clamped % 60);
        return text;
    }

    // "7:05 AM" for the screen. TimeText stays 24-hour for the website.
    static std::string ClockText(int minute) {
        const int clamped = minute < 0 ? 0 : minute >= kMinutesPerDay ? kMinutesPerDay - 1 : minute;
        const int hour = clamped / 60;
        char text[16];
        std::snprintf(text, sizeof(text), "%d:%02d %s", hour % 12 == 0 ? 12 : hour % 12, clamped % 60, hour < 12 ? "AM" : "PM");
        return text;
    }

private:
    mutable std::mutex mutex_;
    Slot slots_[kSlots];
    int fired_[kSlots] = {-1, -1, -1};
    uint32_t version_ = 0;
};

}  // namespace kuku
