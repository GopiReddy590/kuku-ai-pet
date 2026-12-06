// A countdown timer. It only counts; the screen and the speaker are the caller's business.
// Shared between the screen task and the input task, so every call takes the lock.
#pragma once

#include <algorithm>
#include <cstdint>
#include <mutex>

namespace kuku {

class Timer {
public:
    enum class State { kIdle, kRunning, kPaused, kDone };
    static constexpr int kMaxSeconds = 99 * 60;

    // Adds time. While running it extends the countdown; otherwise it sets the starting length.
    void Add(int seconds, int64_t now_ms) {
        std::lock_guard<std::mutex> lock(mutex_);
        ++version_;
        if (state_ == State::kDone) Clear();
        if (state_ == State::kRunning) {
            end_ms_ += seconds * 1000LL;
            end_ms_ = std::min(end_ms_, now_ms + kMaxSeconds * 1000LL);
        } else {
            remaining_ms_ = std::min<int64_t>(remaining_ms_ + seconds * 1000LL, kMaxSeconds * 1000LL);
            state_ = State::kIdle;
        }
    }

    // Starts, or resumes after a pause. Does nothing with no time set.
    void Start(int64_t now_ms) {
        std::lock_guard<std::mutex> lock(mutex_);
        if ((state_ != State::kIdle && state_ != State::kPaused) || remaining_ms_ <= 0) return;
        end_ms_ = now_ms + remaining_ms_;
        state_ = State::kRunning;
        ++version_;
    }

    void Pause(int64_t now_ms) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != State::kRunning) return;
        remaining_ms_ = std::max<int64_t>(0, end_ms_ - now_ms);
        state_ = State::kPaused;
        ++version_;
    }

    // Stops and forgets the time, also silencing a finished timer.
    void Reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        ++version_;
        Clear();
    }

    // Call regularly. True once, at the moment the countdown reaches zero.
    bool Update(int64_t now_ms) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != State::kRunning || now_ms < end_ms_) return false;
        state_ = State::kDone;
        remaining_ms_ = 0;
        ++version_;
        return true;
    }

    // Changes whenever the timer is started, paused, extended, reset or finishes (not as it counts down).
    uint32_t version() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return version_;
    }

    State state() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return state_;
    }

    // Whole seconds left, rounded up so the display shows 0:01 until the very end.
    int RemainingSeconds(int64_t now_ms) const {
        std::lock_guard<std::mutex> lock(mutex_);
        const int64_t left = state_ == State::kRunning ? std::max<int64_t>(0, end_ms_ - now_ms) : remaining_ms_;
        return static_cast<int>((left + 999) / 1000);
    }

private:
    void Clear() {
        state_ = State::kIdle;
        remaining_ms_ = 0;
        end_ms_ = 0;
    }

    mutable std::mutex mutex_;
    State state_ = State::kIdle;
    int64_t remaining_ms_ = 0;  // while idle or paused
    int64_t end_ms_ = 0;        // while running
    uint32_t version_ = 0;
};

}  // namespace kuku
