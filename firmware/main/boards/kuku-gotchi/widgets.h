// The widgets: a list of tiles, a countdown timer, three alarms and an offline toy (Dino run).
// Opened with a swipe up from the bottom edge, or a swipe sideways on the face while widgets are unlocked.
// Arrows in the header step through the widgets; the list button goes back to the tiles.
// Depends on LVGL, timer.h, alarm.h and toys.h only.
#pragma once

#include <lvgl.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "alarm.h"
#include "face.h"
#include "pet.h"
#include "safe_area.h"
#include "timer.h"
#include "toys.h"

namespace kuku {

struct WidgetHooks {
    std::function<int64_t()> now_ms;                  // a steady millisecond clock
    std::function<void()> toggle_lock;                // the Lock tile
    std::function<void(int)> dino_best_changed;
    int dino_best = 0;
    std::function<void(const char*)> music_action;    // "pause", "resume", "prev", "next", "stop"
    Pet* pet = nullptr;
    std::function<void(const char*)> pet_action;      // "play" or "pat", for the face and the saved need
    bool locked = false;                              // widgets locked: only faces
};

class WidgetScreen {
public:
    enum class Page { kList, kTimer, kAlarms, kDino, kPet, kMusic };
    static constexpr int kPages = 6;

    // `big` draws the clock, countdown and alarm times.
    void Create(lv_obj_t* parent, int width, int height, const lv_font_t* big, Timer* timer, AlarmClock* alarms,
                WidgetHooks hooks);
    // Both are called with the screen locked.
    void Open(Page page = Page::kList);
    void Close();
    bool IsOpen() const { return open_; }
    // Moves the pet's face on; called often while the screen is on.
    void TickPetFace(uint32_t now_ms) { if (open_ && page_ == Page::kPet) pet_face_.Tick(now_ms); }
    // The ringing screen for an alarm or a finished timer: flashing, with a swinging bell. Tap to stop is the
    // board's job; this only draws.
    void ShowRing(const char* title, const char* text);
    void HideRing();
    // The song on the Music page: state 0 nothing playing, 1 playing, 2 paused.
    void SetMusic(const std::string& name, int state);
    // The Lock tile shows the state.
    void SetLocked(bool locked);

private:
    lv_obj_t* AddButton(lv_obj_t* parent, const char* text, int x, int y, int width, int height,
                        std::function<void()> action, bool repeat = false);
    lv_obj_t* AddPage();
    void BuildList();
    void ShowPage(Page page);
    void Step(int direction);  // next (+1) or previous (-1) widget; the list is part of the cycle
    bool IsToy() const { return page_ == Page::kDino; }
    void Refresh();

    lv_obj_t* root_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* countdown_ = nullptr;
    lv_obj_t* state_ = nullptr;
    lv_obj_t* start_ = nullptr;
    lv_obj_t* lock_label_ = nullptr;
    lv_obj_t* list_page_ = nullptr;
    lv_obj_t* timer_page_ = nullptr;
    lv_obj_t* alarm_page_ = nullptr;
    lv_obj_t* alarm_time_[AlarmClock::kSlots] = {};
    lv_obj_t* alarm_mode_[AlarmClock::kSlots] = {};
    lv_timer_t* ticker_ = nullptr;
    lv_obj_t* pet_page_ = nullptr;
    int pet_taps_ = 0;  // picks the next face the pet makes
    lv_obj_t* pet_fun_ = nullptr;
    lv_obj_t* music_page_ = nullptr;
    lv_obj_t* music_name_ = nullptr;
    lv_obj_t* music_state_ = nullptr;
    lv_obj_t* music_pause_ = nullptr;
    std::string music_title_;
    int music_mode_ = 0;
    lv_obj_t* ring_ = nullptr;
    lv_obj_t* ring_title_ = nullptr;
    lv_obj_t* ring_text_ = nullptr;
    lv_obj_t* ring_bell_ = nullptr;
    lv_timer_t* ring_timer_ = nullptr;
    uint32_t ring_ticks_ = 0;
    std::vector<std::unique_ptr<std::function<void()>>> actions_;
    DinoToy dino_;
    Face pet_face_;  // the pet on its own page: shows how it feels and reacts to care
    Timer* timer_ = nullptr;
    AlarmClock* alarms_ = nullptr;
    WidgetHooks hooks_;
    Page page_ = Page::kList;
    int width_ = 0;
    int height_ = 0;
    bool open_ = false;
    bool locked_ = false;
};

}  // namespace kuku
