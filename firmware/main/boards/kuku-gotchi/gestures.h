// Touch and motion recognition. No hardware calls, so it can be tested on a computer
// (see tests/gestures_test.cc).
#pragma once

#include <cstdint>
#include <cstdlib>

namespace kuku {

enum class Touch { kNone, kTap, kStroke, kPoke };

// Feed one sample per poll. A tap is short and still, a stroke slides across the
// screen, and a poke is held still. Stroke and poke are reported while the finger is
// still down so the face reacts at once.
class TouchTracker {
public:
    static constexpr int kMoveThreshold = 40;  // panel pixels
    static constexpr int64_t kTapMs = 500;
    static constexpr int64_t kPokeMs = 700;

    Touch Update(bool pressed, int x, int y, int64_t now_ms) {
        if (pressed) {
            if (!down_) {
                down_ = true;
                reported_ = false;
                start_x_ = x;
                start_y_ = y;
                start_ms_ = now_ms;
                travel_ = 0;
                return Touch::kNone;
            }
            const int moved = std::abs(x - start_x_) + std::abs(y - start_y_);
            if (moved > travel_) travel_ = moved;
            if (!reported_ && travel_ >= kMoveThreshold) {
                reported_ = true;
                return Touch::kStroke;
            }
            if (!reported_ && now_ms - start_ms_ >= kPokeMs) {
                reported_ = true;
                return Touch::kPoke;
            }
            return Touch::kNone;
        }
        if (!down_) return Touch::kNone;
        down_ = false;
        return !reported_ && now_ms - start_ms_ < kTapMs ? Touch::kTap : Touch::kNone;
    }

private:
    bool down_ = false;
    bool reported_ = false;
    int start_x_ = 0;
    int start_y_ = 0;
    int travel_ = 0;
    int64_t start_ms_ = 0;
};

// Notices that someone has finished speaking: speech was heard, then a pause. Feed the
// microphone's speech detector and loudness once per poll; true once, when it is time to
// send. The detector also calls room noise speech, so sound well below the talker's own
// voice counts as quiet, and so do very short bursts.
class SpeechEnd {
public:
    static constexpr int64_t kSettleMs = 500;     // the beep and the end of the wake word
    static constexpr int64_t kMinSpeechMs = 400;  // less than this is a cough or a knock
    static constexpr int64_t kBurstMs = 120;      // shorter sounds do not interrupt a pause
    static constexpr int64_t kPauseMs = 1500;     // quiet that ends a turn
    static constexpr float kBackgroundDb = 14;    // this far below the voice is background
    static constexpr float kFadeDbPerSecond = 1;  // lets a softer voice take over slowly

    bool Update(bool listening, bool detected, float level_db, int64_t now_ms) {
        if (!listening) {
            active_ = false;
            return false;
        }
        if (!active_) {
            active_ = true;
            sent_ = false;
            start_ms_ = last_ms_ = now_ms;
            spoken_ms_ = burst_ms_ = 0;
            quiet_since_ms_ = now_ms;
            level_ = voice_ = kSilentDb;
        }
        // A late poll must not count as a long stretch of speech.
        const int64_t step = now_ms - last_ms_ < 100 ? now_ms - last_ms_ : 100;
        last_ms_ = now_ms;
        if (now_ms - start_ms_ < kSettleMs) {
            quiet_since_ms_ = now_ms;
            return false;
        }
        // Smoothed over about 100 ms, so a single click barely moves it.
        level_ = level_ <= kSilentDb ? level_db : level_ + (level_db - level_) * step / (step + 100.0f);
        voice_ -= kFadeDbPerSecond * step / 1000.0f;
        const bool speech = detected && level_db >= voice_ - kBackgroundDb;
        if (speech) {
            burst_ms_ += step;
            if (burst_ms_ >= kBurstMs) {
                // The whole burst counts, including the part before it was long enough.
                spoken_ms_ += burst_ms_ - step < kBurstMs ? burst_ms_ : step;
                quiet_since_ms_ = now_ms;
                if (level_ > voice_) voice_ = level_;
                return false;
            }
        } else {
            burst_ms_ = 0;
        }
        if (sent_ || spoken_ms_ < kMinSpeechMs || now_ms - quiet_since_ms_ < kPauseMs) return false;
        sent_ = true;
        return true;
    }

