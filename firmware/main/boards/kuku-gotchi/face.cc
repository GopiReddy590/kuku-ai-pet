// Drawing is arithmetic for every pixel, so build it for speed on the device.
#ifdef __XTENSA__
#pragma GCC optimize("O2", "fast-math")
#endif

#include "face.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace kuku {
namespace {

// Colour slots used by shapes.
enum : uint8_t { kEyeColor, kMouthColor, kCheekColor, kAccentColor, kHeartColor };

struct Rgb {
    uint8_t r, g, b;
};
struct Gradient {
    Rgb top, bottom, glow;
};
struct Palette {
    Rgb back_centre, back_edge;
    Gradient colors[5];  // eye, mouth, cheek, accent, heart
};

constexpr Palette kPalettes[] = {
    // Aurora: ice cyan into electric blue.
    {{16, 24, 56},
     {2, 3, 12},
     {{{190, 255, 250}, {38, 122, 255}, {34, 150, 255}},
      {{214, 232, 255}, {128, 132, 255}, {96, 108, 255}},
      {{255, 112, 190}, {255, 112, 190}, {255, 70, 160}},
      {{150, 240, 255}, {138, 108, 255}, {90, 140, 255}},
      {{255, 170, 206}, {236, 40, 130}, {255, 50, 140}}}},
    // Ember: warm gold into coral.
    {{44, 16, 30},
     {10, 3, 8},
     {{{255, 240, 180}, {255, 92, 74}, {255, 108, 56}},
      {{255, 222, 190}, {255, 122, 104}, {255, 100, 80}},
      {{255, 92, 120}, {255, 92, 120}, {255, 60, 100}},
      {{255, 214, 140}, {255, 100, 130}, {255, 110, 90}},
      {{255, 150, 160}, {222, 24, 84}, {255, 40, 90}}}},
    // Pearl: quiet white with a cool halo.
    {{14, 17, 24},
     {0, 0, 2},
     {{{255, 255, 255}, {170, 190, 224}, {116, 148, 210}},
      {{240, 244, 252}, {178, 192, 220}, {110, 135, 190}},
      {{238, 150, 176}, {238, 150, 176}, {190, 100, 140}},
      {{232, 240, 255}, {150, 172, 214}, {110, 140, 200}},
      {{255, 205, 220}, {226, 96, 140}, {220, 80, 130}}}},
    // Robo: flat electric blue on black, like a little desk robot.
    {{0, 0, 0},
     {0, 0, 0},
     {{{40, 188, 255}, {0, 142, 255}, {0, 96, 230}},
      {{40, 188, 255}, {0, 142, 255}, {0, 96, 230}},
      {{255, 96, 150}, {255, 96, 150}, {190, 40, 100}},
      {{40, 188, 255}, {0, 142, 255}, {0, 96, 230}},
      {{255, 76, 128}, {255, 76, 128}, {170, 20, 70}}}},
};

constexpr float kGlowReach = 12.0f;  // pixels of halo around a shape
constexpr float kRoboReach = 9.0f;   // the robot style keeps a tighter halo
constexpr int kMaxWidth = 320;
constexpr uint32_t kFrameMs = 40;
// Fractions and angles are stored this many times larger to keep them smooth.
constexpr float kFine = 16.0f;

float Clamp(float value, float low, float high) { return value < low ? low : value > high ? high : value; }
// Square root to within 0.2% using multiplication only; the processor has no fast one.
inline float Root(float value) {
    if (value <= 0) return 0;
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    bits = 0x5f375a86u - (bits >> 1);
    float inverse;
    std::memcpy(&inverse, &bits, sizeof(inverse));
    inverse *= 1.5f - 0.5f * value * inverse * inverse;
    return value * inverse;
}
float Q(int16_t value) { return value * 0.25f; }
int16_t Pack(float value) { return static_cast<int16_t>(std::lround(value * 4)); }

// Distance to a box with rounded corners, negative inside.
float RoundedBox(float x, float y, float half_w, float half_h, float radius) {
    const float qx = std::fabs(x) - (half_w - radius);
    const float qy = std::fabs(y) - (half_h - radius);
    if (qx > 0 && qy > 0) return Root(qx * qx + qy * qy) - radius;
    return std::max(qx, qy) - radius;
}

// Distance to the curve y = bend * (1 - t^2), t = x / half_w from -1 to 1, which also
// rounds its ends. The nearest point is found with a few Newton steps.
float Parabola(float x, float y, float half_w, float bend) {
    float t = Clamp(x / half_w, -1.0f, 1.0f);
    for (int i = 0; i < 2; ++i) {
        const float off = y - bend * (1 - t * t);
        const float slope = -half_w * (x - half_w * t) + off * 2 * bend * t;
        const float turn = half_w * half_w + 4 * bend * bend * t * t + off * 2 * bend;
        if (turn <= 1) break;
        t = Clamp(t - slope / turn, -1.0f, 1.0f);
    }
    const float dx = x - half_w * t;
    const float dy = y - bend * (1 - t * t);
    return Root(dx * dx + dy * dy);
}

// Close to the distance from an ellipse with radii rx and ry, negative inside.
float Ellipse(float x, float y, float rx, float ry) {
    const float nx = x / rx, ny = y / ry;
    const float outer = Root(nx * nx + ny * ny);
    const float steep = Root(nx * nx / (rx * rx) + ny * ny / (ry * ry));
    return steep > 0.001f ? outer * (outer - 1) / steep : -std::min(rx, ry);
}

// The overlap of two shapes, with a true distance outside both so halos stay round.
float Both(float a, float b) {
    if (a > 0 && b > 0) return Root(a * a + b * b);
    return std::max(a, b);
}

// A heart about two units wide, pointing down; negative inside.
float Heart(float x, float y) {
    x = std::fabs(x);
    if (y + x > 1.0f) {
        const float dx = x - 0.25f;
        const float dy = y - 0.75f;
        return Root(dx * dx + dy * dy) - 0.35355f;
    }
    const float ax = x, ay = y - 1.0f;
    const float m = 0.5f * std::max(x + y, 0.0f);
    const float bx = x - m, by = y - m;
    const float d = Root(std::min(ax * ax + ay * ay, bx * bx + by * by));
    return x > y ? d : -d;
}

struct Pixel {
    int r, g, b;
};

inline void Blend(Pixel& under, const Rgb& over, int alpha) {  // alpha 0..256
    under.r += ((over.r - under.r) * alpha) >> 8;
    under.g += ((over.g - under.g) * alpha) >> 8;
    under.b += ((over.b - under.b) * alpha) >> 8;
}
// Light added on top, never overflowing.
inline void Screen(Pixel& under, const Rgb& light, int alpha) {
    under.r += ((255 - under.r) * ((light.r * alpha) >> 8)) >> 8;
    under.g += ((255 - under.g) * ((light.g * alpha) >> 8)) >> 8;
    under.b += ((255 - under.b) * ((light.b * alpha) >> 8)) >> 8;
}
Rgb Mix(const Rgb& a, const Rgb& b, float t) {
    return {static_cast<uint8_t>(a.r + (b.r - a.r) * t), static_cast<uint8_t>(a.g + (b.g - a.g) * t),
            static_cast<uint8_t>(a.b + (b.b - a.b) * t)};
}

bool Touches(const lv_area_t& a, const lv_area_t& b) {
    return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2;
}
void Grow(lv_area_t& a, const lv_area_t& b) {
    a.x1 = std::min(a.x1, b.x1);
    a.y1 = std::min(a.y1, b.y1);
    a.x2 = std::max(a.x2, b.x2);
    a.y2 = std::max(a.y2, b.y2);
}

// The stretches of one line that lie well inside an eye (whole offsets from its centre),
// where the colour is simply the fill. Glossy styles keep their lit rim and glints out.
void SolidSpans(float py, float half_w, float half_h, float radius, float lid_top, float slant, float lid_bottom,
                bool flat, int (&from)[2], int (&to)[2]) {
    const float margin = flat ? 1.5f : 6.5f;
    const float ay = std::fabs(py);
    if (ay > half_h - margin) return;
    if (!flat && py < -half_h * 0.20f) return;  // the glints
    float half = half_w - margin;
    const float corner = ay - (half_h - radius);
    if (corner > 0) {
        const float inner = radius - margin;
        half = inner > corner ? half_w - radius + Root(inner * inner - corner * corner) : half_w - radius;
    }
    float low = -half, high = half;
    if (lid_top > 0 || slant != 0) {
        // Keep clear of the upper lid, including its rounded corners.
        const float spare = py - (-half_h + lid_top * 2 * half_h) - 7.0f;
        const float k = slant * 0.8f;
        if (std::fabs(k) < 0.001f) {
            if (spare < 0) return;
        } else if (k > 0) {
            high = std::min(high, spare / k);
        } else {
            low = std::max(low, spare / k);
        }
    }
    float gap = 0;  // half width of the notch the lower lid cuts out of the middle
    if (lid_bottom > 0) {
        const float circle = half_w * 1.25f;
        const float lid_y = half_h - lid_bottom * 2 * half_h + circle;
        if (py > lid_y - circle + half_w * 0.40f - margin) return;
        const float qy = py - lid_y;
        const float clear = circle + margin;
        if (clear * clear > qy * qy) gap = Root(clear * clear - qy * qy) + 0.5f;
    }
    auto set = [&](int i, float a, float b) {
        if (b - a < 1) return;
        from[i] = static_cast<int>(std::ceil(a));
        to[i] = static_cast<int>(std::floor(b));
    };
    if (gap > 0) {
        set(0, low, std::min(high, -gap));
        set(1, std::max(low, gap), high);
    } else {
        set(0, low, high);
    }
}

}  // namespace

