// The rules of the offline toys, with no drawing and no hardware, so they can be checked on a computer.
// Distances are in screen pixels, time in seconds, and the y axis points down.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace kuku {

struct Vec2 {
    float x = 0;
    float y = 0;
};

// The jumping-dinosaur game: tap to jump the cacti.
class DinoRun {
public:
    static constexpr int kMaxObstacles = 4;
    static constexpr float kWidth = 240.0f;
    static constexpr float kDinoX = 30.0f;
    static constexpr float kDinoWidth = 18.0f;
    static constexpr float kDinoHeight = 22.0f;
    struct Obstacle {
        float x = 0, width = 0, height = 0;
    };

    void Reset(uint32_t seed) {
        random_ = seed * 2654435761u + 1u;
        count_ = 0;
        height_ = 0;
        lift_ = 0;
        distance_ = 0;
        alive_ = true;
        started_ = false;
        next_gap_ = 110;
    }

    // Tap: jumps, or starts a new run once the last one has ended.
    void Tap(uint32_t seed) {
        if (!alive_) { Reset(seed); started_ = true; return; }
        started_ = true;
        if (height_ <= 0.5f) lift_ = kJump;
    }

    void Step(float dt) {
        if (!alive_ || !started_) return;
        if (height_ > 0 || lift_ > 0) {
            height_ += lift_ * dt;
            lift_ -= kGravity * dt;
            if (height_ <= 0) { height_ = 0; lift_ = 0; }
        }
        const float speed = Speed();
        distance_ += speed * dt;
        for (int i = 0; i < count_; ++i) obstacles_[i].x -= speed * dt;
        while (count_ > 0 && obstacles_[0].x + obstacles_[0].width < 0) {
            for (int i = 1; i < count_; ++i) obstacles_[i - 1] = obstacles_[i];
            --count_;
        }
        const float last_edge = count_ ? obstacles_[count_ - 1].x + obstacles_[count_ - 1].width : -1000.0f;
        if (count_ < kMaxObstacles && last_edge < kWidth - next_gap_) {
            obstacles_[count_++] = {kWidth, 9.0f + Random(8), 16.0f + Random(14)};
            next_gap_ = 100.0f + Random(80) + speed * 0.35f;
        }
        for (int i = 0; i < count_; ++i) {
            const Obstacle& o = obstacles_[i];
            const bool across = o.x < kDinoX + kDinoWidth - 3 && o.x + o.width > kDinoX + 3;
            if (across && height_ < o.height - 2) alive_ = false;
        }
    }

    bool alive() const { return alive_; }
    bool started() const { return started_; }
    int score() const { return static_cast<int>(distance_ / 8); }
    float height() const { return height_; }  // above the ground
    int obstacle_count() const { return count_; }
    const Obstacle& obstacle(int i) const { return obstacles_[i]; }

private:
    static constexpr float kJump = 400.0f;
    static constexpr float kGravity = 1150.0f;

    float Speed() const { return std::min(300.0f, 130.0f + distance_ * 0.04f); }
    float Random(int range) {
        random_ = random_ * 1664525u + 1013904223u;
        return static_cast<float>((random_ >> 10) % range);
    }

    Obstacle obstacles_[kMaxObstacles];
    int count_ = 0;
    float height_ = 0;
    float lift_ = 0;
    float distance_ = 0;
    float next_gap_ = 110;
    uint32_t random_ = 1;
    bool alive_ = true;
    bool started_ = false;
};

}  // namespace kuku