    // For the log: how loud the talker has been, and for how long speech was heard.
    float voice_db() const { return voice_; }
    int64_t spoken_ms() const { return spoken_ms_; }

private:
    static constexpr float kSilentDb = -120;
    bool active_ = false;
    bool sent_ = false;
    int64_t start_ms_ = 0;
    int64_t last_ms_ = 0;
    int64_t spoken_ms_ = 0;
    int64_t burst_ms_ = 0;
    int64_t quiet_since_ms_ = 0;
    float level_ = kSilentDb;
    float voice_ = kSilentDb;
};

struct Acceleration {
    int x, y, z;  // thousandths of gravity
};

enum class Motion { kNone, kShake, kPickUp, kFaceDown, kFaceUp };

// Which sensor axis points out of the screen, and how the other two map to the eyes.
// These depend on how the sensor is mounted.
struct MotionAxes {
    int screen_axis;  // 0 = x, 1 = y, 2 = z
    int screen_sign;  // +1 if that axis reads positive with the screen facing up
    int look_x_axis, look_x_sign;
    int look_y_axis, look_y_sign;
};

class MotionTracker {
public:
    static constexpr int kJolt = 900;        // change between samples that counts as a jolt
    static constexpr int kShakeJolts = 4;    // jolts within the window make a shake
    static constexpr int64_t kShakeWindowMs = 700;
    static constexpr int64_t kShakeRestMs = 3000;
    static constexpr int kStill = 70;        // below this the unit is resting
    static constexpr int kLifted = 180;      // above this a resting unit was picked up
    static constexpr int64_t kStillMs = 10000;
    static constexpr int kFaceDown = 750;
    static constexpr int64_t kFaceDownMs = 1500;

    explicit MotionTracker(const MotionAxes& axes) : axes_(axes) {}

    Motion Update(const Acceleration& a, int64_t now_ms) {
        const int values[3] = {a.x, a.y, a.z};
        if (!started_) {
            started_ = true;
            for (int i = 0; i < 3; ++i) {
                previous_[i] = values[i];
                smooth_[i] = rest_[i] = values[i] * kScale;
            }
            quiet_since_ms_ = now_ms;
            return Motion::kNone;
        }
        int change = 0;
        for (int i = 0; i < 3; ++i) {
            change += std::abs(values[i] - previous_[i]);
            previous_[i] = values[i];
            smooth_[i] += (values[i] * kScale - smooth_[i]) / 4;
            rest_[i] += (values[i] * kScale - rest_[i]) / 256;
        }

        const bool resting_long = now_ms - quiet_since_ms_ >= kStillMs;
        if (change >= kStill) quiet_since_ms_ = now_ms;

        if (change >= kJolt) {
            if (jolts_ == 0 || now_ms - first_jolt_ms_ > kShakeWindowMs) {
                jolts_ = 0;
                first_jolt_ms_ = now_ms;
            }
            if (++jolts_ >= kShakeJolts && now_ms >= next_shake_ms_) {
                jolts_ = 0;
                next_shake_ms_ = now_ms + kShakeRestMs;
                return Motion::kShake;
            }
        }

        const int facing = smooth_[axes_.screen_axis] / kScale * axes_.screen_sign;
        if (facing <= -kFaceDown) {
            if (down_since_ms_ == 0) down_since_ms_ = now_ms;
            if (!face_down_ && now_ms - down_since_ms_ >= kFaceDownMs) {
                face_down_ = true;
                return Motion::kFaceDown;
            }
        } else {
            down_since_ms_ = 0;
            if (face_down_ && facing > -kFaceDown / 2) {
                face_down_ = false;
                return Motion::kFaceUp;
            }
        }

        if (resting_long && change >= kLifted && !face_down_) return Motion::kPickUp;
        return Motion::kNone;
    }

    // Where the eyes should look, -100 to 100: follows a recent tilt, then recentres.
    void Look(int& x, int& y) const {
        x = Lean(axes_.look_x_axis, axes_.look_x_sign);
        y = Lean(axes_.look_y_axis, axes_.look_y_sign);
    }

    bool face_down() const { return face_down_; }

private:
    static constexpr int kScale = 256;

    int Lean(int axis, int sign) const {
        int lean = (smooth_[axis] - rest_[axis]) / kScale * sign / 4;  // 400 mg is full
        return lean > 100 ? 100 : lean < -100 ? -100 : lean;
    }

    MotionAxes axes_;
    bool started_ = false;
    bool face_down_ = false;
    int previous_[3] = {};
    int smooth_[3] = {};
    int rest_[3] = {};
    int jolts_ = 0;
    int64_t first_jolt_ms_ = 0;
    int64_t next_shake_ms_ = 0;
    int64_t quiet_since_ms_ = 0;
    int64_t down_since_ms_ = 0;
};

}  // namespace kuku