Expression ExpressionFromName(const char* name) {
    struct Entry {
        const char* name;
        Expression expression;
    };
    static const Entry entries[] = {
        {"happy", Expression::kHappy},        {"relaxed", Expression::kHappy},
        {"confident", Expression::kCool},     {"cool", Expression::kCool},
        {"delicious", Expression::kHappy},    {"laughing", Expression::kLaughing},
        {"shy", Expression::kShy},            {"blushing", Expression::kShy},
        {"excited", Expression::kExcited},    {"bored", Expression::kBored},
        {"funny", Expression::kLaughing},     {"silly", Expression::kLaughing},
        {"sad", Expression::kSad},            {"crying", Expression::kSad},
        {"angry", Expression::kAngry},          {"loving", Expression::kLoving},
        {"kissy", Expression::kLoving},       {"embarrassed", Expression::kShy},
        {"surprised", Expression::kSurprised}, {"shocked", Expression::kSurprised},
        {"thinking", Expression::kThinking},  {"confused", Expression::kConfused},
        {"sleepy", Expression::kSleepy},      {"winking", Expression::kWink},
        {"dizzy", Expression::kDizzy},
    };
    if (name != nullptr) {
        for (const auto& entry : entries) {
            if (std::strcmp(name, entry.name) == 0) return entry.expression;
        }
    }
    return Expression::kNeutral;
}

