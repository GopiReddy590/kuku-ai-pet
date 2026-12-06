// A picture sent from the website, shown over the face. A tap closes it. The decoded picture (RGB565) is
// kept in external memory only while it is shown.
#pragma once

#include <lvgl.h>

#include <cstddef>
#include <cstdint>

namespace kuku {

class PictureCard {
public:
    // The card is hidden until Show is called.
    void Create(lv_obj_t* parent, int width, int height);
    // Takes over `pixels` (allocated with heap_caps_malloc; freed here). Call with the screen locked.
    void Show(uint8_t* pixels, size_t length, int width, int height, int stride);
    void Close();
    bool IsOpen() const { return open_; }

private:
    void Release();
    lv_obj_t* root_ = nullptr;
    lv_obj_t* image_ = nullptr;
    lv_image_dsc_t descriptor_ = {};
    uint8_t* pixels_ = nullptr;
    int screen_width_ = 0;
    int screen_height_ = 0;
    bool open_ = false;
};

}  // namespace kuku
