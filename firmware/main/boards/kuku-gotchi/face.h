// Kuku's animated face. Shapes are drawn by this code into its own picture, with soft
// glow, gradients and smooth edges, and only the parts that change are redrawn.
// Depends on LVGL only; tests/face_preview.cc renders it on a computer.
#pragma once

#include <lvgl.h>

#include <cstdint>

namespace kuku {

enum class Expression {
    kNeutral, kHappy, kLaughing, kSad, kAngry, kLoving, kSurprised, kThinking, kSleepy, kWink, kDizzy,
    kRinging,  // an alarm or the timer is going off: wide eyes that shake
    kCool, kShy, kExcited, kBored, kConfused,
};

// What the conversation is doing; it shapes the face on top of the expression.
enum class Activity { kIdle, kListening, kSpeaking };

// Looks. The first three are glossy faces with a mouth; kRobo is two big flat eyes.
enum class Style { kAurora, kEmber, kPearl, kRobo };

// Maps the emotion names used by the server and firmware.
Expression ExpressionFromName(const char* name);

class Face {
public:
    // Builds the face to fill `parent`.
    void Create(lv_obj_t* parent, int width, int height);

    void SetStyle(Style style);
    void SetExpression(Expression expression);
    void SetActivity(Activity activity);
    // A short reaction that returns to the current expression afterwards.
    void React(Expression expression, uint32_t duration_ms);
    // Eye direction, -100 to 100, from tilting the unit.
    void Look(int x, int y);
    void SetSleeping(bool sleeping);
    lv_obj_t* canvas() const { return canvas_; }
    // The picture is shown shrunk by LVGL (the page for the pet): redraw it as a whole.
    void SetScaled(bool scaled) { scaled_ = scaled; }
    // How the pet feels when nothing else is going on: kNeutral when content, kBored or kSad when it needs fun.
    void SetMood(Expression mood) { mood_ = mood; }

    // Advances the animation; call about every 16 ms. Draws at most 30 times a second.
    void Tick(uint32_t now_ms);

    // Pixels redrawn since the last call, for measuring the cost.
    uint32_t TakeDrawnPixels();

private:
    enum class Kind : uint8_t { kNone, kEye, kHeart, kSpiral, kArc, kOpen, kOval, kBlob, kBar, kZed };

    // One shape on screen. Values are in quarter pixels so small changes redraw nothing.
    struct Shape {
        Kind kind = Kind::kNone;
        uint8_t color = 0;  // which colour of the style
        int16_t v[9] = {};
        lv_area_t box = {0, 0, -1, -1};
    };
    static constexpr int kShapes = 18;

    // Values that glide towards their targets.
    struct Pose {
        float eye_w, eye_h, eye_r, eye_y, lid_top, lid_slant, lid_bottom;
        float gaze_x, gaze_y, mouth_w, mouth_bend, mouth_open, cheek, pop;
    };

    enum class Antic : uint8_t { kNone, kLookLeft, kLookRight, kSquint, kWink, kCurious, kCool, kShy };

    Expression Shown() const;
    Pose Target(Expression expression, uint32_t now_ms) const;
    void Compose(Expression expression, uint32_t now_ms, Shape (&shapes)[kShapes]) const;
    void Draw(const Shape (&shapes)[kShapes]);
    void Render(const lv_area_t& area);
    int Random(int range);

    lv_obj_t* canvas_ = nullptr;
    uint16_t* pixels_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    Style style_ = Style::kAurora;
    bool redraw_all_ = true;
    bool scaled_ = false;

    Expression expression_ = Expression::kNeutral;
    Expression reaction_ = Expression::kNeutral;
    Expression drawn_expression_ = Expression::kNeutral;
    Activity activity_ = Activity::kIdle;
    bool sleeping_ = false;
    Expression mood_ = Expression::kNeutral;
    uint32_t now_ = 0;
    uint32_t last_draw_ = 0;
    uint32_t last_step_ = 0;
    uint32_t reaction_until_ = 0;
    uint32_t blink_at_ = 2200;
    uint32_t next_glance_ = 3500;
    uint32_t random_ = 0x4b756b75;
    float glance_x_ = 0;
    float glance_y_ = 0;
    int look_x_ = 0;
    int look_y_ = 0;
    uint32_t drawn_pixels_ = 0;
    Antic antic_ = Antic::kNone;
    uint32_t antic_at_ = 5000;
    float last_gaze_x_ = 0;
    float squash_ = 0;
    Pose pose_ = {};
    Shape shapes_[kShapes];
};

}  // namespace kuku
