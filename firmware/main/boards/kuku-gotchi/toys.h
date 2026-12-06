// The offline toys, drawn with LVGL on top of the rules in games.h. Each fills the area below the
// widget header.  They need no tilt and no network.
#pragma once

#include <lvgl.h>

#include <cstdint>
#include <functional>

#include "games.h"

namespace kuku {

class DinoToy {
public:
    // `best_changed` is called with the new best score when a run beats it.
    void Create(lv_obj_t* parent, int width, int height, int best, std::function<void(int)> best_changed);
    void Open();
    void Close();
    lv_obj_t* root() const { return root_; }

private:
    void Step();
    void Draw();
    lv_obj_t* root_ = nullptr;
    lv_obj_t* dino_ = nullptr;
    lv_obj_t* eye_ = nullptr;
    lv_obj_t* cacti_[DinoRun::kMaxObstacles] = {};
    lv_obj_t* score_ = nullptr;
    lv_obj_t* hint_ = nullptr;
    lv_timer_t* timer_ = nullptr;
    std::function<void(int)> best_changed_;
    DinoRun run_;
    int best_ = 0;
    int left_ = 0;
    int ground_ = 0;
    int64_t last_ms_ = 0;
    bool was_alive_ = true;
};

}  // namespace kuku