void Face::Create(lv_obj_t* parent, int width, int height) {
    width_ = std::min(width, kMaxWidth);
    height_ = height;
    pixels_ = static_cast<uint16_t*>(lv_malloc(width_ * height_ * sizeof(uint16_t)));
    if (pixels_ == nullptr) return;  // no memory: the screen stays plain
    canvas_ = lv_canvas_create(parent);
    lv_canvas_set_buffer(canvas_, pixels_, width_, height_, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(canvas_, 0, 0);
    // The picture is freed with the screen object that shows it.
    lv_obj_add_event_cb(
        canvas_, [](lv_event_t* event) { lv_free(lv_event_get_user_data(event)); }, LV_EVENT_DELETE, pixels_);
    pose_ = Target(Expression::kNeutral, 0);
    redraw_all_ = true;
    Tick(0);
}

void Face::SetStyle(Style style) {
    style_ = style;
    redraw_all_ = true;
}

void Face::SetExpression(Expression expression) { expression_ = expression; }

void Face::SetActivity(Activity activity) {
    activity_ = activity;
    if (activity != Activity::kIdle) {
        sleeping_ = false;
        reaction_until_ = 0;
    }
}

void Face::React(Expression expression, uint32_t duration_ms) {
    reaction_ = expression;
    reaction_until_ = now_ + duration_ms;
    sleeping_ = false;
}

void Face::Look(int x, int y) {
    look_x_ = x;
    look_y_ = y;
}

void Face::SetSleeping(bool sleeping) { sleeping_ = sleeping; }

uint32_t Face::TakeDrawnPixels() {
    const uint32_t drawn = drawn_pixels_;
    drawn_pixels_ = 0;
    return drawn;
}

Expression Face::Shown() const {
    if (sleeping_) return Expression::kSleepy;
    if (static_cast<int32_t>(reaction_until_ - now_) > 0) return reaction_;
    return expression_ == Expression::kNeutral ? mood_ : expression_;
}

int Face::Random(int range) {
    random_ = random_ * 1103515245u + 12345u;
    return static_cast<int>((random_ >> 16) % range);
}

Face::Pose Face::Target(Expression expression, uint32_t now_ms) const {
    //          w   h   r   y  top slant bottom  gx gy  mw  bend open cheek pop
    Pose p = {62, 78, 28, 0, 0, 0, 0, 0, 0, 30, 7, 0, 0, 1};
    switch (expression) {
        case Expression::kNeutral:
            break;
        case Expression::kHappy:
            p = {68, 66, 30, -2, 0, 0, 0.50f, 0, 0, 46, 13, 0, 1, 1};
            break;
        case Expression::kLaughing:
            p = {68, 62, 28, -4, 0, 0, 0.56f, 0, 0, 52, 5, 22, 1, 1};
            if ((now_ms / 150) % 2) p.eye_y -= 4, p.mouth_open = 15;
            break;
        case Expression::kSad:
            p = {58, 62, 26, 8, 0.30f, 0.34f, 0, 0, 3, 32, -9, 0, 0, 1};
            break;
        case Expression::kLoving:
            p = {64, 70, 28, 0, 0, 0, 0, 0, 0, 40, 12, 0, 1, 1};
            break;
        case Expression::kSurprised:
            p = {68, 90, 34, -3, 0, 0, 0, 0, -2, 22, 0, 26, 0, 1};
            break;
        case Expression::kAngry:
            p = {60, 60, 22, 4, 0.30f, -0.40f, 0, 0, 0, 28, -6, 0, 0, 1};
            break;
        case Expression::kThinking:
            p = {58, 64, 26, 0, 0.16f, -0.10f, 0, 16, -11, 24, 1, 0, 0, 1};
            break;
        case Expression::kSleepy:
            p = {60, 10, 5, 14, 0, 0, 0, 0, 0, 12, 0, 8, 0.25f, 1};
            p.mouth_open = (now_ms / 900) % 2 ? 11 : 7;
            break;
        case Expression::kWink:
            p = {62, 76, 28, 0, 0, 0, 0, 0, 0, 40, 11, 0, 1, 1};
            break;
        case Expression::kDizzy:
            p = {62, 70, 28, 0, 0, 0, 0, 0, 0, 40, 0, 0, 0, 1};
            break;
        case Expression::kRinging:
            p = {70, 88, 32, -3, 0, 0, 0, 0, -2, 24, 0, 24, 0, 1};
            break;
        case Expression::kCool:
            p = {64, 56, 24, 2, 0.44f, 0, 0, 0, 0, 34, 9, 0, 0, 1};
            break;
        case Expression::kShy:
            p = {62, 56, 26, 2, 0, 0, 0.45f, 0, 3, 24, 8, 0, 1, 1};
            break;
        case Expression::kExcited:
            p = {70, 76, 32, -4, 0, 0, 0, 0, 0, 50, 12, 20, 1, 1};
            if ((now_ms / 170) % 2) p.eye_y -= 3, p.mouth_open = 12;
            break;
        case Expression::kBored:
            p = {60, 44, 18, 4, 0.50f, 0, 0, 0, 0, 26, -2, 0, 0, 1};
            break;
        case Expression::kConfused:
            p = {58, 64, 26, 0, 0.12f, 0.20f, 0, 8, -6, 26, 0, 0, 0, 1};
            break;
    }
    // Ringing: the whole face trembles side to side and the eyes pulse.
    if (expression == Expression::kRinging) {
        const bool tick = (now_ms / 90) % 2;
        p.gaze_x = tick ? 16 : -16;
        p.eye_h += tick ? 8 : -4;
    }
    if (style_ == Style::kRobo) {
        // Big flat eyes with a small mouth under them.
        //   w   h   r   y  top slant bottom gx gy mw bend open cheek pop
        p = {84, 88, 26, 0, 0, 0, 0, 0, 0, 30, 8, 0, 0, 1};
        const bool flip = (now_ms / 150) % 2;
        switch (expression) {
            case Expression::kHappy:
                p = {92, 78, 34, -3, 0, 0, 0.54f, 0, 0, 52, 16, 0, 0, 1};
                break;
            case Expression::kLoving:
                p = {92, 78, 34, -3, 0, 0, 0.54f, 0, 0, 44, 14, 0, 0, 1};
                break;
            case Expression::kLaughing:
                p = {94, 74, 34, flip ? -12.0f : -2.0f, 0, 0, 0.60f, 0, 0, 60, 8, flip ? 14.0f : 24.0f, 0, 1};
                break;
            case Expression::kSad:
                p = {80, 68, 22, 10, 0.34f, 0.36f, 0, 0, 4, 34, -12, 0, 0, 1};
                break;
            case Expression::kAngry:
                p = {84, 70, 20, 4, 0.34f, -0.42f, 0, 0, 0, 38, -8, 0, 0, 1};
                break;
            case Expression::kSurprised:
                p = {88, 106, 42, -2, 0, 0, 0, 0, -3, 24, 0, 28, 0, 1};
                break;
            case Expression::kThinking:
                p = {76, 76, 24, -4, 0.10f, 0, 0, 20, -16, 24, 2, 0, 0, 1};
                break;
            case Expression::kSleepy:
                p = {80, 12, 6, 14, 0, 0, 0, 0, 0, 14, 0, (now_ms / 900) % 2 ? 11.0f : 7.0f, 0, 1};
                break;
            case Expression::kRinging:
                p = {90, 100, 38, 0, 0, 0, 0, 0, -2, 26, 0, 26, 0, 1};
                break;
            case Expression::kCool:
                p = {90, 56, 20, 4, 0.46f, 0, 0, 0, 0, 38, 10, 0, 0, 1};
                break;
            case Expression::kShy:
                p = {84, 58, 28, 4, 0, 0, 0.48f, 0, 4, 22, 8, 0, 1, 1};
                break;
            case Expression::kExcited:
                p = {96, 96, 36, flip ? -8.0f : -3.0f, 0, 0, 0, 0, 0, 56, 14, flip ? 14.0f : 24.0f, 0, 1};
                break;
            case Expression::kBored:
                p = {84, 50, 20, 6, 0.50f, 0, 0, 0, 0, 30, -2, 0, 0, 1};
                break;
            case Expression::kConfused:
                p = {76, 80, 26, 0, 0.12f, 0.22f, 0, 10, -6, 28, 0, 0, 0, 1};
                break;
            case Expression::kNeutral:
            case Expression::kWink:
            case Expression::kDizzy:
                break;
        }
        // The mouth reads better a little bolder.
        p.mouth_w *= 1.35f;
        p.mouth_bend *= 1.35f;
        p.mouth_open *= 1.2f;
        if (activity_ == Activity::kListening) {
            p.eye_w += 6;
            p.eye_h += 8;
            p.eye_y -= 8;
        }
        if (activity_ == Activity::kSpeaking) {
            // The mouth opens and closes with the rhythm of speech, and the eyes bounce a little.
            const float wave =
                std::fabs(std::sin(now_ms / 118.0f)) * 0.65f + std::fabs(std::sin(now_ms / 71.0f)) * 0.35f;
            p.eye_h -= wave * 6;
            p.eye_y -= wave * 2;
            p.mouth_w = 44 - wave * 10;
            p.mouth_open = 5 + wave * 24;
            p.mouth_bend = 6;
        }
        return p;
    }
    if (activity_ == Activity::kListening) {
        p.eye_w += 4;
        p.eye_h += 6;
        p.mouth_w = 20;
        p.mouth_bend = 5;
    }
    if (activity_ == Activity::kSpeaking) {
        // Two slow waves of different speed give an uneven, speech-like rhythm.
        const float wave = std::fabs(std::sin(now_ms / 118.0f)) * 0.65f + std::fabs(std::sin(now_ms / 71.0f)) * 0.35f;
        p.mouth_w = 34 - wave * 8;
        p.mouth_open = 4 + wave * 20;
        p.mouth_bend = 4;
    }
    return p;
}

void Face::Tick(uint32_t now_ms) {
    now_ = now_ms;
    if (canvas_ == nullptr) return;
    if (!redraw_all_ && now_ms - last_draw_ < kFrameMs) return;
    const float elapsed = std::min<uint32_t>(now_ms - last_step_, 100);
    last_step_ = now_ms;
    last_draw_ = now_ms;

    const Expression expression = Shown();
    if (expression != drawn_expression_) {
        drawn_expression_ = expression;
        pose_.pop = 0.82f;  // a small bounce into the new expression
    }
    if (now_ms >= next_glance_) {
        const bool centred = glance_x_ != 0 || glance_y_ != 0;
        glance_x_ = centred ? 0 : Random(19) - 9;
        glance_y_ = centred ? 0 : Random(9) - 4;
        next_glance_ = now_ms + (centred ? 2600 + Random(3800) : 900 + Random(1100));
    }

    const bool robo = style_ == Style::kRobo;
    const bool resting = expression == Expression::kNeutral && activity_ == Activity::kIdle;
    // Every so often the robot does something of its own: a look aside, a happy squint,
    // a wink or a curious stare.
    if (static_cast<int32_t>(now_ms - antic_at_) >= 0) {
        antic_ = antic_ == Antic::kNone && robo && resting ? static_cast<Antic>(1 + Random(7)) : Antic::kNone;
        antic_at_ = now_ms + (antic_ == Antic::kNone ? 5000 + Random(6000) : antic_ >= Antic::kCool ? 1800 + Random(800) : 900 + Random(700));
    }
    if (!robo || !resting) antic_ = Antic::kNone;

    Pose target = Target(antic_ == Antic::kSquint ? Expression::kHappy
                         : antic_ == Antic::kCool ? Expression::kCool
                         : antic_ == Antic::kShy  ? Expression::kShy
                                                  : expression, now_ms);
    target.gaze_x += look_x_ * (robo ? 0.30f : 0.18f);
    target.gaze_y += look_y_ * (robo ? 0.18f : 0.12f);
    if (resting && look_x_ == 0 && look_y_ == 0) {
        target.gaze_x += glance_x_ * (robo ? 1.6f : 1.0f);
        target.gaze_y += glance_y_;
        if (antic_ == Antic::kLookLeft) target.gaze_x = -30;
        if (antic_ == Antic::kLookRight) target.gaze_x = 30;
    }
    // Ease towards the target at the same pace whatever the frame rate.
    const float k = 1 - std::exp(-elapsed / 75.0f);
    float* from = &pose_.eye_w;
    const float* to = &target.eye_w;
    static_assert(sizeof(Pose) == 14 * sizeof(float), "Pose is all floats");
    for (int i = 0; i < 14; ++i) {
        from[i] += (to[i] - from[i]) * k;
        if (std::fabs(to[i] - from[i]) < 0.02f) from[i] = to[i];
    }

    // Eyes flatten a little while they dart.
    const float moved = std::fabs(pose_.gaze_x - last_gaze_x_);
    last_gaze_x_ = pose_.gaze_x;
    squash_ = robo ? std::min(0.14f, moved * 0.014f) : 0;

    Shape shapes[kShapes];
    Compose(expression, now_ms, shapes);
    Draw(shapes);
}

void Face::Compose(Expression expression, uint32_t now_ms, Shape (&shapes)[kShapes]) const {
    int count = 0;
    auto add = [&](Kind kind, uint8_t color, float cx, float cy, float half_w, float half_h,
                   std::initializer_list<float> values) {
        if (count >= kShapes) return;
        Shape& s = shapes[count++];
        s.kind = kind;
        s.color = color;
        int i = 0;
        for (float value : values) s.v[i++] = Pack(value);
        const int reach = static_cast<int>(style_ == Style::kRobo ? kRoboReach : kGlowReach) + 1;
        s.box = {std::max(0, static_cast<int>(cx - half_w) - reach), std::max(0, static_cast<int>(cy - half_h) - reach),
                 std::min(width_ - 1, static_cast<int>(cx + half_w) + reach),
                 std::min(height_ - 1, static_cast<int>(cy + half_h) + reach)};
    };

    const float middle = width_ / 2.0f;
    const float breathe = std::round(std::sin(now_ms / 700.0f) * 2) * 0.6f;
    const bool robo = style_ == Style::kRobo;
    const float eye_line = height_ * (robo ? 0.40f : 0.43f) + pose_.eye_y + pose_.gaze_y + (robo ? 0 : breathe);
    const float pop = pose_.pop;

    // A blink closes and opens in under a fifth of a second.
    float open = 1;
    const int32_t into_blink = static_cast<int32_t>(now_ms - blink_at_);
    if (into_blink >= 0 && into_blink < 180) open = 1 - 0.92f * std::sin(into_blink * 3.14159f / 180);

    for (int side = -1; side <= 1; side += 2) {
        const float cx = middle + side * (robo ? 66 : 60) + pose_.gaze_x;
        const float cy = eye_line;
        const bool winking =
            side > 0 && (expression == Expression::kWink || antic_ == Antic::kWink);
        if (expression == Expression::kLoving) {
            const float beat = 1 + 0.07f * std::pow(std::max(0.0f, std::sin(now_ms / 160.0f)), 3.0f);
            const float size = (robo ? 44 : 34) * pop * beat;
            add(Kind::kHeart, kHeartColor, cx, cy, size * 1.25f, size * 1.25f, {cx, cy, size});
        } else if (expression == Expression::kDizzy) {
            const float radius = (robo ? 42 : 33) * pop;
            const float turn = (now_ms % 900) / 900.0f * 6.28318f * (side < 0 ? 1 : -1);
            add(Kind::kSpiral, kEyeColor, cx, cy, radius + 4, radius + 4,
                {cx, cy, radius, turn * kFine, static_cast<float>(side)});
        } else if (!robo && expression == Expression::kSleepy && pose_.eye_h < 16) {
            // Closed lids curve downwards.
            add(Kind::kArc, kEyeColor, cx, cy + 4, 30, 14, {cx, cy, 27, 10, 8});
        } else if (winking) {
            add(Kind::kArc, kEyeColor, cx, cy, robo ? 48 : 34, 24,
                {cx, cy + (robo ? 10.0f : 7.0f), robo ? 38.0f : 28.0f, robo ? -22.0f : -16.0f, robo ? 18.0f : 11.0f});
        } else {
            // A curious robot looks with one eye bigger than the other.
            float scale = 1;
            if (robo && side > 0 && expression == Expression::kThinking) scale = 0.72f;
            if (robo && antic_ == Antic::kCurious) scale = side < 0 ? 1.12f : 0.82f;
            const float half_w = pose_.eye_w / 2 * pop * scale * (1 + squash_);
            const float half_h = std::max(4.0f, pose_.eye_h / 2 * pop * scale * (1 - squash_) *
                                                    (expression == Expression::kSleepy ? 1 : open));
            const float radius = std::min({pose_.eye_r * scale, half_w, half_h});
            add(Kind::kEye, kEyeColor, cx, cy, half_w, half_h,
                {cx, cy, half_w, half_h, radius, pose_.lid_top * kFine, pose_.lid_slant * side * kFine,
                 pose_.lid_bottom * kFine, open * kFine});
        }
    }

    if (pose_.cheek > 0.03f) {
        for (int side = -1; side <= 1; side += 2) {
            const float cx = middle + side * 106 + pose_.gaze_x * 0.5f;
            const float cy = eye_line + 40;
            add(Kind::kBlob, kCheekColor, cx, cy, 30, 17, {cx, cy, 29, 16, pose_.cheek * kFine});
        }
    }

    // Mouth. The robot's sits lower, under its eyes, and gives way to the level bars while listening.
    const float mx = middle + pose_.gaze_x * 0.35f + (expression == Expression::kThinking ? 8 : expression == Expression::kCool ? 10 : 0);
    const float my = height_ * (robo ? 0.765f : 0.69f) + pose_.gaze_y * 0.35f + breathe;
    const float half = pose_.mouth_w / 2;
    if (robo && activity_ == Activity::kListening) {
    } else if ((expression == Expression::kSurprised || expression == Expression::kRinging) &&
               activity_ != Activity::kSpeaking) {
        add(Kind::kOval, kMouthColor, mx, my + 3, 14, 17, {mx, my + 3, half, pose_.mouth_open / 2 + 1});
    } else if (expression == Expression::kSleepy) {
        add(Kind::kOval, kMouthColor, mx, my, 10, 10, {mx, my, half / 2, pose_.mouth_open / 2});
    } else if ((expression == Expression::kDizzy || expression == Expression::kConfused) && activity_ != Activity::kSpeaking) {
        const float sway = std::sin(now_ms / 120.0f) * 4;
        add(Kind::kArc, kMouthColor, mx - 11, my, 14, 10, {mx - 11, my, 11, 5 + sway, 5});
        add(Kind::kArc, kMouthColor, mx + 11, my, 14, 10, {mx + 11, my, 11, -5 - sway, 5});
    } else if (pose_.mouth_open > 2.5f) {
        add(Kind::kOpen, kMouthColor, mx, my + pose_.mouth_open / 2, half + 4, pose_.mouth_open / 2 + 8,
            {mx, my, half, pose_.mouth_bend, pose_.mouth_open});
    } else {
        const float bend = pose_.mouth_bend;
        add(Kind::kArc, kMouthColor, mx, my, half + 4, std::fabs(bend) + 5, {mx, my - bend / 2, half, bend, robo ? 7.0f : 6.0f});
    }

    if (activity_ == Activity::kListening) {
        for (int i = 0; i < 7; ++i) {
            const float wave = std::sin(now_ms / 140.0f + i * 0.9f) * std::sin(now_ms / 377.0f + i * 0.4f);
            const float centre_weight = 1 - std::fabs(i - 3) / 5.0f;
            const float half_h = 3 + std::fabs(wave) * 12 * centre_weight;
            const float cx = middle + (i - 3) * 12;
            const float cy = height_ - 42;
            add(Kind::kBar, kAccentColor, cx, cy, 4, half_h, {cx, cy, 3, half_h});
        }
    } else if (expression == Expression::kThinking && activity_ == Activity::kIdle) {
        // Three lights circling.
        for (int i = 0; i < 3; ++i) {
            const float angle = now_ms / 260.0f + i * 2.0944f;
            const float cx = middle + 108 + std::cos(angle) * 15;
            const float cy = 56 + std::sin(angle) * 15;
            const float radius = 3.0f + i;
            add(Kind::kBar, kAccentColor, cx, cy, radius, radius, {cx, cy, radius, radius});
        }
    } else if (expression == Expression::kSleepy) {
        for (int i = 0; i < 2; ++i) {
            const float rise = static_cast<float>((now_ms / 70 + i * 22) % 44);
            const float size = (robo ? 8.0f : 5.0f) + i * (robo ? 4 : 3) + rise * 0.05f;
            const float cx = middle + 98 + i * 16 + rise * 0.3f;
            const float cy = 92 - i * 18 - rise;
            add(Kind::kZed, kAccentColor, cx, cy, size + 2, size + 2, {cx, cy, size});
        }
    }
}

void Face::Draw(const Shape (&shapes)[kShapes]) {
    if (static_cast<int32_t>(now_ - blink_at_) >= 180) {
        // Now and then, two blinks together.
        blink_at_ = now_ + (Random(7) == 0 ? 180 : 2000 + Random(3600));
    }
    lv_area_t dirty[kShapes * 2];
    int count = 0;
    if (redraw_all_) {
        dirty[count++] = {0, 0, width_ - 1, height_ - 1};
    } else {
        for (int i = 0; i < kShapes; ++i) {
            const Shape& now = shapes[i];
            const Shape& was = shapes_[i];
            if (now.kind == was.kind && now.color == was.color && std::memcmp(now.v, was.v, sizeof(now.v)) == 0) continue;
            if (was.kind != Kind::kNone) dirty[count++] = was.box;
            if (now.kind != Kind::kNone) dirty[count++] = now.box;
        }
    }
    std::copy(std::begin(shapes), std::end(shapes), std::begin(shapes_));
    redraw_all_ = false;

    // Join overlapping areas so nothing is drawn twice.
    for (bool joined = true; joined;) {
        joined = false;
        for (int i = 0; i < count; ++i) {
            for (int j = i + 1; j < count; ++j) {
                if (!Touches(dirty[i], dirty[j])) continue;
                lv_area_t both = dirty[i];
                Grow(both, dirty[j]);
                if (lv_area_get_size(&both) > lv_area_get_size(&dirty[i]) + lv_area_get_size(&dirty[j])) continue;
                dirty[i] = both;
                dirty[j--] = dirty[--count];
                joined = true;
            }
        }
    }
    lv_area_t origin;
    lv_obj_get_coords(canvas_, &origin);
    for (int i = 0; i < count; ++i) {
        if (dirty[i].x2 < dirty[i].x1 || dirty[i].y2 < dirty[i].y1) continue;
        Render(dirty[i]);
        if (scaled_) continue;
        lv_area_t screen = dirty[i];
        lv_area_move(&screen, origin.x1, origin.y1);
        lv_obj_invalidate_area(canvas_, &screen);
    }
    if (scaled_ && count > 0) lv_obj_invalidate(canvas_);
}

// Builds each line from the background up, then stores it in the screen's 16-bit colour
// with a fine dither so gradients stay smooth.
void Face::Render(const lv_area_t& area) {
    const Palette& palette = kPalettes[static_cast<int>(style_)];
    static const uint8_t kDither[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    static Pixel row[kMaxWidth];
    const bool robo = style_ == Style::kRobo;
    const float reach = robo ? kRoboReach : kGlowReach;
    // Halo brightness by distance, in half pixels.
    static uint8_t halo[static_cast<int>(kGlowReach) * 2 + 1];
    static float halo_reach = 0;
    if (halo_reach != reach) {
        halo_reach = reach;
        for (int i = 0; i <= static_cast<int>(kGlowReach) * 2; ++i) {
            const float fade = std::max(0.0f, 1 - i / (reach * 2));
            halo[i] = static_cast<uint8_t>((robo ? 150 : 135) * fade * fade * (robo ? fade * 0.6f + fade * fade * 0.4f : fade));
        }
    }
    const bool plain_back = std::memcmp(&palette.back_centre, &palette.back_edge, sizeof(Rgb)) == 0;
    drawn_pixels_ += lv_area_get_size(&area);

    for (int y = area.y1; y <= area.y2; ++y) {
        // Background: light in the middle falling away to the edges.
        const float dy = (y - height_ * 0.46f) / (height_ * 0.72f);
        const float across = 1 / (width_ * 0.6f);
        if (plain_back) {
            const Pixel back = {palette.back_centre.r, palette.back_centre.g, palette.back_centre.b};
            std::fill(row + area.x1, row + area.x2 + 1, back);
        }
        for (int x = area.x1; !plain_back && x <= area.x2; ++x) {
            const float dx = (x - width_ * 0.5f) * across;
            const int t = std::min(256, static_cast<int>((dx * dx + dy * dy) * 256));
            Pixel& p = row[x];
            p = {palette.back_centre.r, palette.back_centre.g, palette.back_centre.b};
            Blend(p, palette.back_edge, t);
        }

        for (const Shape& s : shapes_) {
            if (s.kind == Kind::kNone || y < s.box.y1 || y > s.box.y2) continue;
            const int from = std::max<int>(area.x1, s.box.x1);
            const int to = std::min<int>(area.x2, s.box.x2);
            if (from > to) continue;
            const Gradient& colors = palette.colors[s.color];
            float f[9], g[9];  // the shape's values: pixels, and fractions or angles
            for (int i = 0; i < 9; ++i) {
                f[i] = Q(s.v[i]);
                g[i] = f[i] * (1 / kFine);
            }
            const float cx = f[0];
            const float cy = f[1];
            const float py = y + 0.5f - cy;

            if (s.kind == Kind::kBlob) {
                const float rx = f[2], ry = f[3], strength = g[4];
                for (int x = from; x <= to; ++x) {
                    const float ux = (x + 0.5f - cx) / rx, uy = py / ry;
                    const float fall = 1 - (ux * ux + uy * uy);
                    if (fall > 0) Blend(row[x], colors.top, static_cast<int>(fall * fall * strength * 165));
                }
                continue;
            }

            // Colour runs from the top of the shape to the bottom.
            float half_h = 12;
            if (s.kind == Kind::kEye) half_h = f[3];
            if (s.kind == Kind::kHeart || s.kind == Kind::kSpiral) half_h = f[2];
            if (s.kind == Kind::kOval || s.kind == Kind::kBar) half_h = f[3];
            if (s.kind == Kind::kOpen) half_h = f[4] / 2 + 3;
            const float middle_y = s.kind == Kind::kOpen ? py - f[4] / 2 : py;
            const Rgb fill = Mix(colors.top, colors.bottom, Clamp(middle_y / (2 * half_h) + 0.5f, 0.0f, 1.0f));

            // The middle of an eye needs no edge arithmetic: fill it in one go.
            int skip_from[2] = {1, 1}, skip_to[2] = {0, 0};
            if (s.kind == Kind::kEye) {
                SolidSpans(py, f[2], f[3], f[4], g[5], g[6], g[7], robo, skip_from, skip_to);
                for (int i = 0; i < 2; ++i) {
                    skip_from[i] = std::max(from, static_cast<int>(std::ceil(cx + skip_from[i] - 0.5f)));
                    skip_to[i] = std::min(to, static_cast<int>(std::floor(cx + skip_to[i] - 0.5f)));
                    for (int x = skip_from[i]; x <= skip_to[i]; ++x) row[x] = {fill.r, fill.g, fill.b};
                }
            }

            for (int x = from; x <= to; ++x) {
                if (x >= skip_from[0] && x <= skip_to[0]) {
                    x = skip_to[0];
                    continue;
                }
                if (x >= skip_from[1] && x <= skip_to[1]) {
                    x = skip_to[1];
                    continue;
                }
                const float px = x + 0.5f - cx;
                float d = reach;
                switch (s.kind) {
                    case Kind::kEye: {
                        const float w = f[2], h = f[3];
                        d = RoundedBox(px, py, w, h, f[4]);
                        const float top = g[5], slant = g[6], bottom = g[7];
                        if (top > 0 || slant != 0) {
                            // Upper lid: a straight line that can tilt.
                            const float lid = -h + top * 2 * h + slant * px * 0.8f;
                            // Rounded where the lid meets the eye.
                            d = Both(d + 6, lid - py + 6) - 6;
                        }
                        if (bottom > 0) {
                            // Lower lid: a circle rising from below, leaving a crescent.
                            const float radius = w * 1.25f;
                            const float lid_y = h - bottom * 2 * h + radius;
                            const float qy = py - lid_y;
                            d = Both(d, radius - Root(px * px + qy * qy));
                            // Trim the thin legs that would run down the sides.
                            d = Both(d, py - (lid_y - radius + w * 0.40f));
                        }
                        break;
                    }
                    case Kind::kHeart: {
                        const float size = f[2] * 1.5f;
                        d = Heart(px / size, (-py) / size + 0.55f) * size;
                        break;
                    }
                    case Kind::kSpiral: {
                        const float radius = f[2];
                        const float r = Root(px * px + py * py);
                        if (r > radius + reach) break;
                        constexpr float kPitch = 14.0f;
                        const float angle = std::atan2(py, px * f[4]) - g[3] * f[4];
                        float along = r - angle * (kPitch / 6.28318f);
                        along -= kPitch * std::round(along / kPitch);
                        d = std::max(std::fabs(along) - 3.2f, r - radius);
                        break;
                    }
                    case Kind::kArc:
                        d = Parabola(px, py, f[2], f[3]) - f[4] / 2;
                        break;
                    case Kind::kOpen: {
                        // A half oval under a gently curved upper lip.
                        const float w = f[2], bend = f[3], open = f[4];
                        const float t = Clamp(px / w, -1.0f, 1.0f);
                        const float upper = -bend / 2 + bend * 0.45f * (1 - t * t);
                        const float oval = Ellipse(px, py + bend / 2, w - 2, std::max(3.0f, open));
                        // Shrunk, then grown back by the same amount to round the corners.
                        d = Both(upper - py + 2, oval) - 2.0f;
                        break;
                    }
                    case Kind::kOval:
                        d = Ellipse(px, py, std::max(3.0f, f[2]), std::max(3.0f, f[3]));
                        break;
                    case Kind::kBar:
                        d = RoundedBox(px, py, f[2], f[3], std::min(f[2], f[3]));
                        break;
                    case Kind::kZed: {
                        const float size = f[2];
                        const float across = std::max(std::fabs(px) - size * 0.8f, 0.0f);
                        const float top = Root(across * across + (py + size * 0.8f) * (py + size * 0.8f));
                        const float base = Root(across * across + (py - size * 0.8f) * (py - size * 0.8f));
                        const float h = Clamp((px - py) / (3.2f * size) + 0.5f, 0.0f, 1.0f);
                        const float lx = px - size * 0.8f * (2 * h - 1), ly = py + size * 0.8f * (2 * h - 1);
                        d = std::min({top, base, Root(lx * lx + ly * ly)}) - 1.4f;
                        break;
                    }
                    case Kind::kBlob:
                    case Kind::kNone:
                        break;
                }
                if (d >= reach) continue;
                if (d >= 0.5f) {
                    Screen(row[x], colors.glow, halo[static_cast<int>(d * 2)]);
                } else if (d <= -0.5f) {
                    row[x] = {fill.r, fill.g, fill.b};
                } else {
                    Screen(row[x], colors.glow, halo[0]);
                    Blend(row[x], fill, static_cast<int>((0.5f - d) * 256));
                }
                // Inside an eye: a brighter rim of light near the edge and two glints.
                if (s.kind == Kind::kEye && d < 0 && !robo) {
                    const float w = f[2], h = f[3];
                    if (d > -5) Blend(row[x], colors.top, static_cast<int>((d + 5) * 12));
                    if (g[8] > 0.6f && h > 18 && g[7] < 0.2f && g[5] < 0.1f) {
                        const float gx = (px + w * 0.40f) / (w * 0.24f), gy = (py + h * 0.48f) / (h * 0.17f);
                        const float glint = 1.25f - (gx * gx + gy * gy);
                        if (glint > 0 && d < -2) Blend(row[x], {255, 255, 255}, static_cast<int>(std::min(1.0f, glint * 2) * 240));
                        const float sx = px - w * 0.34f, sy = py - h * 0.46f;
                        const float spark = 3.6f - Root(sx * sx + sy * sy);
                        if (spark > 0 && d < -2) Blend(row[x], {255, 255, 255}, static_cast<int>(std::min(1.0f, spark) * 190));
                    }
                }
            }
        }

        uint16_t* out = pixels_ + y * width_;
        const uint8_t* dither = kDither[y & 3];
        for (int x = area.x1; x <= area.x2; ++x) {
            const Pixel& p = row[x];
            const int n = dither[x & 3];
            const int r = std::min(255, p.r + (n >> 1)) >> 3;
            const int g = std::min(255, p.g + (n >> 2)) >> 2;
            const int b = std::min(255, p.b + (n >> 1)) >> 3;
            out[x] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
        }
    }
}

}  // namespace kuku
