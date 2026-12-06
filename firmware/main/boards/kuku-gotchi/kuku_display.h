// The standard screen (status bar, subtitles) with Kuku's face in place of the emoji,
// the pull-down control panel, the Cancel / Repeat button, and website messages.
#pragma once

#include "assets/lang_config.h"
#include "display/lcd_display.h"
#include "display/lvgl_display/lvgl_theme.h"
#include "face.h"
#include "message_card.h"
#include "picture_card.h"
#include "panel.h"
#include "alarm.h"
#include "timer.h"
#include "widgets.h"

#include <esp_log.h>
#include <esp_timer.h>

#include <atomic>
#include <cstring>
#include <functional>
#include <memory>
#include <string>

// Large letters for website messages. The 20 pixel font draws everything else.
LV_FONT_DECLARE(font_noto_sans_basic_30_4);

// The latest touch, in screen coordinates, shared between the input task and LVGL.
struct TouchPoint {
    static uint32_t Pack(bool pressed, int x, int y) {
        return (pressed ? 0x80000000u : 0) | (static_cast<uint32_t>(y & 0x7fff) << 16) | static_cast<uint32_t>(x & 0xffff);
    }
    std::atomic<uint32_t> value{0};
};

class KukuDisplay : public SpiLcdDisplay {
public:
    enum class Action { kNone, kCancel, kRepeat };

    using SpiLcdDisplay::SpiLcdDisplay;

    // Must be called before SetupUI. `on_action` runs on the screen task.
    void Connect(kuku::PanelHost* host, const TouchPoint* touch, kuku::Timer* timer, kuku::AlarmClock* alarms,
                 kuku::WidgetHooks hooks, std::function<void(Action)> on_action) {
        panel_ = std::make_unique<kuku::ControlPanel>(*host);
        touch_ = touch;
        timer_ = timer;
        alarms_ = alarms;
        widget_hooks_ = std::move(hooks);
        on_action_ = std::move(on_action);
    }

