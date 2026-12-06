#include "picture_card.h"

#include <esp_heap_caps.h>

namespace kuku {

void PictureCard::Create(lv_obj_t* parent, int width, int height) {
    screen_width_ = width;
    screen_height_ = height;
    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, width, height);
    lv_obj_set_style_bg_color(root_, lv_color_hex(0x0B1026), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(
        root_, [](lv_event_t* event) { static_cast<PictureCard*>(lv_event_get_user_data(event))->Close(); },
        LV_EVENT_CLICKED, this);
    image_ = lv_image_create(root_);
    lv_obj_remove_flag(image_, LV_OBJ_FLAG_CLICKABLE);
}

void PictureCard::Show(uint8_t* pixels, size_t length, int width, int height, int stride) {
    if (root_ == nullptr) {
        heap_caps_free(pixels);
        return;
    }
    Release();
    pixels_ = pixels;
    descriptor_ = {};
    descriptor_.header.magic = LV_IMAGE_HEADER_MAGIC;
    descriptor_.header.cf = LV_COLOR_FORMAT_RGB565;
    descriptor_.header.w = width;
    descriptor_.header.h = height;
    descriptor_.header.stride = stride;
    descriptor_.data_size = length;
    descriptor_.data = pixels_;
    lv_image_set_src(image_, &descriptor_);
    lv_obj_set_pos(image_, (screen_width_ - width) / 2, (screen_height_ - height) / 2);
    open_ = true;
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(root_);
}

void PictureCard::Close() {
    if (!open_) return;
    open_ = false;
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_image_set_src(image_, nullptr);
    Release();
}

void PictureCard::Release() {
    if (pixels_ != nullptr) heap_caps_free(pixels_);
    pixels_ = nullptr;
}

}  // namespace kuku
