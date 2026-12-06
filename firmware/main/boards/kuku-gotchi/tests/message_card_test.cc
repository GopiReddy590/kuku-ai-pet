// Drives the website message card on a computer. Build it with the host LVGL library,
// message_card.cc and the 30 pixel font:
//   message_card_test [folder for screen pictures]
#include "../message_card.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

LV_FONT_DECLARE(font_noto_sans_basic_30_4);

namespace {

constexpr int kWidth = 296;
constexpr int kHeight = 240;
uint32_t now_ms = 0;
std::vector<uint16_t> frame(kWidth * kHeight);
struct {
    int x = 0, y = 0;
    bool down = false;
} touch;
int failures = 0;

void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what);
        ++failures;
    }
}

void Run(int milliseconds) {
    for (int t = 0; t < milliseconds; t += 5) {
        now_ms += 5;
        lv_timer_handler();
    }
}

void Tap(int x, int y) {
    touch = {x, y, true};
    Run(80);
    touch.down = false;
    Run(80);
}

void Picture(const char* folder, const char* name) {
    if (folder == nullptr) return;
    Run(50);
    lv_obj_invalidate(lv_layer_top());
    lv_refr_now(nullptr);
    const std::string path = std::string(folder) + "/" + name + ".ppm";
    FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) return;
    std::fprintf(file, "P6 %d %d 255\n", kWidth, kHeight);
    for (uint16_t c : frame) {
        const unsigned char rgb[3] = {static_cast<unsigned char>((c >> 11) * 255 / 31),
                                      static_cast<unsigned char>(((c >> 5) & 63) * 255 / 63),
                                      static_cast<unsigned char>((c & 31) * 255 / 31)};
        std::fwrite(rgb, 1, 3, file);
    }
    std::fclose(file);
}

}  // namespace

int main(int argc, char** argv) {
    const char* folder = argc > 1 ? argv[1] : nullptr;
    lv_init();
    lv_tick_set_cb([]() { return now_ms; });
    lv_display_t* display = lv_display_create(kWidth, kHeight);
    static std::vector<uint16_t> buffer(kWidth * kHeight);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, buffer.data(), nullptr, buffer.size() * 2, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(display, [](lv_display_t* d, const lv_area_t*, uint8_t* pixels) {
        std::copy_n(reinterpret_cast<uint16_t*>(pixels), kWidth * kHeight, frame.begin());
        lv_display_flush_ready(d);
    });
    lv_indev_t* input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(input, [](lv_indev_t*, lv_indev_data_t* data) {
        data->point.x = touch.x;
        data->point.y = touch.y;
        data->state = touch.down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });

    kuku::MessageCard card;
    card.Create(lv_layer_top(), kWidth, kHeight, &font_noto_sans_basic_30_4);
    Check(!card.IsOpen(), "hidden at first");

    card.Show("Lunch is ready!");
    Check(card.IsOpen(), "shown");
    Check(card.ScrollRange() == 0, "a short message does not scroll");
    Picture(folder, "message-short");
    Run(10000);
    Check(card.ScrollOffset() == 0, "a short message stays still");

    std::string longer;
    for (int i = 0; i < 6; ++i) longer += "Please remember to call home before the meeting starts. ";
    card.Show(longer);
    const int range = card.ScrollRange();
    Check(range > 100, "a long message scrolls");
    Picture(folder, "message-long-top");
    Run(kuku::MessageCard::kHoldTopMs - 200);
    Check(card.ScrollOffset() == 0, "holds at the top");
    Run(2200);
    Check(card.ScrollOffset() >= 80 && card.ScrollOffset() <= 120, "moves about 50 pixels a second");
    Picture(folder, "message-long-moving");
    Run(range / kuku::MessageCard::kPixelsPerStep * kuku::MessageCard::kStepMs - 2000 + 500);
    Check(card.ScrollOffset() == range, "reaches the end");
    Picture(folder, "message-long-end");
    Run(kuku::MessageCard::kHoldBottomMs + 200);
    Check(card.ScrollOffset() == 0, "starts again from the top");
    Run(5000);
    Check(card.ScrollOffset() > 0, "scrolls again");

    card.Show("Second message");
    Check(card.ScrollOffset() == 0 && card.ScrollRange() == 0, "a new message replaces the old one");

    card.Show("Line one\nCaf\xC3\xA9 at 5 \xC2\xA3" "3");
    Picture(folder, "message-lines");

    Tap(150, 120);
    Check(!card.IsOpen(), "a tap on the text closes it");
    card.Show("Again");
    Tap(20, 225);
    Check(!card.IsOpen(), "a tap near the edge closes it");

    std::printf(failures == 0 ? "message card checks passed\n" : "%d message card checks failed\n", failures);
    return failures == 0 ? 0 : 1;
}
