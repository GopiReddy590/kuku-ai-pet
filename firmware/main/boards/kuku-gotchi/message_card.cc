#include "message_card.h"

#include <algorithm>
#include <cstdlib>

namespace kuku {
namespace {
constexpr uint32_t kBackground = 0x0B1026;
constexpr uint32_t kAccent = 0x28BCFF;
constexpr uint32_t kText = 0xFFFFFF;
constexpr uint32_t kMuted = 0xA8A4CC;
constexpr int kSide = 22;  // clear of the rounded corners (see safe_area.h)
constexpr int kHeader = 36;
constexpr int kBottom = 16;
}  // namespace

void MessageCard::Create(lv_obj_t* parent, int width, int height, const lv_font_t* font) {
    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, width, height);
    lv_obj_set_style_bg_color(root_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    // A tap closes; dragging up or down moves a long message.
    lv_obj_add_event_cb(
        root_,
        [](lv_event_t* event) {
            auto* self = static_cast<MessageCard*>(lv_event_get_user_data(event));
            const lv_event_code_t code = lv_event_get_code(event);
            if (code == LV_EVENT_PRESSED) {
                self->touching_ = true;
                self->travel_ = 0;
            } else if (code == LV_EVENT_PRESSING) {
                lv_indev_t* input = lv_indev_active();
                if (input == nullptr) return;
                lv_point_t vector;
                lv_indev_get_vect(input, &vector);
                const int dy = static_cast<int>(vector.y), dx = static_cast<int>(vector.x);
                self->travel_ += std::abs(dy) + std::abs(dx);
                if (self->range_ > 0 && dy != 0) {
                    self->offset_ = std::min(self->range_, std::max(0, self->offset_ - dy));
                    self->pause_ms_ = kPauseAfterTouchMs;
                    self->Place();
                }
            } else if (code == LV_EVENT_RELEASED) {
                self->touching_ = false;
            } else if (code == LV_EVENT_CLICKED && self->travel_ < 12) {
                self->Close();
            }
        },
        LV_EVENT_ALL, this);

    lv_obj_t* title = lv_label_create(root_);
    lv_label_set_text(title, LV_SYMBOL_ENVELOPE "  Message");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(kAccent), 0);
    lv_obj_set_pos(title, kSide, 16);
    lv_obj_t* hint = lv_label_create(root_);
    lv_label_set_text(hint, "Tap to close");
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(kMuted), 0);
    lv_obj_align(hint, LV_ALIGN_TOP_RIGHT, -kSide, 16);

    // A thin line under the header, like the panel's.
    lv_obj_t* rule = lv_obj_create(root_);
    lv_obj_remove_style_all(rule);
    lv_obj_remove_flag(rule, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(rule, kSide, kHeader - 3);
    lv_obj_set_size(rule, width - 2 * kSide, 1);
    lv_obj_set_style_bg_color(rule, lv_color_hex(0x252E57), 0);
    lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);

    width_ = width;
    window_height_ = height - kHeader - kBottom;
    window_ = lv_obj_create(root_);
    lv_obj_remove_style_all(window_);
    lv_obj_set_pos(window_, kSide, kHeader);
    lv_obj_set_size(window_, width - 2 * kSide, window_height_);
    lv_obj_remove_flag(window_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(window_, LV_OBJ_FLAG_CLICKABLE);  // taps reach the card

    bar_ = lv_obj_create(root_);
    lv_obj_remove_style_all(bar_);
    lv_obj_remove_flag(bar_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(bar_, lv_color_hex(kAccent), 0);
    lv_obj_set_style_bg_opa(bar_, LV_OPA_70, 0);
    lv_obj_set_style_radius(bar_, 2, 0);
    lv_obj_add_flag(bar_, LV_OBJ_FLAG_HIDDEN);
    text_ = lv_label_create(window_);
    lv_label_set_long_mode(text_, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(text_, width - 2 * kSide);
    lv_obj_set_style_text_font(text_, font, 0);
    lv_obj_set_style_text_color(text_, lv_color_hex(kText), 0);
    lv_obj_set_style_text_align(text_, LV_TEXT_ALIGN_CENTER, 0);

    timer_ = lv_timer_create(
        [](lv_timer_t* timer) { static_cast<MessageCard*>(lv_timer_get_user_data(timer))->Step(); }, kStepMs, this);
    lv_timer_pause(timer_);
}

void MessageCard::Show(const std::string& text) {
    if (root_ == nullptr) return;
    open_ = true;
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(text_, text.c_str());
    lv_obj_update_layout(text_);
    const int text_height = lv_obj_get_height(text_);
    range_ = text_height > window_height_ ? text_height - window_height_ : 0;
    top_ = range_ == 0 ? (window_height_ - text_height) / 2 : 0;
    offset_ = 0;
    held_ms_ = 0;
    pause_ms_ = 0;
    travel_ = 0;
    touching_ = false;
    Place();
    if (range_ > 0) {
        lv_timer_reset(timer_);
        lv_timer_resume(timer_);
    } else {
        lv_timer_pause(timer_);
    }
}

void MessageCard::Close() {
    if (!open_) return;
    open_ = false;
    lv_timer_pause(timer_);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
}

void MessageCard::Step() {
    if (touching_) return;
    if (pause_ms_ > 0) {
        pause_ms_ -= kStepMs;
        return;
    }
    if (offset_ == 0 && held_ms_ < kHoldTopMs) {
        held_ms_ += kStepMs;
        return;
    }
    if (offset_ < range_) {
        offset_ = std::min(range_, offset_ + kPixelsPerStep);
        held_ms_ = 0;
        Place();
        return;
    }
    held_ms_ += kStepMs;
    if (held_ms_ >= kHoldBottomMs) {
        offset_ = 0;
        held_ms_ = 0;
        Place();
    }
}

void MessageCard::Place() {
    lv_obj_set_pos(text_, 0, top_ - offset_);
    if (bar_ == nullptr) return;
    if (range_ <= 0) {
        lv_obj_add_flag(bar_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    // A thin marker on the right: its size is how much of the message is on screen.
    const int total = window_height_ + range_;
    const int length = std::max(16, window_height_ * window_height_ / total);
    const int y = kHeader + (window_height_ - length) * offset_ / range_;
    lv_obj_remove_flag(bar_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(bar_, 4, length);
    lv_obj_set_pos(bar_, width_ - 10, y);
}

}  // namespace kuku
