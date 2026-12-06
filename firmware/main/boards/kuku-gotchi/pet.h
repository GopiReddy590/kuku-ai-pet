// The pet's need for fun, 0 to 100 (100 is best). It runs down slowly with time; playing and patting
// fill it up. Keeps no clock of its own, so it can be tested on a computer (tests/pet_test.cc).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

namespace kuku {

class Pet {
public:
    static constexpr int64_t kFunMs = 120 * 1000;  // one point of fun lost
    static constexpr int kLow = 25;                // below this the pet is bored and asks for care
    static constexpr int kVeryLow = 10;            // below this it is sad

    enum class Mood { kHappy, kBored, kSad };

    int fun() const { std::lock_guard<std::mutex> lock(mutex_); return fun_; }
    uint32_t version() const { std::lock_guard<std::mutex> lock(mutex_); return version_; }

    Mood mood() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return fun_ < kVeryLow ? Mood::kSad : fun_ < kLow ? Mood::kBored : Mood::kHappy;
    }
    static const char* MoodText(Mood mood) {
        switch (mood) {
            case Mood::kBored: return "Bored";
            case Mood::kSad: return "Sad";
            default: return "Happy";
        }
    }

    // Moves the need on to `now_ms`. True when the value changed.
    bool Update(int64_t now_ms) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (last_ms_ == 0) last_ms_ = now_ms;
        fun_rest_ += now_ms - last_ms_;
        last_ms_ = now_ms;
        const int64_t lost = fun_rest_ / kFunMs;
        fun_rest_ %= kFunMs;
        if (lost <= 0 || fun_ == 0) return false;
        fun_ = static_cast<int>(std::max<int64_t>(0, fun_ - lost));
        ++version_;
        return true;
    }
    void Play() { Add(30); }
    void Pat() { Add(8); }

    // "fun" for saving. Load also reads the older "food,fun" and ignores anything else.
    std::string Save() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return std::to_string(fun_);
    }
    void Load(const std::string& text) {
        int first = 0, second = 0;
        const int read = std::sscanf(text.c_str(), "%d,%d", &first, &second);
        if (read < 1) return;
        std::lock_guard<std::mutex> lock(mutex_);
        fun_ = std::clamp(read == 2 ? second : first, 0, 100);
        ++version_;
    }

private:
    void Add(int amount) {
        std::lock_guard<std::mutex> lock(mutex_);
        fun_ = std::min(100, fun_ + amount);
        ++version_;
    }

    mutable std::mutex mutex_;
    int fun_ = 80;
    int64_t last_ms_ = 0;
    int64_t fun_rest_ = 0;
    uint32_t version_ = 1;
};

}  // namespace kuku
