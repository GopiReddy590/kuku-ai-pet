#include "toys.h"

#include <esp_heap_caps.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace kuku {
namespace {
constexpr uint32_t kBackground = 0x0B1026;
constexpr uint32_t kLine = 0x3A4580;
constexpr uint32_t kMuted = 0xA8A4CC;
constexpr uint32_t kText = 0xEFEDFF;
constexpr uint32_t kBlue = 0x28BCFF;
constexpr uint32_t kGreen = 0x6DE3A0;
constexpr uint32_t kRed = 0xFF6B6B;
constexpr int kTopMargin = 40;  // the widget header
constexpr int kFrameMs = 25;

lv_obj_t* Area(lv_obj_t* parent, int width, int height) {
    lv_obj_t* area = lv_obj_create(parent);
    lv_obj_remove_style_all(area);
    lv_obj_set_pos(area, 0, 0);
    lv_obj_set_size(area, width, height);
    lv_obj_remove_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(area, LV_OBJ_FLAG_GESTURE_BUBBLE);  // swiping in a game must not change the page
    lv_obj_add_flag(area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(area, LV_OBJ_FLAG_HIDDEN);
    return area;
}

lv_obj_t* Disc(lv_obj_t* parent, int diameter, uint32_t fill, int border = 0, uint32_t border_color = 0) {
    lv_obj_t* disc = lv_obj_create(parent);
    lv_obj_remove_style_all(disc);
    lv_obj_remove_flag(disc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(disc, diameter, diameter);
    lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
    if (fill != 0xFFFFFFFF) {
        lv_obj_set_style_bg_color(disc, lv_color_hex(fill), 0);
        lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
    }
    if (border > 0) {
        lv_obj_set_style_border_width(disc, border, 0);
        lv_obj_set_style_border_color(disc, lv_color_hex(border_color), 0);
    }
    return disc;
}

lv_obj_t* Text(lv_obj_t* parent, uint32_t color) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
    lv_obj_remove_flag(label, LV_OBJ_FLAG_CLICKABLE);
    return label;
}

// Where the finger is, relative to a point inside `area`.
bool Finger(int& x, int& y) {
    lv_indev_t* input = lv_indev_active();
    if (input == nullptr) return false;
    lv_point_t point;
    lv_indev_get_point(input, &point);
    x = point.x;
    y = point.y;
    return true;
}

float DeltaSeconds(int64_t& last_ms) {
    const int64_t now = lv_tick_get();
    float dt = last_ms == 0 ? 0.033f : (now - last_ms) / 1000.0f;
    last_ms = now;
    return dt > 0.1f ? 0.1f : dt;
}
}  // namespace

// ---- Dino -----------------------------------------------------------------------------------------------------

void DinoToy::Create(lv_obj_t* parent, int width, int height, int best, std::function<void(int)> best_changed) {
    best_changed_ = std::move(best_changed);
    best_ = best;
    root_ = Area(parent, width, height);
    left_ = (width - static_cast<int>(DinoRun::kWidth)) / 2;
    ground_ = height - 52;
    lv_obj_t* line = lv_obj_create(root_);
    lv_obj_remove_style_all(line);
    lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(line, left_, ground_);
    lv_obj_set_size(line, static_cast<int>(DinoRun::kWidth), 2);
    lv_obj_set_style_bg_color(line, lv_color_hex(kLine), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    dino_ = lv_obj_create(root_);
    lv_obj_remove_style_all(dino_);
    lv_obj_remove_flag(dino_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(dino_, static_cast<int>(DinoRun::kDinoWidth), static_cast<int>(DinoRun::kDinoHeight));
    lv_obj_set_style_radius(dino_, 5, 0);
    lv_obj_set_style_bg_color(dino_, lv_color_hex(kText), 0);
    lv_obj_set_style_bg_opa(dino_, LV_OPA_COVER, 0);
    eye_ = Disc(root_, 4, kBackground);
    for (auto& cactus : cacti_) {
        cactus = lv_obj_create(root_);
        lv_obj_remove_style_all(cactus);
        lv_obj_remove_flag(cactus, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(cactus, 3, 0);
        lv_obj_set_style_bg_color(cactus, lv_color_hex(kGreen), 0);
        lv_obj_set_style_bg_opa(cactus, LV_OPA_COVER, 0);
        lv_obj_add_flag(cactus, LV_OBJ_FLAG_HIDDEN);
    }
    score_ = Text(root_, kText);
    lv_obj_set_width(score_, width);
    lv_obj_set_style_text_align(score_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(score_, 0, kTopMargin + 14);
    hint_ = Text(root_, kMuted);
    lv_obj_set_width(hint_, width);
    lv_obj_set_style_text_align(hint_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(hint_, 0, ground_ + 14);
    lv_obj_add_event_cb(
        root_,
        [](lv_event_t* event) {
            auto* self = static_cast<DinoToy*>(lv_event_get_user_data(event));
            self->run_.Tap(lv_tick_get());
        },
        LV_EVENT_PRESSED, this);
    run_.Reset(1);
    timer_ = lv_timer_create([](lv_timer_t* timer) { static_cast<DinoToy*>(lv_timer_get_user_data(timer))->Step(); },
                             kFrameMs, this);
    lv_timer_pause(timer_);
}

void DinoToy::Open() {
    if (root_ == nullptr) return;
    run_.Reset(lv_tick_get());
    was_alive_ = true;
    last_ms_ = 0;
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
    Draw();
    lv_timer_resume(timer_);
}

void DinoToy::Close() {
    if (root_ == nullptr) return;
    lv_timer_pause(timer_);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
}

void DinoToy::Step() {
    run_.Step(DeltaSeconds(last_ms_));
    if (was_alive_ && !run_.alive()) {
        was_alive_ = false;
        if (run_.score() > best_) {
            best_ = run_.score();
            if (best_changed_) best_changed_(best_);
        }
    } else if (run_.alive()) {
        was_alive_ = true;
    }
    Draw();
}

void DinoToy::Draw() {
    const int x = left_ + static_cast<int>(DinoRun::kDinoX);
    const int y = ground_ - static_cast<int>(DinoRun::kDinoHeight) - static_cast<int>(run_.height());
    lv_obj_set_pos(dino_, x, y);
    lv_obj_set_pos(eye_, x + 11, y + 4);
    for (int i = 0; i < DinoRun::kMaxObstacles; ++i) {
        if (i >= run_.obstacle_count()) {
            lv_obj_add_flag(cacti_[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const DinoRun::Obstacle& o = run_.obstacle(i);
        lv_obj_remove_flag(cacti_[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(cacti_[i], static_cast<int>(o.width), static_cast<int>(o.height));
        lv_obj_set_pos(cacti_[i], left_ + static_cast<int>(o.x), ground_ - static_cast<int>(o.height));
    }
    char text[48];
    std::snprintf(text, sizeof(text), "Score %d    Best %d", run_.score(), best_);
    lv_label_set_text(score_, text);
    lv_obj_set_style_text_color(score_, lv_color_hex(run_.alive() ? kText : kRed), 0);
    lv_label_set_text(hint_, !run_.alive() ? "Game over. Tap to try again" : !run_.started() ? "Tap to jump" : "");
}



}  // namespace kuku
