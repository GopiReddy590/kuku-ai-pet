// A message sent from the website, in large letters over the face. A long one scrolls
// by itself and starts again, and can be dragged with a finger. A tap closes it. Depends on LVGL only;
// tests/message_card_test.cc drives it on a computer.
#pragma once

#include <lvgl.h>

#include <string>

namespace kuku {

class MessageCard {
public:
    static constexpr int kStepMs = 40;           // two pixels per step: 50 pixels a second
    static constexpr int kPixelsPerStep = 2;
    static constexpr int kPauseAfterTouchMs = 3000;  // the reader dragged it: wait before moving on
    static constexpr int kHoldTopMs = 2500;      // time to start reading
    static constexpr int kHoldBottomMs = 3500;   // time to finish before it starts again

    // `font` draws the message. The card is hidden until Show is called.
    void Create(lv_obj_t* parent, int width, int height, const lv_font_t* font);
    // Replaces any message already shown. Call with the screen locked.
    void Show(const std::string& text);
    void Close();
    bool IsOpen() const { return open_; }

    // How far the text can move, 0 when it all fits, and how far it has moved.
    int ScrollRange() const { return range_; }
    int ScrollOffset() const { return offset_; }

private:
    void Step();
    void Place();

    lv_obj_t* root_ = nullptr;
    lv_obj_t* window_ = nullptr;  // clips the text
    lv_obj_t* text_ = nullptr;
    lv_timer_t* timer_ = nullptr;
    int width_ = 0;
    int window_height_ = 0;
    int top_ = 0;  // centres a short message
    int range_ = 0;
    int offset_ = 0;
    int held_ms_ = 0;
    bool open_ = false;
    bool touching_ = false;
    int travel_ = 0;       // how far a finger moved, so a drag does not count as a tap
    int pause_ms_ = 0;
    lv_obj_t* bar_ = nullptr;  // shows where the reader is in a long message
};

}  // namespace kuku
