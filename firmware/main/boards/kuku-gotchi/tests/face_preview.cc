// Draws the face on a computer. Build against a host build of LVGL (32-bit colour):
//   face_preview <folder>
// writes one sheet per style (every expression, three per row) and a sheet comparing the
// styles, as PPM images, and prints how much each expression redraws.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../face.h"

namespace {
constexpr int kWidth = 296;
constexpr int kHeight = 240;
constexpr int kGap = 6;
uint32_t frame[kWidth * kHeight];
uint32_t draw_buffer[kWidth * kHeight];
uint32_t clock_ms = 0;

void Flush(lv_display_t* display, const lv_area_t* area, uint8_t* pixels) {
    const auto* source = reinterpret_cast<const uint32_t*>(pixels);
    const int width = lv_area_get_width(area);
    for (int y = area->y1; y <= area->y2; ++y, source += width) {
        std::memcpy(&frame[y * kWidth + area->x1], source, width * sizeof(uint32_t));
    }
    lv_display_flush_ready(display);
}

struct Sheet {
    int columns, rows, width, height;
    std::vector<uint32_t> pixels;
    Sheet(int c, int r)
        : columns(c), rows(r), width(c * (kWidth + kGap) + kGap), height(r * (kHeight + kGap) + kGap),
          pixels(width * height, 0xff555560) {}
    void Put(int index) {
        const int left = kGap + (index % columns) * (kWidth + kGap);
        const int top = kGap + (index / columns) * (kHeight + kGap);
        for (int y = 0; y < kHeight; ++y) std::memcpy(&pixels[(top + y) * width + left], &frame[y * kWidth], kWidth * 4);
    }
    void Write(const std::string& path) const {
        FILE* out = std::fopen(path.c_str(), "wb");
        if (!out) return;
        std::fprintf(out, "P6\n%d %d\n255\n", width, height);
        for (uint32_t pixel : pixels) {
            const unsigned char rgb[3] = {static_cast<unsigned char>(pixel >> 16),
                                          static_cast<unsigned char>(pixel >> 8), static_cast<unsigned char>(pixel)};
            std::fwrite(rgb, 1, 3, out);
        }
        std::fclose(out);
    }
};
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string folder = argv[1];
    lv_init();
    lv_tick_set_cb([]() -> uint32_t { return clock_ms; });
    lv_display_t* display = lv_display_create(kWidth, kHeight);
    lv_display_set_flush_cb(display, Flush);
    lv_display_set_buffers(display, draw_buffer, nullptr, sizeof(draw_buffer), LV_DISPLAY_RENDER_MODE_PARTIAL);

    using kuku::Activity;
    using kuku::Expression;
    struct Shot {
        const char* label;
        Expression expression;
        Activity activity;
        bool sleeping;
    };
    const Shot shots[] = {
        {"neutral", Expression::kNeutral, Activity::kIdle, false},
        {"listening", Expression::kNeutral, Activity::kListening, false},
        {"thinking", Expression::kThinking, Activity::kIdle, false},
        {"speaking", Expression::kNeutral, Activity::kSpeaking, false},
        {"happy", Expression::kHappy, Activity::kIdle, false},
        {"laughing", Expression::kLaughing, Activity::kIdle, false},
        {"loving", Expression::kLoving, Activity::kIdle, false},
        {"surprised", Expression::kSurprised, Activity::kIdle, false},
        {"sad", Expression::kSad, Activity::kIdle, false},
        {"angry", Expression::kAngry, Activity::kIdle, false},
        {"wink", Expression::kWink, Activity::kIdle, false},
        {"dizzy", Expression::kDizzy, Activity::kIdle, false},
        {"sleeping", Expression::kNeutral, Activity::kIdle, true},
        {"cool", Expression::kCool, Activity::kIdle, false},
        {"shy", Expression::kShy, Activity::kIdle, false},
        {"excited", Expression::kExcited, Activity::kIdle, false},
        {"bored", Expression::kBored, Activity::kIdle, false},
        {"confused", Expression::kConfused, Activity::kIdle, false},
    };
    const int count = sizeof(shots) / sizeof(shots[0]);
    const char* style_names[] = {"aurora", "ember", "pearl", "robo"};
    const int compared[] = {0, 4, 6, 1};  // neutral, happy, loving, listening
    Sheet comparison(4, 4);

    lv_obj_t* screen = lv_screen_active();
    for (int style = 0; style < 4; ++style) {
        Sheet sheet(3, 6);
        for (int i = 0; i < count; ++i) {
            lv_obj_clean(screen);
            clock_ms = 0;
            kuku::Face face;
            face.Create(screen, kWidth, kHeight);
            face.SetStyle(static_cast<kuku::Style>(style));
            face.SetExpression(shots[i].expression);
            face.SetActivity(shots[i].activity);
            face.SetSleeping(shots[i].sleeping);
            // Settle the animation between blinks.
            for (clock_ms = 0; clock_ms <= 1600; clock_ms += 16) {
                face.Tick(clock_ms);
                lv_timer_handler();
            }
            lv_refr_now(display);
            sheet.Put(i);
            for (int c = 0; c < 4; ++c) {
                if (compared[c] == i) comparison.Put(style * 4 + c);
            }
            // What the next three seconds of animation redraw.
            face.TakeDrawnPixels();
            const auto start = std::chrono::steady_clock::now();
            for (; clock_ms <= 4600; clock_ms += 16) face.Tick(clock_ms);
            const double spent =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            if (style == 0 || style == 3) {
                const double pixels = face.TakeDrawnPixels() / 3.0;
                std::printf("%s %-10s redraws %6.0f pixels per second (%4.1f%% of the screen per frame), %.1f ms of this "
                            "computer per second\n",
                            style_names[style], shots[i].label, pixels, pixels / 30 / (kWidth * kHeight) * 100, spent / 3);
            }
        }
        sheet.Write(folder + "/face-" + style_names[style] + ".ppm");
    }
    comparison.Write(folder + "/face-styles.ppm");
    return 0;
}