    void SetupUI() override {
        // The face is drawn for a dark background.
        if (auto* dark = LvglThemeManager::GetInstance().GetTheme("dark")) {
            current_theme_ = dark;
        }
        SpiLcdDisplay::SetupUI();
        DisplayLockGuard lock(this);
        // The status icons sit in the top corners, which the rounded screen cuts off.
        if (top_bar_ != nullptr) {
            const int side = kuku::SafeInset(4, 22, height_);
            lv_obj_set_style_pad_left(top_bar_, side, 0);
            lv_obj_set_style_pad_right(top_bar_, side, 0);
        }
        lv_obj_set_style_opa(emoji_box_, LV_OPA_TRANSP, 0);
        lv_obj_t* root = lv_obj_create(lv_screen_active());
        lv_obj_remove_style_all(root);
        lv_obj_set_size(root, width_, height_);
        lv_obj_set_style_bg_color(root, lv_color_hex(0x0B1026), 0);
        lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
        lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
        // Above the background, below the status bar and subtitles.
        lv_obj_move_to_index(root, lv_obj_get_index(emoji_box_));
        face_.Create(root, width_, height_);
        face_.SetStyle(kuku::Style::kRobo);
        // A small music note beside the eyes while a song plays; it bobs up and down.
        music_note_ = lv_label_create(root);
        lv_label_set_text(music_note_, LV_SYMBOL_AUDIO);
        lv_obj_set_style_text_font(music_note_, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(music_note_, lv_color_hex(0x6DE3A0), 0);
        lv_obj_set_style_transform_scale(music_note_, 512, 0);
        lv_obj_set_pos(music_note_, width_ - 96, 52);
        lv_obj_add_flag(music_note_, LV_OBJ_FLAG_HIDDEN);
        lv_anim_t bob;
        lv_anim_init(&bob);
        lv_anim_set_var(&bob, music_note_);
        lv_anim_set_exec_cb(&bob, [](void* object, int32_t value) { lv_obj_set_y(static_cast<lv_obj_t*>(object), value); });
        lv_anim_set_values(&bob, 52, 40);
        lv_anim_set_duration(&bob, 500);
        lv_anim_set_reverse_duration(&bob, 500);
        lv_anim_set_repeat_count(&bob, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&bob);
        // Under the Cancel button and the panel, so both stay usable.
        message_.Create(lv_layer_top(), width_, height_, &font_noto_sans_basic_30_4);
        picture_.Create(lv_layer_top(), width_, height_);
        CreateActionButton();
        if (timer_ != nullptr && alarms_ != nullptr) {
            widget_hooks_.now_ms = []() { return static_cast<int64_t>(esp_timer_get_time() / 1000); };
            widgets_.Create(lv_layer_top(), width_, height_, &font_noto_sans_basic_30_4, timer_, alarms_,
                            widget_hooks_);
        }
        if (panel_) {
            panel_->Create(lv_layer_top(), width_, height_, NameFont());
        }
        if (touch_ != nullptr) {
            input_ = lv_indev_create();
            lv_indev_set_type(input_, LV_INDEV_TYPE_POINTER);
            lv_indev_set_user_data(input_, const_cast<TouchPoint*>(touch_));
            lv_indev_set_read_cb(input_, [](lv_indev_t* input, lv_indev_data_t* data) {
                const uint32_t value = static_cast<TouchPoint*>(lv_indev_get_user_data(input))->value;
                data->point.x = value & 0xffff;
                data->point.y = (value >> 16) & 0x7fff;
                data->state = (value & 0x80000000u) ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
            });
        }
#if CONFIG_KUKU_CORNER_TEST
        DrawCornerRuler();
#endif
        ready_ = true;
        lv_timer_create(
            [](lv_timer_t* timer) { static_cast<KukuDisplay*>(lv_timer_get_user_data(timer))->DrawFace(); }, 16, this);
        lv_timer_create(
            [](lv_timer_t* timer) {
                auto* self = static_cast<KukuDisplay*>(lv_timer_get_user_data(timer));
                if (self->panel_) self->panel_->Refresh();
            },
            1000, this);
    }

    bool SetEmotion(const char* emotion) override {
        DisplayLockGuard lock(this);
        if (!ready_) return false;
        face_.SetExpression(kuku::ExpressionFromName(emotion));
        return true;
    }

    void SetStatus(const char* status) override {
        {
            DisplayLockGuard lock(this);
            const bool listening = std::strcmp(status, Lang::Strings::LISTENING) == 0;
            const bool speaking = std::strcmp(status, Lang::Strings::SPEAKING) == 0;
            // Any other title, apart from the clock, is an alert such as a failed reply.
            const bool clock = std::strlen(status) == 5 && status[2] == ':';
            if (!listening && !speaking && !clock && std::strcmp(status, Lang::Strings::STANDBY) != 0 &&
                std::strcmp(status, Lang::Strings::CONNECTING) != 0) {
                ++alerts_;
            }
            if (ready_) {
                face_.SetActivity(listening  ? kuku::Activity::kListening
                                  : speaking ? kuku::Activity::kSpeaking
                                             : kuku::Activity::kIdle);
            }
        }
        SpiLcdDisplay::SetStatus(status);
    }

    // Counts alert titles shown, so a wait for a reply can end.
    uint32_t alerts() const { return alerts_; }

    void React(kuku::Expression expression, uint32_t duration_ms) {
        DisplayLockGuard lock(this);
        if (ready_) face_.React(expression, duration_ms);
    }

    void Look(int x, int y) {
        DisplayLockGuard lock(this);
        if (ready_) face_.Look(x, y);
    }

    void SetPetMood(kuku::Expression mood) {
        DisplayLockGuard lock(this);
        if (ready_) face_.SetMood(mood);
    }

    void SetSleeping(bool sleeping) {
        DisplayLockGuard lock(this);
        if (ready_) face_.SetSleeping(sleeping);
    }

    void OpenPanel() {
        DisplayLockGuard lock(this);
        if (!ready_ || !panel_ || panel_->IsOpen()) return;
        // The finger that pulled the panel down must not also press something on it.
        if (input_ != nullptr) lv_indev_wait_release(input_);
        panel_->SetNameFont(NameFont());
        panel_->Open();
    }

    void OpenWidgets(kuku::WidgetScreen::Page page = kuku::WidgetScreen::Page::kList) {
        DisplayLockGuard lock(this);
        if (!ready_) return;
        // The finger that swiped must not also press something on the screen.
        if (input_ != nullptr && !widgets_.IsOpen()) lv_indev_wait_release(input_);
        widgets_.Open(page);
    }

    void CloseWidgets() {
        DisplayLockGuard lock(this);
        if (ready_) widgets_.Close();
    }

    void SetMusic(const std::string& name, int state) {
        DisplayLockGuard lock(this);
        if (!ready_) return;
        widgets_.SetMusic(name, state);
        if (music_note_ == nullptr) return;
        if (state == 1) lv_obj_remove_flag(music_note_, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(music_note_, LV_OBJ_FLAG_HIDDEN);
    }

    void ShowRing(const char* title, const char* text) {
        DisplayLockGuard lock(this);
        if (ready_) { widgets_.Close(); widgets_.ShowRing(title, text); }
    }

    void HideRing() {
        DisplayLockGuard lock(this);
        if (ready_) widgets_.HideRing();
    }

    void SetWidgetsLocked(bool locked) {
        DisplayLockGuard lock(this);
        if (ready_) widgets_.SetLocked(locked);
    }

    bool WidgetsOpen() {
        DisplayLockGuard lock(this);
        return ready_ && widgets_.IsOpen();
    }

    bool PanelOpen() {
        DisplayLockGuard lock(this);
        return ready_ && panel_ && panel_->IsOpen();
    }

    void ShowScanResults(const std::vector<kuku::WifiNetwork>& networks) {
        DisplayLockGuard lock(this);
        if (ready_ && panel_) panel_->ShowScanResults(networks);
    }

    // On the panel when it is open, otherwise as a notification.
    void ShowPanelMessage(const std::string& message) {
        {
            DisplayLockGuard lock(this);
            if (ready_ && panel_ && panel_->IsOpen()) {
                panel_->ShowMessage(message);
                panel_->Refresh();
                return;
            }
        }
        ShowNotification(message);
    }

    void ShowAction(Action action) {
        DisplayLockGuard lock(this);
        if (!ready_ || action == action_) return;
        action_ = action;
        if (action == Action::kNone) {
            lv_obj_add_flag(action_button_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_label_set_text(action_label_, action == Action::kCancel ? LV_SYMBOL_CLOSE "  Cancel"
                                                                       : LV_SYMBOL_REFRESH "  Repeat");
            lv_obj_remove_flag(action_button_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    void ShowMessageCard(const std::string& text) {
        DisplayLockGuard lock(this);
        if (ready_) message_.Show(text);
    }

    void ShowPicture(uint8_t* pixels, size_t length, int width, int height, int stride) {
        DisplayLockGuard lock(this);
        if (ready_) { message_.Close(); widgets_.Close(); picture_.Show(pixels, length, width, height, stride); }
        else heap_caps_free(pixels);
    }

    void CloseMessageCard() {
        DisplayLockGuard lock(this);
        if (ready_) message_.Close();
    }

    bool MessageOpen() {
        DisplayLockGuard lock(this);
        return ready_ && (message_.IsOpen() || picture_.IsOpen());
    }

    // The touch in progress presses nothing, such as one that only wakes the screen.
    void IgnorePress() {
        DisplayLockGuard lock(this);
        if (ready_ && input_ != nullptr) lv_indev_wait_release(input_);
    }

    // True if a touch at this point belongs to the Cancel / Repeat button.
    bool OnActionButton(int x, int y) {
        DisplayLockGuard lock(this);
        if (!ready_ || action_ == Action::kNone) return false;
        lv_area_t area;
        lv_obj_get_coords(action_button_, &area);
        return x >= area.x1 - kTouchMargin && x <= area.x2 + kTouchMargin && y >= area.y1 - kTouchMargin &&
               y <= area.y2 + kTouchMargin;
    }

private:
    static constexpr int kTouchMargin = 8;

    // Also reports what drawing the face costs, every 20 seconds.
    void DrawFace() {
        const int64_t started = esp_timer_get_time();
        widgets_.TickPetFace(lv_tick_get());
        if (!message_.IsOpen() && !picture_.IsOpen()) face_.Tick(lv_tick_get());  // hidden behind a message or picture
        const int64_t now = esp_timer_get_time();
        const int64_t spent = now - started;
        busy_us_ += spent;
        if (spent > longest_us_) longest_us_ = spent;
        if (now - reported_us_ >= 20 * 1000 * 1000) {
            ESP_LOGI("KukuFace", "Drawing used %d%% of one core, longest frame %d ms, %u pixels a second",
                     static_cast<int>(busy_us_ * 100 / (now - reported_us_)), static_cast<int>(longest_us_ / 1000),
                     static_cast<unsigned>(face_.TakeDrawnPixels() * 1000000LL / (now - reported_us_)));
            reported_us_ = now;
            busy_us_ = longest_us_ = 0;
        }
    }

    const lv_font_t* NameFont() {
        return static_cast<LvglTheme*>(current_theme_)->text_font()->font();
    }

#if CONFIG_KUKU_CORNER_TEST
    // Diagnostic: 8 px squares, 7 per side, in each corner. Row and column 1 touch the screen edge.
    void DrawCornerRuler() {
        constexpr int kCell = 8, kCount = 7;
        for (int corner = 0; corner < 4; ++corner) {
            const bool right = corner & 1, bottom = corner & 2;
            for (int row = 0; row < kCount; ++row) {
                for (int column = 0; column < kCount; ++column) {
                    lv_obj_t* cell = lv_obj_create(lv_layer_top());
                    lv_obj_remove_style_all(cell);
                    lv_obj_remove_flag(cell, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
                    lv_obj_set_size(cell, kCell - 1, kCell - 1);
                    const int x = right ? width_ - (column + 1) * kCell : column * kCell;
                    const int y = bottom ? height_ - (row + 1) * kCell : row * kCell;
                    lv_obj_set_pos(cell, x, y);
                    lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, 0);
                    // Rows alternate colour so each can be counted; the first row and column are white.
                    lv_obj_set_style_bg_color(cell, lv_color_hex(row == 0 || column == 0 ? 0xFFFFFF : (row % 2 ? 0xFF3030 : 0x30FF60)), 0);
                }
            }
        }
    }
#endif

    void CreateActionButton() {
        action_button_ = lv_button_create(lv_layer_top());
        lv_obj_remove_style_all(action_button_);
        lv_obj_set_pos(action_button_, 8, 34);
        lv_obj_set_size(action_button_, 96, 34);
        lv_obj_set_ext_click_area(action_button_, kTouchMargin);
        lv_obj_set_style_radius(action_button_, 17, 0);
        lv_obj_set_style_bg_color(action_button_, lv_color_hex(0x252E57), 0);
        lv_obj_set_style_bg_color(action_button_, lv_color_hex(0x7158D6), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(action_button_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(action_button_, 1, 0);
        lv_obj_set_style_border_color(action_button_, lv_color_hex(0x3A4580), 0);
        action_label_ = lv_label_create(action_button_);
        lv_obj_set_style_text_font(action_label_, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(action_label_, lv_color_hex(0xEFEDFF), 0);
        lv_obj_center(action_label_);
        lv_obj_add_flag(action_button_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(
            action_button_,
            [](lv_event_t* event) {
                auto* self = static_cast<KukuDisplay*>(lv_event_get_user_data(event));
                if (self->on_action_) self->on_action_(self->action_);
            },
            LV_EVENT_CLICKED, this);
    }

    kuku::Face face_;
    kuku::MessageCard message_;
    kuku::PictureCard picture_;
    kuku::WidgetScreen widgets_;
    kuku::Timer* timer_ = nullptr;
    kuku::AlarmClock* alarms_ = nullptr;
    kuku::WidgetHooks widget_hooks_;
    std::unique_ptr<kuku::ControlPanel> panel_;
    const TouchPoint* touch_ = nullptr;
    std::function<void(Action)> on_action_;
    lv_indev_t* input_ = nullptr;
    lv_obj_t* action_button_ = nullptr;
    lv_obj_t* music_note_ = nullptr;
    lv_obj_t* action_label_ = nullptr;
    Action action_ = Action::kNone;
    std::atomic<uint32_t> alerts_{0};
    int64_t reported_us_ = 0;
    int64_t busy_us_ = 0;
    int64_t longest_us_ = 0;
    bool ready_ = false;
};
