#include "widgets.h"

#include <cstdio>
#include <ctime>
#include <string>
#include <algorithm>

namespace kuku {
namespace {
constexpr uint32_t kBackground = 0x121833;
constexpr uint32_t kBackgroundEnd = 0x0B0F22;
constexpr uint32_t kRaised = 0x252E57;
constexpr uint32_t kAccent = 0x7158D6;
constexpr uint32_t kBlue = 0x28BCFF;
constexpr uint32_t kText = 0xEFEDFF;
constexpr uint32_t kMuted = 0xA8A4CC;
constexpr uint32_t kOutline = 0x3A4580;
constexpr uint32_t kDone = 0xFF6B6B;

void Plain(lv_obj_t* object) {
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
}

struct Entry {
    const char* name;
    const char* symbol;
};
// In the order the arrows step through them (the list comes first).
const Entry kEntries[WidgetScreen::kPages] = {{"Widgets", LV_SYMBOL_LIST}, {"Timer", LV_SYMBOL_REFRESH}, {"Alarms", LV_SYMBOL_BELL}, {"Dino run", LV_SYMBOL_RIGHT}, {"Pet", LV_SYMBOL_HOME}, {"Music", LV_SYMBOL_AUDIO}};
}  // namespace

void WidgetScreen::Create(lv_obj_t* parent, int width, int height, const lv_font_t* big, Timer* timer,
                          AlarmClock* alarms, WidgetHooks hooks) {
    width_ = width;
    height_ = height;
    timer_ = timer;
    alarms_ = alarms;
    hooks_ = std::move(hooks);
    locked_ = hooks_.locked;
    root_ = lv_obj_create(parent);
    Plain(root_);
    lv_obj_set_size(root_, width, height);
    lv_obj_set_style_bg_color(root_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_grad_color(root_, lv_color_hex(kBackgroundEnd), 0);
    lv_obj_set_style_bg_grad_dir(root_, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(root_, lv_color_hex(kText), 0);
    lv_obj_set_style_text_font(root_, &lv_font_montserrat_14, 0);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);  // nothing behind receives taps
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    // Off the toys (which use swipes and drags themselves): down closes, left and right step through the widgets.
    lv_obj_add_event_cb(
        root_,
        [](lv_event_t* event) {
            auto* self = static_cast<WidgetScreen*>(lv_event_get_user_data(event));
            lv_indev_t* input = lv_indev_active();
            if (input == nullptr || self->IsToy()) return;
            const lv_dir_t direction = lv_indev_get_gesture_dir(input);
            if (direction == LV_DIR_BOTTOM) {
                lv_indev_wait_release(input);
                self->Close();
            } else if (direction == LV_DIR_LEFT || direction == LV_DIR_RIGHT) {
                lv_indev_wait_release(input);
                self->Step(direction == LV_DIR_LEFT ? 1 : -1);
            }
        },
        LV_EVENT_GESTURE, this);

    // Header, clear of the rounded corners: the name, then previous, next, list and close.
    const int side = SafeInset(6, 36, height);
    title_ = lv_label_create(root_);
    lv_obj_set_style_text_color(title_, lv_color_hex(kBlue), 0);
    lv_obj_set_pos(title_, SafeInset(13, 27, height, 12), 14);
    constexpr int kButton = 36, kGap = 4;
    int x = width - side - kButton;
    AddButton(root_, LV_SYMBOL_CLOSE, x, 6, kButton, 30, [this]() { Close(); });
    x -= kButton + kGap;
    AddButton(root_, LV_SYMBOL_LIST, x, 6, kButton, 30, [this]() { ShowPage(Page::kList); });
    x -= kButton + kGap;
    AddButton(root_, LV_SYMBOL_RIGHT, x, 6, kButton, 30, [this]() { Step(1); });
    x -= kButton + kGap;
    AddButton(root_, LV_SYMBOL_LEFT, x, 6, kButton, 30, [this]() { Step(-1); });

    list_page_ = AddPage();
    BuildList();

    // Timer page: the time left, three buttons that add time, and one big Start button.
    timer_page_ = AddPage();
    countdown_ = lv_label_create(timer_page_);
    lv_obj_set_width(countdown_, width);
    lv_obj_set_style_text_font(countdown_, big, 0);
    lv_obj_set_style_text_align(countdown_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(countdown_, 0, 56);
    state_ = lv_label_create(timer_page_);
    lv_obj_set_width(state_, width);
    lv_obj_set_style_text_color(state_, lv_color_hex(kMuted), 0);
    lv_obj_set_style_text_align(state_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state_, 0, 98);
    const int add_x = SafeInset(124, 164, height);
    const int add_width = (width - 2 * add_x - 16) / 3;
    const int adds[] = {60, 300, 600};
    const char* add_names[] = {"+1 min", "+5 min", "+10 min"};
    for (int i = 0; i < 3; ++i) {
        const int seconds = adds[i];
        AddButton(timer_page_, add_names[i], add_x + i * (add_width + 8), 124, add_width, 40,
                  [this, seconds]() { timer_->Add(seconds, hooks_.now_ms()); Refresh(); });
    }
    const int foot = SafeInset(176, 220, height);
    const int reset_width = 76;
    start_ = AddButton(timer_page_, "", foot, 176, width - 2 * foot - reset_width - 8, 44, [this]() {
        const int64_t now = hooks_.now_ms();
        if (timer_->state() == Timer::State::kRunning) timer_->Pause(now);
        else timer_->Start(now);
        Refresh();
    });
    lv_obj_set_style_bg_color(start_, lv_color_hex(kAccent), 0);
    AddButton(timer_page_, "Reset", width - foot - reset_width, 176, reset_width, 44,
              [this]() { timer_->Reset(); Refresh(); });

    // Alarm page: three rows. The time, +1h and +5m (they repeat while held and wrap round), and one
    // button that switches the alarm Off, Once or Daily.
    alarm_page_ = AddPage();
    const int row_x = SafeInset(48, 196, height);
    const int row_width = width - 2 * row_x;
    constexpr int kRowHeight = 44, kTime = 102, kStepWidth = 46, kRowGap = 5;
    for (int i = 0; i < AlarmClock::kSlots; ++i) {
        const int y = 48 + i * (kRowHeight + 6);
        alarm_time_[i] = lv_label_create(alarm_page_);
        lv_obj_set_width(alarm_time_[i], kTime);
        lv_obj_set_style_text_align(alarm_time_[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(alarm_time_[i], row_x, y + 12);
        int x = row_x + kTime + kRowGap;
        AddButton(alarm_page_, "+1h", x, y, kStepWidth, kRowHeight, [this, i]() { alarms_->Step(i, 60); Refresh(); }, true);
        x += kStepWidth + kRowGap;
        AddButton(alarm_page_, "+5m", x, y, kStepWidth, kRowHeight, [this, i]() { alarms_->Step(i, 5); Refresh(); }, true);
        x += kStepWidth + kRowGap;
        alarm_mode_[i] = AddButton(alarm_page_, "", x, y, row_x + row_width - x, kRowHeight,
                                   [this, i]() { alarms_->CycleMode(i); Refresh(); });
    }

    // Pet page: the pet's own face (the full face, shown smaller), how much fun it has had, and two ways to care for it.
    pet_page_ = AddPage();
    {
        pet_face_.Create(pet_page_, width, height);
        pet_face_.SetStyle(Style::kRobo);
        pet_face_.SetScaled(true);
        if (lv_obj_t* canvas = pet_face_.canvas()) {
            // Shrunk to under half size, with the middle of the picture at the middle of the space under the header.
            lv_image_set_pivot(canvas, width / 2, height / 2);
            lv_image_set_scale(canvas, 120);
            lv_obj_set_pos(canvas, 0, 36 + 57 - height / 2);
            lv_obj_remove_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
        }
        const int bar_x = SafeInset(150, 164, height, 40) + 50;
        const int bar_w = width - 2 * bar_x;
        lv_obj_t* name = lv_label_create(pet_page_);
        lv_label_set_text(name, "Fun");
        lv_obj_set_style_text_color(name, lv_color_hex(kMuted), 0);
        lv_obj_set_pos(name, bar_x - 42, 150);
        pet_fun_ = lv_bar_create(pet_page_);
        lv_obj_set_size(pet_fun_, bar_w, 12);
        lv_obj_set_pos(pet_fun_, bar_x, 153);
        lv_obj_set_style_bg_color(pet_fun_, lv_color_hex(kRaised), 0);
        lv_obj_set_style_bg_color(pet_fun_, lv_color_hex(0x6DE3A0), LV_PART_INDICATOR);
        lv_bar_set_range(pet_fun_, 0, 100);
        const int x0 = SafeInset(178, 222, height);
        const int w2 = (width - 2 * x0 - 8) / 2;
        const char* labels[] = {"Play", "Pat"};
        const Expression play_faces[] = {Expression::kLaughing, Expression::kExcited, Expression::kWink, Expression::kCool};
        const Expression pat_faces[] = {Expression::kLoving, Expression::kShy, Expression::kHappy};
        for (int i = 0; i < 2; ++i) {
            const char* what = i == 0 ? "play" : "pat";
            AddButton(pet_page_, labels[i], x0 + i * (w2 + 8), 178, w2, 42, [this, what, i, play_faces, pat_faces]() {
                if (hooks_.pet_action) hooks_.pet_action(what);
                const int taps = pet_taps_++;
                pet_face_.React(i == 0 ? play_faces[taps % 4] : pat_faces[taps % 3], 2500);
                Refresh();
            });
        }
    }

    // Music page: the song, its state and the controls. The songs come from the website.
    music_page_ = AddPage();
    music_name_ = lv_label_create(music_page_);
    lv_obj_set_width(music_name_, width - 2 * SafeInset(50, 90, height, 20));
    lv_label_set_long_mode(music_name_, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(music_name_, big, 0);
    lv_obj_set_style_text_align(music_name_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(music_name_, SafeInset(50, 90, height, 20), 54);
    music_state_ = lv_label_create(music_page_);
    lv_obj_set_width(music_state_, width - 2 * 24);
    lv_obj_set_style_text_color(music_state_, lv_color_hex(kMuted), 0);
    lv_obj_set_style_text_align(music_state_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(music_state_, 24, 98);
    {
        const int x0 = SafeInset(130, 178, height);
        const int w4 = (width - 2 * x0 - 3 * 8) / 4;
        auto act = [this](const char* what) { if (hooks_.music_action) hooks_.music_action(what); };
        AddButton(music_page_, LV_SYMBOL_PREV, x0, 130, w4, 46, [act]() { act("prev"); });
        music_pause_ = AddButton(music_page_, "", x0 + (w4 + 8), 130, w4, 46,
                                 [this, act]() { act(music_mode_ == 2 ? "resume" : "pause"); });
        lv_obj_set_style_bg_color(music_pause_, lv_color_hex(kAccent), 0);
        AddButton(music_page_, LV_SYMBOL_NEXT, x0 + 2 * (w4 + 8), 130, w4, 46, [act]() { act("next"); });
        AddButton(music_page_, LV_SYMBOL_STOP, x0 + 3 * (w4 + 8), 130, w4, 46, [act]() { act("stop"); });
    }
    SetMusic("", 0);

    // The toys fill the area under the header.
    dino_.Create(root_, width, height, hooks_.dino_best, hooks_.dino_best_changed);
    // The header sits above the toys.
    lv_obj_move_to_index(dino_.root(), 0);

    // The ringing screen sits over everything.
    ring_ = lv_obj_create(parent);
    Plain(ring_);
    lv_obj_set_size(ring_, width, height);
    lv_obj_set_style_bg_opa(ring_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(ring_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_flag(ring_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(ring_, LV_OBJ_FLAG_HIDDEN);
    ring_bell_ = lv_label_create(ring_);
    lv_label_set_text(ring_bell_, LV_SYMBOL_BELL);
    lv_obj_set_style_text_font(ring_bell_, &lv_font_montserrat_14, 0);
    lv_obj_set_style_transform_scale(ring_bell_, 640, 0);
    lv_obj_set_style_transform_pivot_x(ring_bell_, 8, 0);
    lv_obj_set_style_transform_pivot_y(ring_bell_, 2, 0);
    lv_obj_set_pos(ring_bell_, width / 2 - 8, 30);
    ring_title_ = lv_label_create(ring_);
    lv_obj_set_width(ring_title_, width);
    lv_obj_set_style_text_font(ring_title_, big, 0);
    lv_obj_set_style_text_align(ring_title_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(ring_title_, 0, 92);
    ring_text_ = lv_label_create(ring_);
    lv_obj_set_width(ring_text_, width);
    lv_obj_set_style_text_font(ring_text_, big, 0);
    lv_obj_set_style_text_align(ring_text_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(ring_text_, 0, 130);
    lv_obj_t* hint = lv_label_create(ring_);
    lv_obj_set_width(hint, width);
    lv_label_set_text(hint, "Tap to stop");
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0xFFD9DF), 0);
    lv_obj_set_pos(hint, 0, 190);
    ring_timer_ = lv_timer_create(
        [](lv_timer_t* timer) {
            auto* self = static_cast<WidgetScreen*>(lv_timer_get_user_data(timer));
            ++self->ring_ticks_;
            lv_obj_set_style_bg_color(self->ring_, lv_color_hex((self->ring_ticks_ / 4) % 2 ? 0x8E1B30 : 0x3A0F1A), 0);
            // The bell swings about 20 degrees either way, a few times a second.
            const int swing = (self->ring_ticks_ % 4 < 2) ? 220 : -220;
            lv_obj_set_style_transform_rotation(self->ring_bell_, swing, 0);
        },
        100, this);
    lv_timer_pause(ring_timer_);

    ShowPage(Page::kList);
    ticker_ = lv_timer_create(
        [](lv_timer_t* timer) { static_cast<WidgetScreen*>(lv_timer_get_user_data(timer))->Refresh(); }, 250, this);
    lv_timer_pause(ticker_);
}

void WidgetScreen::ShowRing(const char* title, const char* text) {
    if (ring_ == nullptr) return;
    lv_label_set_text(ring_title_, title);
    lv_label_set_text(ring_text_, text);
    ring_ticks_ = 0;
    lv_obj_remove_flag(ring_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(ring_);
    lv_timer_resume(ring_timer_);
}

void WidgetScreen::HideRing() {
    if (ring_ == nullptr) return;
    lv_timer_pause(ring_timer_);
    lv_obj_add_flag(ring_, LV_OBJ_FLAG_HIDDEN);
}

void WidgetScreen::SetMusic(const std::string& name, int state) {
    if (music_page_ == nullptr) return;
    music_title_ = name;
    music_mode_ = state;
    lv_label_set_text(music_name_, state == 0 ? "No song" : name.c_str());
    lv_label_set_text(music_state_, state == 0 ? "Choose songs on the website's Music tab, then pick My AI Pet."
                                               : state == 2 ? "Paused" : "Playing");
    lv_label_set_text(lv_obj_get_child(music_pause_, 0), state == 2 ? LV_SYMBOL_PLAY : LV_SYMBOL_PAUSE);
}

void WidgetScreen::BuildList() {
    // Tiles in rows of three; the last one locks and unlocks the widgets.
    constexpr int kColumns = 3, kGap = 8, kTileHeight = 50, kRowGap = 6, kTop = 42;
    const int tile_width = (width_ - 2 * 20 - (kColumns - 1) * kGap) / kColumns;
    const auto place = [&](int slot, const char* text, std::function<void()> action) {
        const int x = 20 + (slot % kColumns) * (tile_width + kGap);
        const int y = kTop + (slot / kColumns) * (kTileHeight + kRowGap);
        lv_obj_t* tile = AddButton(list_page_, "", x, y, tile_width, kTileHeight, std::move(action));
        lv_obj_t* label = lv_obj_get_child(tile, 0);
        lv_label_set_text(label, text);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        return label;
    };
    for (int i = 1; i < kPages; ++i) {
        const Page target = static_cast<Page>(i);
        lv_obj_t* label = place(i - 1, "", [this, target]() { ShowPage(target); });
        lv_label_set_text_fmt(label, "%s\n%s", kEntries[i].symbol, kEntries[i].name);
    }
    lock_label_ = place(kPages - 1, "", [this]() { if (hooks_.toggle_lock) hooks_.toggle_lock(); });
    SetLocked(locked_);
}

void WidgetScreen::SetLocked(bool locked) {
    locked_ = locked;
    if (lock_label_ == nullptr) return;
    lv_label_set_text(lock_label_, locked ? LV_SYMBOL_EYE_CLOSE "\nLocked" : LV_SYMBOL_EYE_OPEN "\nUnlocked");
}

lv_obj_t* WidgetScreen::AddPage() {
    lv_obj_t* page = lv_obj_create(root_);
    Plain(page);
    lv_obj_set_size(page, width_, height_);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_CLICKABLE);  // touches reach the buttons and the screen behind
    lv_obj_add_flag(page, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    return page;
}

lv_obj_t* WidgetScreen::AddButton(lv_obj_t* parent, const char* text, int x, int y, int width, int height,
                                  std::function<void()> action, bool repeat) {
    lv_obj_t* button = lv_button_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(kRaised), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(kAccent), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(kOutline), 0);
    lv_obj_set_style_border_color(button, lv_color_hex(kText), LV_STATE_PRESSED);
    lv_obj_add_flag(button, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_t* label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    actions_.push_back(std::make_unique<std::function<void()>>(std::move(action)));
    auto run = [](lv_event_t* event) { (*static_cast<std::function<void()>*>(lv_event_get_user_data(event)))(); };
    // A held button repeats; a plain click is not also fired when a long press ends.
    lv_obj_add_event_cb(button, run, repeat ? LV_EVENT_SHORT_CLICKED : LV_EVENT_CLICKED, actions_.back().get());
    if (repeat) lv_obj_add_event_cb(button, run, LV_EVENT_LONG_PRESSED_REPEAT, actions_.back().get());
    return button;
}

void WidgetScreen::ShowPage(Page page) {
    dino_.Close();
    page_ = page;
    const auto show = [](lv_obj_t* object, bool on) {
        if (on) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    };
    show(list_page_, page == Page::kList);
    show(timer_page_, page == Page::kTimer);
    show(alarm_page_, page == Page::kAlarms);
    show(music_page_, page == Page::kMusic);
    show(pet_page_, page == Page::kPet);
    lv_label_set_text_fmt(title_, "%s  %s", kEntries[static_cast<int>(page)].symbol, kEntries[static_cast<int>(page)].name);
    if (open_) {
        if (page == Page::kDino) dino_.Open();
    }
    Refresh();
}

void WidgetScreen::Step(int direction) {
    const int next = (static_cast<int>(page_) + direction + kPages) % kPages;
    ShowPage(static_cast<Page>(next));
}

void WidgetScreen::Open(Page page) {
    if (root_ == nullptr) return;
    if (open_) {
        ShowPage(page);
        return;
    }
    open_ = true;
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(root_);
    ShowPage(page);
    lv_timer_resume(ticker_);
}

void WidgetScreen::Close() {
    if (!open_) return;
    open_ = false;
    dino_.Close();
    lv_timer_pause(ticker_);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
}

void WidgetScreen::Refresh() {
    if (!open_) return;
    if (!IsToy()) {  // the header shows the time of day
        const time_t now = time(nullptr);
        const struct tm* local = localtime(&now);
        const Entry& entry = kEntries[static_cast<int>(page_)];
        if (local != nullptr && local->tm_year >= 2025 - 1900) {
            lv_label_set_text_fmt(title_, "%s  %s    %s", entry.symbol, entry.name,
                                  AlarmClock::ClockText(local->tm_hour * 60 + local->tm_min).c_str());
        } else {
            lv_label_set_text_fmt(title_, "%s  %s", entry.symbol, entry.name);
        }
    }
    if (page_ == Page::kPet && hooks_.pet != nullptr) {
        using Mood = Pet::Mood;
        const Mood mood = hooks_.pet->mood();
        pet_face_.SetExpression(mood == Mood::kHappy ? Expression::kNeutral
                                : mood == Mood::kBored ? Expression::kBored : Expression::kSad);
        lv_bar_set_value(pet_fun_, hooks_.pet->fun(), LV_ANIM_OFF);
        lv_obj_set_style_bg_color(pet_fun_, lv_color_hex(hooks_.pet->fun() < Pet::kLow ? 0xFF6B6B : 0x6DE3A0), LV_PART_INDICATOR);
    } else if (page_ == Page::kAlarms) {
        const char* modes[] = {"Off", "Once", "Daily"};
        for (int i = 0; i < AlarmClock::kSlots; ++i) {
            const AlarmClock::Slot slot = alarms_->Get(i);
            const bool on = slot.mode != AlarmClock::Mode::kOff;
            lv_label_set_text(alarm_time_[i], AlarmClock::ClockText(slot.minute).c_str());
            lv_obj_set_style_text_color(alarm_time_[i], lv_color_hex(on ? kText : kMuted), 0);
            lv_label_set_text(lv_obj_get_child(alarm_mode_[i], 0), modes[static_cast<int>(slot.mode)]);
            lv_obj_set_style_bg_color(alarm_mode_[i], lv_color_hex(on ? kAccent : kRaised), 0);
        }
    } else if (page_ == Page::kTimer) {
        char text[32];
        const int64_t ms = hooks_.now_ms();
        const Timer::State state = timer_->state();
        const int left = timer_->RemainingSeconds(ms);
        std::snprintf(text, sizeof(text), "%02d:%02d", left / 60, left % 60);
        lv_label_set_text(countdown_, text);
        lv_obj_set_style_text_color(countdown_, lv_color_hex(state == Timer::State::kDone ? kDone : kText), 0);
        const char* names[] = {"Add some time", "Running", "Paused", "Time is up!"};
        lv_label_set_text(state_, names[static_cast<int>(state)]);
        lv_label_set_text(lv_obj_get_child(start_, 0),
                          state == Timer::State::kRunning ? LV_SYMBOL_PAUSE "  Pause" : LV_SYMBOL_PLAY "  Start");
    }
}

}  // namespace kuku
