// Kuku Gotchi board: Cheeko Gotchi hardware running Kuku OS.
#include "application.h"
#include "assets/lang_config.h"
#include "battery.h"
#include "button.h"
#include "codecs/box_audio_codec.h"
#include "config.h"
#include "gestures.h"
#include "jd9853_panel.h"
#include "kuku_display.h"
#include "mic_meter.h"
#include "alarm.h"
#include "music_player.h"
#include "lvgl_display/jpg/jpeg_to_image.h"
#include "http.h"
#include "system_info.h"
#include "timer.h"
#include "motion_sensor.h"
#include "settings.h"
#include "wifi_board.h"
#include "web_control.h"
#include "wifi_control.h"

#include <driver/i2c_master.h>
#include <driver/spi_common.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_app_desc.h>
#include <esp_log.h>
#include <cJSON.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>
#include <ctime>

#define TAG "KukuGotchi"

class KukuGotchiBoard : public WifiBoard, public kuku::PanelHost {
private:
    static constexpr int kI2cTimeoutMs = 50;
    static constexpr int64_t kReplyWaitMs = 30000;  // give up showing Cancel
    static constexpr int64_t kLockHoldMs = 1500;    // holding the face this long locks or unlocks the widgets
    static constexpr int64_t kRepeatShownMs = 20000;

    WifiControl wifi_;
    WebControl web_;
    std::atomic<bool> replied_{false};  // there is a reply to repeat
    int volume_before_mute_ = 70;
    TouchPoint touch_point_;
    int touch_x_ = 0;
    int touch_y_ = 0;
    // The current press: where it began and whether the face may react to it.
    bool press_active_ = false;
    bool press_for_screen_ = false;  // on the panel or a button
    bool press_from_top_ = false;
    bool press_on_message_ = false;
    int press_start_y_ = 0;
    int64_t wifi_checked_ms_ = 0;
    // Conversation, as far as the buttons need it.
    DeviceState seen_state_ = kDeviceStateUnknown;
    uint32_t seen_alerts_ = 0;
    std::atomic<int64_t> waiting_since_ms_{0};  // 0 = not waiting for a reply
    kuku::SpeechEnd speech_end_;
    kuku::Timer timer_;
    kuku::AlarmClock alarms_;
    uint32_t alarms_saved_version_ = 0;
    int64_t alarm_checked_ms_ = 0;
    std::atomic<bool> ring_is_alarm_{false};
    std::atomic<bool> beeping_{false};
    MusicPlayer music_;
    uint32_t timer_report_version_ = ~0u;  // the timer as last reported to the website
    int timer_report_left_ = 0;
    bool press_from_bottom_ = false;
    int press_start_x_ = 0;
    int64_t press_start_ms_ = 0;
    std::atomic<bool> widgets_locked_{false};  // locked: only faces, no widgets
    std::atomic<int> tilt_right_mg_{0};        // the toys read these: right edge down, tipped back
    std::atomic<int> tilt_up_mg_{0};
    std::atomic<int64_t> alarm_until_ms_{0};  // the finished timer rings until then or until a tap
    int64_t alarm_next_ms_ = 0;
    int64_t heard_logged_ms_ = 0;
    std::atomic<int64_t> repeat_until_ms_{0};
    std::atomic<bool> cancelled_{false};
    std::atomic<int> doze_minutes_{2};
    std::atomic<bool> picture_busy_{false};
    kuku::Pet pet_;
    int64_t pet_saved_ms_ = 0;
    uint32_t pet_saved_version_ = 0;
    int64_t pet_asked_ms_ = 0;
    int64_t last_tap_ms_ = 0;
    int64_t battery_checked_ms_ = 0;
    int64_t battery_warned_ms_ = 0;
    i2c_master_bus_handle_t i2c_bus_ = nullptr;
    i2c_master_dev_handle_t touch_ = nullptr;
    kuku::TouchTracker touch_tracker_;
    int64_t touch_seen_ms_ = 0;
    bool touch_down_ = false;
    MotionSensor motion_sensor_;
    kuku::MotionTracker motion_{{MOTION_SCREEN_AXIS, MOTION_SCREEN_SIGN, MOTION_LOOK_X_AXIS, MOTION_LOOK_X_SIGN,
                                 MOTION_LOOK_Y_AXIS, MOTION_LOOK_Y_SIGN}};
    std::atomic<int64_t> last_activity_ms_{0};
    std::atomic<int64_t> volume_key_ms_{-1000};
    bool sleeping_ = false;
    int look_x_ = 0;
    int look_y_ = 0;
    Button boot_button_;
    Button volume_up_button_;
    Button volume_down_button_;
    Button power_button_;
    KukuDisplay* display_ = nullptr;
    KukuBattery* battery_ = nullptr;
    bool power_button_armed_ = false;
    bool power_off_requested_ = false;

    // Must run first: without it the unit switches off on battery.
    void InitializePowerLatch() {
        gpio_set_level(POWER_LATCH_GPIO, 0);
        gpio_config_t config = {};
        config.pin_bit_mask = 1ULL << POWER_LATCH_GPIO;
        config.mode = GPIO_MODE_OUTPUT;
        ESP_ERROR_CHECK(gpio_config(&config));
    }

    void InitializeI2c() {
        i2c_master_bus_config_t config = {};
        config.i2c_port = I2C_NUM_0;
        config.sda_io_num = I2C_SDA_PIN;
        config.scl_io_num = I2C_SCL_PIN;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = 1;
        ESP_ERROR_CHECK(i2c_new_master_bus(&config, &i2c_bus_));
    }

    void InitializeDisplay() {
        spi_bus_config_t bus = {};
        bus.mosi_io_num = DISPLAY_SPI_MOSI_PIN;
        bus.miso_io_num = GPIO_NUM_NC;
        bus.sclk_io_num = DISPLAY_SPI_SCLK_PIN;
        bus.quadwp_io_num = GPIO_NUM_NC;
        bus.quadhd_io_num = GPIO_NUM_NC;
        bus.max_transfer_sz = DISPLAY_WIDTH * 40 * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_io_spi_config_t io = {};
        io.cs_gpio_num = DISPLAY_CS_PIN;
        io.dc_gpio_num = DISPLAY_DC_PIN;
        io.spi_mode = 0;
        io.pclk_hz = DISPLAY_SPI_CLOCK_HZ;
        io.trans_queue_depth = 10;
        io.lcd_cmd_bits = 8;
        io.lcd_param_bits = 8;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST, &io, &panel_io));

        esp_lcd_panel_handle_t panel = nullptr;
        esp_lcd_panel_dev_config_t config = {};
        config.reset_gpio_num = GPIO_NUM_NC;  // software reset
        config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;  // BGR swapped red and blue
        config.bits_per_pixel = 16;
        ESP_ERROR_CHECK(micropixel::platform::cheeko_gotchi::NewJd9853Panel(panel_io, config, &panel));
        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel, DISPLAY_SWAP_XY));
        ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y));
        ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel, DISPLAY_PANEL_GAP_X, DISPLAY_PANEL_GAP_Y));

        display_ = new KukuDisplay(panel_io, panel, DISPLAY_WIDTH, DISPLAY_HEIGHT, 0, 0,
                                   DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
    }

    static int64_t NowMs() { return esp_timer_get_time() / 1000; }

    void NoteActivity() { last_activity_ms_ = NowMs(); }

    // The CST810 does not acknowledge while dozing, so failed reads are ignored; a finger
    // not heard from for a while counts as lifted. Sets touch_x_/y_ in screen coordinates.
    void ReadTouch(int64_t now) {
        const uint8_t first_register = 0x01;  // gesture, fingers, x high, x low, y high, y low
        uint8_t data[6] = {};
        if (i2c_master_transmit_receive(touch_, &first_register, 1, data, sizeof(data), kI2cTimeoutMs) != ESP_OK) {
            if (touch_down_ && now - touch_seen_ms_ >= 200) touch_down_ = false;
        } else {
            touch_down_ = (data[1] & 0x0f) == 1;
            touch_seen_ms_ = now;
            if (touch_down_) {
                const int raw_x = ((data[2] & 0x0f) << 8) | data[3];
                const int raw_y = ((data[4] & 0x0f) << 8) | data[5];
                int x = TOUCH_SWAP_XY ? raw_y : raw_x;
                int y = TOUCH_SWAP_XY ? raw_x : raw_y;
                if (TOUCH_FLIP_X) x = DISPLAY_WIDTH - 1 - x;
                if (TOUCH_FLIP_Y) y = DISPLAY_HEIGHT - 1 - y;
                touch_x_ = x < 0 ? 0 : x >= DISPLAY_WIDTH ? DISPLAY_WIDTH - 1 : x;
                touch_y_ = y < 0 ? 0 : y >= DISPLAY_HEIGHT ? DISPLAY_HEIGHT - 1 : y;
            }
        }
        touch_point_.value = TouchPoint::Pack(touch_down_, touch_x_, touch_y_);
    }

    // Decides what a press means: the screen's own controls, pulling down the panel, or
    // playing with the face.
    void HandlePress(int64_t now) {
        ReadTouch(now);
        const bool panel_open = display_->PanelOpen() || display_->WidgetsOpen();
        if (touch_down_ && !press_active_) {
            press_active_ = true;
            press_start_y_ = touch_y_;
            press_start_x_ = touch_x_;
            press_start_ms_ = now;
            press_for_screen_ = panel_open || display_->OnActionButton(touch_x_, touch_y_);
            press_from_top_ = !press_for_screen_ && touch_y_ < PANEL_SWIPE_EDGE;
            press_from_bottom_ = !press_for_screen_ && !widgets_locked_ && touch_y_ >= DISPLAY_HEIGHT - PANEL_SWIPE_EDGE;
            // A message on the screen takes taps. The first one on a dimmed screen only wakes it.
            press_on_message_ = display_->MessageOpen();
            if (press_on_message_ && sleeping_) display_->IgnorePress();
            ESP_LOGI(TAG, "Touch at %d,%d", touch_x_, touch_y_);
            NoteActivity();
        }
        if (press_active_ && press_from_top_ && !press_for_screen_ && touch_down_ &&
            touch_y_ - press_start_y_ >= PANEL_SWIPE_DISTANCE) {
            ESP_LOGI(TAG, "Control panel opened");
            press_for_screen_ = true;
            SetSleeping(false);
            wifi_.Refresh();
            display_->OpenPanel();
        }
        // A swipe sideways across the face steps into the widgets, unless they are locked.
        const int slid_x = touch_x_ - press_start_x_;
        const int slid_y = touch_y_ - press_start_y_;
        const bool sideways = std::abs(slid_x) >= PANEL_SWIPE_DISTANCE && std::abs(slid_y) * 2 < std::abs(slid_x);
        if (press_active_ && touch_down_ && !press_for_screen_ && !press_from_top_ && !press_from_bottom_ &&
            !press_on_message_ && !widgets_locked_ && sideways) {
            ESP_LOGI(TAG, "Widgets opened sideways");
            press_for_screen_ = true;
            SetSleeping(false);
            display_->OpenWidgets(slid_x < 0 ? kuku::WidgetScreen::Page::kTimer : kuku::WidgetScreen::Page::kDino);
        }
        // Holding the face still for a while locks or unlocks the widgets.
        if (press_active_ && touch_down_ && !press_for_screen_ && !press_on_message_ &&
            now - press_start_ms_ >= kLockHoldMs && std::abs(slid_x) + std::abs(slid_y) < 25) {
            press_for_screen_ = true;
            SetWidgetsLocked(!widgets_locked_);
        }
        // A swipe up from the bottom edge opens the widgets.
        if (press_active_ && press_from_bottom_ && !press_for_screen_ && touch_down_ &&
            press_start_y_ - touch_y_ >= PANEL_SWIPE_DISTANCE) {
            ESP_LOGI(TAG, "Widgets opened");
            press_for_screen_ = true;
            SetSleeping(false);
            display_->OpenWidgets();
        }
        const kuku::Touch touch = touch_tracker_.Update(touch_down_, touch_x_, touch_y_, now);
        if (!touch_down_) press_active_ = false;
        if (press_for_screen_ || panel_open) return;
        if (press_on_message_) {
            if (touch != kuku::Touch::kNone) SetSleeping(false);
            return;
        }
        // A downward slide from the top edge is on its way to opening the panel.
        if ((press_from_top_ || press_from_bottom_) && touch != kuku::Touch::kTap) return;
        // A slide sideways is a swipe to the widgets, not a stroke, while they are unlocked.
        if (touch == kuku::Touch::kStroke && !widgets_locked_ && std::abs(slid_x) > 2 * std::abs(slid_y)) return;
        HandleTouch(touch);
    }

    void InitializeTouch() {
        i2c_device_config_t device = {};
        device.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        device.device_address = TOUCH_I2C_ADDRESS;
        device.scl_speed_hz = 100 * 1000;  // intermittently fails at 400 kHz
        ESP_ERROR_CHECK(i2c_master_bus_add_device(i2c_bus_, &device, &touch_));
        // The chip puts itself to sleep when untouched and loses the first touch that wakes it, so the screen
        // needed two taps. Ask it to stay awake (register 0xFE, as on the CST816 family it belongs to).
        const uint8_t stay_awake[2] = {0xFE, 0x01};
        const esp_err_t awake = i2c_master_transmit(touch_, stay_awake, sizeof(stay_awake), kI2cTimeoutMs);
        ESP_LOGI(TAG, "Touch chip auto-sleep off: %s", esp_err_to_name(awake));
    }

    void SetSleeping(bool sleeping) {
        if (sleeping == sleeping_) return;
        sleeping_ = sleeping;
        ESP_LOGI(TAG, "%s", sleeping ? "Dozing off" : "Waking up");
        display_->SetSleeping(sleeping);
        if (sleeping) {
            GetBacklight()->SetBrightness(KUKU_SLEEP_BRIGHTNESS);
        } else {
            GetBacklight()->RestoreBrightness();
        }
    }

    // Playful reactions, only while no conversation is going on.
    void React(const char* cause, kuku::Expression expression, uint32_t duration_ms) {
        NoteActivity();
        if (Application::GetInstance().GetDeviceState() != kDeviceStateIdle) return;
        ESP_LOGI(TAG, "Reaction: %s", cause);
        SetSleeping(false);
        display_->React(expression, duration_ms);
    }

    void HandleTouch(kuku::Touch touch) {
        switch (touch) {
            case kuku::Touch::kTap:
                ESP_LOGI(TAG, "Touch tap");
                NoteActivity();
                SetSleeping(false);
                // A tap silences the ringing timer and does nothing else.
                if (alarm_until_ms_ > 0) {
                    alarm_until_ms_ = 0;
                    StopRinging();
                    if (!ring_is_alarm_) timer_.Reset();
                    break;
                }
                // Music is playing: one touch only wakes the screen, so a stray one does nothing.
                // Two quick touches start a conversation; the song waits and goes on afterwards.
                if (music_.active() && Application::GetInstance().GetDeviceState() == kDeviceStateIdle) {
                    const int64_t now = NowMs();
                    const bool second = now - last_tap_ms_ < 700;
                    last_tap_ms_ = second ? 0 : now;
                    if (!second) break;
                }
                TapToTalk();
                break;
            case kuku::Touch::kStroke:
                React("stroke", kuku::Expression::kLoving, 2500);
                break;
            case kuku::Touch::kPoke:
                React("poke", kuku::Expression::kLaughing, 2000);
                break;
            case kuku::Touch::kNone:
                break;
        }
    }

    void HandleMotion(int64_t now) {
        kuku::Acceleration a;
        if (!motion_sensor_.Read(a)) return;
        {
            const int raw[3] = {a.x, a.y, a.z};
            tilt_right_mg_ = raw[MOTION_LOOK_X_AXIS] * MOTION_LOOK_X_SIGN;
            tilt_up_mg_ = raw[MOTION_LOOK_Y_AXIS] * MOTION_LOOK_Y_SIGN;
        }
        const kuku::Motion motion = motion_.Update(a, now);
#if CONFIG_KUKU_MOTION_LOG
        static int64_t logged = 0;
        if (now - logged >= 500) {
            logged = now;
            ESP_LOGI("Motion", "x=%d y=%d z=%d", a.x, a.y, a.z);
        }
#endif
        switch (motion) {
            case kuku::Motion::kShake:
                React("shake", kuku::Expression::kDizzy, 2500);
                break;
            case kuku::Motion::kPickUp:
                if (sleeping_) React("picked up", kuku::Expression::kHappy, 1800);
                NoteActivity();
                break;
            case kuku::Motion::kFaceUp:
                React("turned over", kuku::Expression::kHappy, 1800);
                break;
            case kuku::Motion::kFaceDown:
            case kuku::Motion::kNone:
                break;
        }
        int x = 0;
        int y = 0;
        motion_.Look(x, y);
        // Small changes are ignored so a resting unit does not redraw.
        if (std::abs(x - look_x_) >= 6 || std::abs(y - look_y_) >= 6 || ((x == 0 && y == 0) && (look_x_ || look_y_))) {
            look_x_ = x;
            look_y_ = y;
            display_->Look(x, y);
        }
    }

    // Shows Cancel while Kuku is listening, working or talking, and Repeat after a reply.
    void UpdateButtons(DeviceState state, int64_t now) {
        if (state != seen_state_) {
            if (state == kDeviceStateListening) {
                cancelled_ = false;
                repeat_until_ms_ = 0;
                waiting_since_ms_ = 0;
            } else if (state == kDeviceStateSpeaking) {
                replied_ = true;
                waiting_since_ms_ = 0;
                repeat_until_ms_ = 0;
            } else if (state == kDeviceStateIdle && seen_state_ == kDeviceStateSpeaking && !cancelled_) {
                repeat_until_ms_ = now + kRepeatShownMs;
            }
            seen_state_ = state;
        }
        const uint32_t alerts = display_->alerts();
        if (alerts != seen_alerts_) {
            seen_alerts_ = alerts;
            waiting_since_ms_ = 0;
        }
        const int64_t waiting_since = waiting_since_ms_;
        if (waiting_since != 0 && now - waiting_since >= kReplyWaitMs) waiting_since_ms_ = 0;

        auto action = KukuDisplay::Action::kNone;
        if (state == kDeviceStateListening || state == kDeviceStateSpeaking || state == kDeviceStateConnecting ||
            (state == kDeviceStateIdle && waiting_since_ms_ != 0)) {
            action = KukuDisplay::Action::kCancel;
        } else if (state == kDeviceStateIdle && now < repeat_until_ms_) {
            action = KukuDisplay::Action::kRepeat;
        }
        display_->ShowAction(action);
    }

    // Runs on the screen task.
    void HandleAction(KukuDisplay::Action action) {
        NoteActivity();
        if (action == KukuDisplay::Action::kCancel) {
            ESP_LOGI(TAG, "Cancel pressed");
            cancelled_ = true;
            waiting_since_ms_ = 0;
            repeat_until_ms_ = 0;
            Application::GetInstance().CancelConversation();
        } else if (action == KukuDisplay::Action::kRepeat) {
            ESP_LOGI(TAG, "Repeat pressed");
            repeat_until_ms_ = 0;
            cancelled_ = false;
            Application::GetInstance().RequestRepeat();
        }
    }

    void SetWidgetsLocked(bool locked) {
        widgets_locked_ = locked;
        Settings("kuku", true).SetInt("wlock", locked ? 1 : 0);
        display_->SetWidgetsLocked(locked);
        display_->ShowNotification(locked ? "Widgets locked: faces only" : "Widgets unlocked", 2000);
        ESP_LOGI(TAG, "Widgets %s", locked ? "locked" : "unlocked");
    }

    // An alarm or the timer is going off: back to the face, which shakes its wide eyes until a tap.
    void StartRinging(const char* title, const std::string& text) {
        music_.Stop();
        display_->ShowRing(title, text.c_str());
    }

    void StopRinging() {
        display_->HideRing();
    }

    // A clock-alarm sound: four quick beeps, made here (no sound file, nothing to store).
    void Beeps() {
        if (beeping_.exchange(true)) return;
        xTaskCreate(
            [](void* self) {
                auto* board = static_cast<KukuGotchiBoard*>(self);
                AudioCodec* codec = board->GetAudioCodec();
                const int rate = codec->output_sample_rate();
                if (!codec->output_enabled()) codec->EnableOutput(true);
                const int beep = rate * 90 / 1000, gap = rate * 70 / 1000;
                std::vector<int16_t> samples;
                samples.reserve(4 * (beep + gap));
                for (int n = 0; n < 4; ++n) {
                    for (int i = 0; i < beep; ++i) {
                        const float edge = std::min({1.0f, i / 40.0f, (beep - i) / 40.0f});  // no clicks
                        samples.push_back(static_cast<int16_t>(std::sin(i * 6.2831853f * 2200.0f / rate) * 26000 * edge));
                    }
                    samples.insert(samples.end(), gap, 0);
                }
                codec->OutputData(samples);
                board->beeping_ = false;
                vTaskDelete(nullptr);
            },
            "alarm_beeps", 4096, this, 3, nullptr);
    }

    // Once a second: rings an alarm whose time has come, and saves the alarms after any change.
    void CheckAlarms(int64_t now) {
        if (now - alarm_checked_ms_ < 1000) return;
        alarm_checked_ms_ = now;
        const uint32_t version = alarms_.version();
        if (version != alarms_saved_version_) {
            alarms_saved_version_ = version;
            Settings("kuku", true).SetString("alarms", alarms_.Serialize());
        }
        const time_t seconds = time(nullptr);
        const struct tm* local = localtime(&seconds);
        if (local == nullptr || local->tm_year < 2025 - 1900) return;  // the clock is not set yet
        const int slot = alarms_.Check(static_cast<int>(seconds / 86400), local->tm_hour * 60 + local->tm_min);
        if (slot < 0) return;
        ESP_LOGI(TAG, "Alarm %d", slot + 1);
        ring_is_alarm_ = true;
        alarm_until_ms_ = now + 30000;
        alarm_next_ms_ = 0;
        NoteActivity();
        SetSleeping(false);
        StartRinging("Alarm", kuku::AlarmClock::ClockText(local->tm_hour * 60 + local->tm_min));
    }

    // Rings when the timer finishes: a tone every two seconds for 30 seconds, or until a tap.
    void PetCare(const std::string& what) {
        using E = kuku::Expression;
        static const E kPlayFaces[] = {E::kLaughing, E::kExcited, E::kWink, E::kCool};
        static const E kPatFaces[] = {E::kLoving, E::kShy, E::kHappy};
        const unsigned pick = static_cast<unsigned>(NowMs() / 1000);
        E face;
        if (what == "play") { pet_.Play(); face = kPlayFaces[pick % 4]; }
        else if (what == "pat") { pet_.Pat(); face = kPatFaces[pick % 3]; }
        else return;
        SavePet(NowMs(), true);
        React("pet care", face, 3000);
        ShowPetMood();
    }

    // The face shows how the pet feels when nothing else is going on: bored or sad when it needs fun.
    void ShowPetMood() {
        using Mood = kuku::Pet::Mood;
        const Mood mood = pet_.mood();
        display_->SetPetMood(mood == Mood::kHappy ? kuku::Expression::kNeutral
                             : mood == Mood::kBored ? kuku::Expression::kBored : kuku::Expression::kSad);
    }

    void SavePet(int64_t now, bool force) {
        if (pet_.version() == pet_saved_version_ || (!force && now - pet_saved_ms_ < 5 * 60 * 1000LL)) return;
        pet_saved_version_ = pet_.version();
        pet_saved_ms_ = now;
        Settings("kuku", true).SetString("pet", pet_.Save());
    }

    // Needs run down with time; now and then the pet asks for care, quietly (it does not wake the screen).
    void RunPet(int64_t now) {
        pet_.Update(now);
        SavePet(now, false);
        ShowPetMood();
        const auto mood = pet_.mood();
        if (mood != kuku::Pet::Mood::kHappy && now - pet_asked_ms_ >= 30 * 60 * 1000LL &&
            Application::GetInstance().GetDeviceState() == kDeviceStateIdle && !sleeping_) {
            pet_asked_ms_ = now;
            GetDisplay()->ShowNotification(mood == kuku::Pet::Mood::kBored ? "Play with me!" : "I miss you. Play with me!", 4000);
        }
    }

    void RunTimer(int64_t now) {
        RunPet(now);
        if (timer_.Update(now)) {
            ESP_LOGI(TAG, "Timer finished");
            ring_is_alarm_ = false;
            alarm_until_ms_ = now + 30000;
            alarm_next_ms_ = 0;
            NoteActivity();
            SetSleeping(false);
            StartRinging("Timer", "Time is up!");
        }
        CheckAlarms(now);
        const int64_t until = alarm_until_ms_;
        if (until == 0) return;
        if (now >= until || (!ring_is_alarm_ && timer_.state() != kuku::Timer::State::kDone)) {
            alarm_until_ms_ = 0;
            StopRinging();
            return;
        }
        NoteActivity();
        if (now >= alarm_next_ms_ && Application::GetInstance().GetDeviceState() == kDeviceStateIdle) {
            alarm_next_ms_ = now + 2000;
            Beeps();
        }
    }

    // Touch, motion, buttons and dozing, 50 times a second.
    void RunInput() {
        NoteActivity();
        for (;;) {
            vTaskDelay(pdMS_TO_TICKS(20));
            const int64_t now = NowMs();
            HandlePress(now);
            RunTimer(now);
            HandleMotion(now);
            const DeviceState state = Application::GetInstance().GetDeviceState();
            // Sends by itself once the talker pauses; a tap still sends at once.
            const bool listening = state == kDeviceStateListening;
            auto& audio = Application::GetInstance().GetAudioService();
            const bool detected = audio.IsVoiceDetected();
            const float level = audio.voice_level_db();
            const bool send = speech_end_.Update(listening, detected, level, now);
            // Once a second while listening, so the pause detection can be judged from the log.
            if (listening && (send || now - heard_logged_ms_ >= 1000)) {
                heard_logged_ms_ = now;
                ESP_LOGI(TAG, "Hearing: detector %d, level %d dB, voice %d dB, spoken %d ms", detected,
                         static_cast<int>(level), static_cast<int>(speech_end_.voice_db()),
                         static_cast<int>(speech_end_.spoken_ms()));
            }
            if (send) {
                ESP_LOGI(TAG, "Sending: speech, then a pause");
                waiting_since_ms_ = now;
                Application::GetInstance().StopListening();
            }
            UpdateButtons(state, now);
            const bool panel_open = display_->PanelOpen() || display_->WidgetsOpen();
            if ((panel_open || web_.enabled()) && now - wifi_checked_ms_ >= (panel_open ? 1000 : 3000)) {
                wifi_checked_ms_ = now;
                wifi_.Refresh();
            }
            CheckBattery(now);
            const bool idle = state == kDeviceStateIdle && waiting_since_ms_ == 0 && !panel_open;
            if (!idle) NoteActivity();
            const bool face_down = MOTION_AXES_CALIBRATED && motion_.face_down();
            int64_t doze_after_ms = doze_minutes_ * 60 * 1000LL;
            // The screen is the biggest drain: while music plays nobody is watching it, so dim after 20 s.
            if (music_.active() && (doze_after_ms == 0 || doze_after_ms > 20000)) doze_after_ms = 20000;
            if (idle && (face_down || (doze_after_ms > 0 && now - last_activity_ms_ >= doze_after_ms))) {
                SetSleeping(true);
            } else if (sleeping_ && now - last_activity_ms_ < 1000) {
                SetSleeping(false);
            }
        }
    }

    // Warns at 15% (every 5 minutes) and at 5% (every 2 minutes), and wakes the screen to say so.
    void CheckBattery(int64_t now) {
        if (now - battery_checked_ms_ < 30000) return;
        battery_checked_ms_ = now;
        int level = 0;
        bool charging = false, discharging = false;
        if (!GetBatteryLevel(level, charging, discharging) || level > 15) return;
        const int64_t every = level <= 5 ? 2 * 60 * 1000LL : 5 * 60 * 1000LL;
        if (battery_warned_ms_ != 0 && now - battery_warned_ms_ < every) return;
        battery_warned_ms_ = now;
        ESP_LOGW(TAG, "Battery low: %d%%", level);
        NoteActivity();
        SetSleeping(false);
        char text[48];
        std::snprintf(text, sizeof(text), "Battery low: %d%%. Please charge", level);
        GetDisplay()->ShowNotification(text, 5000);
    }

    void StartInput() {
        motion_sensor_.Initialize(i2c_bus_, MOTION_I2C_ADDRESS);
        xTaskCreate([](void* arg) { static_cast<KukuGotchiBoard*>(arg)->RunInput(); }, "kuku_input", 8192, this, 2,
                    nullptr);
    }

    // The screen must not start Wi-Fi setup or the audio test by accident, as BOOT can.
    void TapToTalk() {
        const DeviceState state = Application::GetInstance().GetDeviceState();
        if (state != kDeviceStateStarting && state != kDeviceStateWifiConfiguring &&
            state != kDeviceStateAudioTesting) {
            ToggleChat();
        }
    }

    void ToggleChat() {
        auto& app = Application::GetInstance();
        switch (app.GetDeviceState()) {
            case kDeviceStateStarting:
                EnterWifiConfigMode();
                break;
            // Waiting for the owner to enter the pairing code.
            case kDeviceStateActivating:
                break;
            // Tap to talk, tap again to send. The server cannot tell when speech ends.
            case kDeviceStateIdle:
                app.StartListening();
                break;
            case kDeviceStateListening:
                waiting_since_ms_ = NowMs();
                app.StopListening();
                break;
            default:
                app.ToggleChatState();
                break;
        }
    }

    void ChangeVolume(int step) {
        NoteActivity();
        auto codec = GetAudioCodec();
        int volume = codec->output_volume() + step;
        volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
        codec->SetOutputVolume(volume);
        GetDisplay()->ShowNotification(Lang::Strings::VOLUME + std::to_string(volume));
    }

    void SwitchOff() {
        ESP_LOGI(TAG, "Powering off");
        GetBacklight()->SetBrightness(0);
        vTaskDelay(pdMS_TO_TICKS(300));
        gpio_set_level(POWER_LATCH_GPIO, 1);
        // Still running means USB is powering the unit.
        vTaskDelay(pdMS_TO_TICKS(3000));
        gpio_set_level(POWER_LATCH_GPIO, 0);
        GetBacklight()->RestoreBrightness();
        GetDisplay()->ShowNotification("Unplug USB to switch off");
    }

    void ConnectPanel() {
        doze_minutes_ = Settings("kuku", false).GetInt("doze_min", KUKU_DOZE_MINUTES);
        alarms_.Load(Settings("kuku", false).GetString("alarms"));
        alarms_saved_version_ = alarms_.version();
        wifi_.on_message = [this](const std::string& text) { display_->ShowPanelMessage(text); };
        wifi_.on_scan = [this](const std::vector<kuku::WifiNetwork>& found) { display_->ShowScanResults(found); };
        wifi_.Start();
        widgets_locked_ = Settings("kuku", false).GetInt("wlock", 0) != 0;
        kuku::WidgetHooks hooks;
        hooks.toggle_lock = [this]() { SetWidgetsLocked(!widgets_locked_); };
        pet_.Load(Settings("kuku", false).GetString("pet"));
        hooks.pet = &pet_;
        hooks.pet_action = [this](const char* what) { PetCare(what); };
        hooks.dino_best = Settings("kuku", false).GetInt("dino_best", 0);
        hooks.dino_best_changed = [](int best) { Settings("kuku", true).SetInt("dino_best", best); };
        hooks.locked = widgets_locked_;
        hooks.music_action = [this](const char* what) { music_.Action(what); };
        display_->Connect(this, &touch_point_, &timer_, &alarms_, std::move(hooks), [this](KukuDisplay::Action action) { HandleAction(action); });
        music_.Start(GetAudioCodec(), [this](const std::string& name, int state) {
            display_->SetMusic(name, state);
        });
        web_.Start(Settings("kuku", false).GetInt("web", 0) != 0, [this]() { return WebReport(); },
                   [this](const std::string& message) { WebCommand(message); });
    }

    // What the website shows.
    std::string WebReport() {
        cJSON* root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "type", "state");
        cJSON_AddNumberToObject(root, "volume", GetAudioCodec()->output_volume());
        // The owner's setting, not the dimmed level while dozing.
        cJSON_AddNumberToObject(root, "brightness", Settings("display", false).GetInt("brightness", 75));
        cJSON_AddNumberToObject(root, "doze", doze_minutes_);
        cJSON_AddStringToObject(root, "version", esp_app_get_description()->version);
        int level = 0;
        bool charging = false;
        bool discharging = false;
        if (GetBatteryLevel(level, charging, discharging)) {
            // In steps of five, so small wobbles are not sent.
            cJSON_AddNumberToObject(root, "battery", (level + 2) / 5 * 5);
        }
        std::string name;
        std::string signal;
        wifi_.Current(name, signal);
        cJSON_AddStringToObject(root, "wifi", name.c_str());
        cJSON_AddStringToObject(root, "signal", signal.c_str());
        cJSON* saved = cJSON_AddArrayToObject(root, "saved");
        for (const auto& network : wifi_.SavedNetworks()) {
            cJSON_AddItemToArray(saved, cJSON_CreateString(network.c_str()));
        }
        const DeviceState state = Application::GetInstance().GetDeviceState();
        const char* activity = state == kDeviceStateListening  ? "listening"
                               : state == kDeviceStateSpeaking ? "speaking"
                               : (state == kDeviceStateConnecting || waiting_since_ms_ != 0) ? "thinking"
                                                                                             : "idle";
        cJSON_AddStringToObject(root, "activity", activity);
        cJSON_AddBoolToObject(root, "can_repeat", replied_);
        cJSON_AddBoolToObject(root, "messages", true);
        cJSON_AddBoolToObject(root, "widgets", true);
        cJSON_AddBoolToObject(root, "music", true);
        cJSON_AddBoolToObject(root, "pictures", true);
        cJSON_AddBoolToObject(root, "widgets_locked", widgets_locked_);
        cJSON* pet = cJSON_AddObjectToObject(root, "pet");
        cJSON_AddNumberToObject(pet, "fun", pet_.fun());
        cJSON* scores = cJSON_AddObjectToObject(root, "scores");
        cJSON_AddNumberToObject(scores, "dino", Settings("kuku", false).GetInt("dino_best", 0));
        // The timer is described when it changes, not as it counts down; the website counts from there.
        const uint32_t timer_version = timer_.version();
        if (timer_version != timer_report_version_) {
            timer_report_version_ = timer_version;
            timer_report_left_ = timer_.RemainingSeconds(NowMs());
        }
        const kuku::Timer::State timer_state = timer_.state();
        cJSON* timer = cJSON_AddObjectToObject(root, "timer");
        cJSON_AddStringToObject(timer, "state",
                                timer_state == kuku::Timer::State::kRunning  ? "running"
                                : timer_state == kuku::Timer::State::kPaused ? "paused"
                                : timer_state == kuku::Timer::State::kDone   ? "done"
                                                                             : "idle");
        cJSON_AddNumberToObject(timer, "left", timer_report_left_);
        cJSON_AddNumberToObject(timer, "v", timer_report_version_ & 0xffff);
        cJSON* alarm_list = cJSON_AddArrayToObject(root, "alarms");
        for (int i = 0; i < kuku::AlarmClock::kSlots; ++i) {
            const kuku::AlarmClock::Slot slot = alarms_.Get(i);
            cJSON* item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "time", kuku::AlarmClock::TimeText(slot.minute).c_str());
            cJSON_AddStringToObject(item, "mode", slot.mode == kuku::AlarmClock::Mode::kDaily  ? "daily"
                                                  : slot.mode == kuku::AlarmClock::Mode::kOnce ? "once"
                                                                                               : "off");
            cJSON_AddItemToArray(alarm_list, item);
        }
        char* text = cJSON_PrintUnformatted(root);
        std::string message = text != nullptr ? text : "{}";
        cJSON_free(text);
        cJSON_Delete(root);
        return message;
    }

    // One command from the owner's website, already checked by the server and again here.
    void WebCommand(const std::string& message) {
        cJSON* root = cJSON_ParseWithLength(message.data(), message.size());
        const cJSON* type = cJSON_GetObjectItem(root, "type");
        const cJSON* name = cJSON_GetObjectItem(root, "name");
        if (!cJSON_IsString(type) || std::strcmp(type->valuestring, "command") != 0 || !cJSON_IsString(name)) {
            cJSON_Delete(root);
            return;
        }
        const std::string command = name->valuestring;
        const cJSON* value = cJSON_GetObjectItem(root, "value");
        const int number = cJSON_IsNumber(value) ? value->valueint : -1;
        const std::string text = cJSON_IsString(value) ? value->valuestring : "";
        ESP_LOGI(TAG, "Website command: %s", command.c_str());
        NoteActivity();
        if (command == "volume" && number >= 0 && number <= 100) {
            SetVolume(number);
            display_->ShowNotification(Lang::Strings::VOLUME + std::to_string(number));
        } else if (command == "mute" && cJSON_IsBool(value)) {
            const int current = GetAudioCodec()->output_volume();
            if (cJSON_IsTrue(value) && current > 0) {
                volume_before_mute_ = current;
                SetVolume(0);
            } else if (cJSON_IsFalse(value) && current == 0) {
                SetVolume(volume_before_mute_);
            }
        } else if (command == "brightness" && number >= kuku::ControlPanel::kMinBrightness && number <= 100) {
            SetBrightness(number, true);
        } else if (command == "doze" && (number == 0 || number == 1 || number == 2 || number == 5 || number == 10)) {
            SetDozeMinutes(number);
        } else if (command == "wifi_connect" && !text.empty()) {
            wifi_.ConnectSaved(text);
        } else if (command == "wifi_forget" && !text.empty()) {
            std::string current;
            std::string signal;
            wifi_.Current(current, signal);
            if (text != current) wifi_.Forget(text);  // never cut ourselves off from here
        } else if (command == "cancel") {
            HandleAction(KukuDisplay::Action::kCancel);
        } else if (command == "repeat") {
            HandleAction(KukuDisplay::Action::kRepeat);
        } else if (command == "restart") {
            Restart();
        } else if (command == "message") {
            ShowWebsiteMessage(value);
        } else if (command == "music") {
            if (text == "open") music_.Open();
            else music_.Stop();
        } else if (command == "widgets_lock" && cJSON_IsBool(value)) {
            SetWidgetsLocked(cJSON_IsTrue(value));
        } else if (command == "picture") {
            FetchPicture();
        } else if (command == "pet" && cJSON_IsObject(value)) {
            const cJSON* action = cJSON_GetObjectItem(value, "action");
            if (cJSON_IsString(action)) PetCare(action->valuestring);
        } else if (command == "widget" && !text.empty()) {
            WebWidget(text);
        } else if (command == "timer") {
            WebTimer(value);
        } else if (command == "alarm") {
            WebAlarm(value);
        }
        cJSON_Delete(root);
    }

    // Text is put on the screen; a spoken message is fetched like a reply.
    // Opens a widget on the AI Pet's screen, or closes the widgets.
    void WebWidget(const std::string& name) {
        using Page = kuku::WidgetScreen::Page;
        if (name == "close") {
            display_->CloseWidgets();
            return;
        }
        const Page page = name == "timer"    ? Page::kTimer
                          : name == "alarms" ? Page::kAlarms
                          : name == "dino"   ? Page::kDino
                          : name == "pet"    ? Page::kPet
                          : name == "music"  ? Page::kMusic
                                             : Page::kList;
        if (name != "list" && page == Page::kList) return;
        SetSleeping(false);
        display_->OpenWidgets(page);
    }

    // {"action": "set" | "add" | "start" | "pause" | "reset", "seconds": n}
    void WebTimer(const cJSON* value) {
        const cJSON* action = cJSON_GetObjectItem(value, "action");
        const cJSON* seconds = cJSON_GetObjectItem(value, "seconds");
        if (!cJSON_IsString(action)) return;
        const std::string what = action->valuestring;
        const int64_t now = NowMs();
        const bool has_seconds = cJSON_IsNumber(seconds) && seconds->valueint >= 1 && seconds->valueint <= kuku::Timer::kMaxSeconds;
        if (what == "set" && has_seconds) {
            timer_.Reset();
            timer_.Add(seconds->valueint, now);
            timer_.Start(now);
        } else if (what == "add" && has_seconds) {
            timer_.Add(seconds->valueint, now);
        } else if (what == "start") {
            timer_.Start(now);
        } else if (what == "pause") {
            timer_.Pause(now);
        } else if (what == "reset") {
            timer_.Reset();
            if (alarm_until_ms_ > 0 && !ring_is_alarm_) { alarm_until_ms_ = 0; StopRinging(); }
        }
    }

    // {"slot": 0-2, "time": "HH:MM", "mode": "off" | "once" | "daily"}
    void WebAlarm(const cJSON* value) {
        const cJSON* slot = cJSON_GetObjectItem(value, "slot");
        const cJSON* time = cJSON_GetObjectItem(value, "time");
        const cJSON* mode = cJSON_GetObjectItem(value, "mode");
        if (!cJSON_IsNumber(slot) || !cJSON_IsString(time) || !cJSON_IsString(mode)) return;
        int hour = 0;
        int minute = 0;
        char extra = 0;
        if (std::sscanf(time->valuestring, "%d:%d%c", &hour, &minute, &extra) != 2 || hour < 0 || hour > 23 ||
            minute < 0 || minute > 59) {
            return;
        }
        const std::string kind = mode->valuestring;
        if (kind != "off" && kind != "once" && kind != "daily") return;
        alarms_.Set(slot->valueint, hour * 60 + minute,
                    kind == "daily"  ? kuku::AlarmClock::Mode::kDaily
                    : kind == "once" ? kuku::AlarmClock::Mode::kOnce
                                     : kuku::AlarmClock::Mode::kOff);
    }

    // A picture from the website: fetched from the Worker, decoded to the screen's size and shown. Its own task,
    // so the web connection keeps working while it downloads.
    void FetchPicture() {
        if (picture_busy_.exchange(true)) return;
        xTaskCreate([](void* arg) {
            static_cast<KukuGotchiBoard*>(arg)->LoadPicture();
            static_cast<KukuGotchiBoard*>(arg)->picture_busy_ = false;
            vTaskDelete(nullptr);
        }, "kuku_picture", 10240, this, 3, nullptr);
    }

    void LoadPicture() {
        Settings settings("websocket", false);
        std::string url = settings.GetString("url");
        const std::string token = settings.GetString("token");
        const auto at = url.rfind("/device/ws");
        if (token.empty() || at == std::string::npos) return;
        url.replace(at, 10, "/device/picture");
        if (url.rfind("wss://", 0) == 0) url.replace(0, 6, "https://");
        else if (url.rfind("ws://", 0) == 0) url.replace(0, 5, "http://");
        auto http = GetNetwork()->CreateHttp(3);
        http->SetHeader("Authorization", "Bearer " + token);
        http->SetHeader("Device-Id", SystemInfo::GetMacAddress());
        http->SetHeader("Client-Id", GetUuid());
        if (!http->Open("GET", url)) { ESP_LOGW(TAG, "Picture: could not connect"); return; }
        const auto status = http->GetStatusCode();
        if (!status || *status != 200) { ESP_LOGW(TAG, "Picture: server said no"); http->Close(); return; }
        const std::string body = http->ReadAll();
        http->Close();
        if (body.size() < 100 || body.size() > 110 * 1024) { ESP_LOGW(TAG, "Picture: odd size %u", static_cast<unsigned>(body.size())); return; }
        uint8_t* pixels = nullptr;
        size_t length = 0, width = 0, height = 0, stride = 0;
        if (jpeg_to_image_fit(reinterpret_cast<const uint8_t*>(body.data()), body.size(), 296, 240, &pixels, &length, &width, &height, &stride) != ESP_OK || pixels == nullptr) {
            ESP_LOGW(TAG, "Picture: could not decode");
            return;
        }
        ESP_LOGI(TAG, "Picture: %ux%u", static_cast<unsigned>(width), static_cast<unsigned>(height));
        NoteActivity();
        SetSleeping(false);
        display_->ShowPicture(pixels, length, static_cast<int>(width), static_cast<int>(height), static_cast<int>(stride));
        Application::GetInstance().PlaySound(Lang::Sounds::OGG_POPUP);
    }

    void ShowWebsiteMessage(const cJSON* value) {
        const cJSON* mode = cJSON_GetObjectItem(value, "mode");
        const cJSON* text = cJSON_GetObjectItem(value, "text");
        if (!cJSON_IsString(mode) || !cJSON_IsString(text) || text->valuestring[0] == '\0') return;
        repeat_until_ms_ = 0;  // the screen itself wakes because of NoteActivity
        if (std::strcmp(mode->valuestring, "voice") == 0) {
            display_->CloseMessageCard();
            cancelled_ = false;
            Application::GetInstance().RequestMessage();
        } else if (std::strcmp(mode->valuestring, "text") == 0) {
            display_->ShowMessageCard(text->valuestring);
            Application::GetInstance().PlaySound(Lang::Sounds::OGG_POPUP);
        }
    }

    // PanelHost. These run on the screen task, so slow work is handed to other tasks.
    int Volume() override { return GetAudioCodec()->output_volume(); }
    void SetVolume(int volume) override { GetAudioCodec()->SetOutputVolume(volume); }
    int Brightness() override { return GetBacklight()->brightness(); }
    void SetBrightness(int brightness, bool save) override {
        GetBacklight()->SetBrightness(static_cast<uint8_t>(brightness), save);
    }
    std::string BatteryText() override {
        int level = 0;
        bool charging = false;
        bool discharging = false;
        if (!GetBatteryLevel(level, charging, discharging)) return "Battery unknown";
        return "Battery " + std::to_string(level) + "%";
    }
    std::string WifiStatus() override { return wifi_.Status(); }
    bool InPhoneSetup() override { return wifi_.InPhoneSetup(); }
    std::vector<std::string> SavedNetworks() override { return wifi_.SavedNetworks(); }
    void ConnectSaved(const std::string& name) override { wifi_.ConnectSaved(name); }
    void Forget(const std::string& name) override { wifi_.Forget(name); }
    void Scan() override { wifi_.Scan(); }
    void Join(const std::string& name, const std::string& password) override { wifi_.Join(name, password); }
    void PhoneSetup() override {
        Application::GetInstance().Schedule([this]() { EnterWifiConfigMode(); });
    }
    int DozeMinutes() override { return doze_minutes_; }
    void SetDozeMinutes(int minutes) override {
        doze_minutes_ = minutes;
        Settings("kuku", true).SetInt("doze_min", minutes);
    }
    std::string WebText() override {
        switch (web_.status()) {
            case WebControl::Status::kConnected:
                return LV_SYMBOL_OK "  Web: connected";
            case WebControl::Status::kConnecting:
                return LV_SYMBOL_LOOP "  Web: connecting";
            case WebControl::Status::kNotPaired:
                return "Web: not paired";
            case WebControl::Status::kOff:
                break;
        }
        // Switched on but not yet picked up by the web task.
        return web_.enabled() ? LV_SYMBOL_LOOP "  Web: connecting" : LV_SYMBOL_CLOSE "  Web: off";
    }
    void ToggleWeb() override {
        const bool on = !web_.enabled();
        web_.SetEnabled(on);
        Settings("kuku", true).SetInt("web", on ? 1 : 0);
        if (on) wifi_.Refresh();
    }
    void Restart() override { Application::GetInstance().Schedule([]() { Application::GetInstance().Reboot(); }); }
    void PowerOff() override {
        // Quiet and on its own task, so the screen, music and Wi-Fi cannot get in the way.
        music_.Stop();
        GetDisplay()->ShowNotification("Switching off...");
        xTaskCreate([](void* arg) {
            vTaskDelay(pdMS_TO_TICKS(600));
            static_cast<KukuGotchiBoard*>(arg)->SwitchOff();
            vTaskDelete(nullptr);
        }, "kuku_off", 4096, this, 3, nullptr);
    }

    // On this unit a volume up press has also registered on the BOOT line, starting or
    // cutting off a conversation. BOOT is ignored while a volume key is in use.
    void InitializeButtons() {
        boot_button_.OnPressDown([this]() {
            ESP_LOGI(TAG, "BOOT down, volume keys up=%d down=%d (0 = pressed)", gpio_get_level(VOLUME_UP_BUTTON_GPIO),
                     gpio_get_level(VOLUME_DOWN_BUTTON_GPIO));
        });
        boot_button_.OnClick([this]() {
            if (NowMs() - volume_key_ms_ < 600 || gpio_get_level(VOLUME_UP_BUTTON_GPIO) == 0 ||
                gpio_get_level(VOLUME_DOWN_BUTTON_GPIO) == 0) {
                ESP_LOGI(TAG, "BOOT ignored: a volume key is in use");
                return;
            }
            NoteActivity();
            ToggleChat();
        });
        volume_up_button_.OnPressDown([this]() { volume_key_ms_ = NowMs(); });
        volume_up_button_.OnPressUp([this]() { volume_key_ms_ = NowMs(); });
        volume_down_button_.OnPressDown([this]() { volume_key_ms_ = NowMs(); });
        volume_down_button_.OnPressUp([this]() { volume_key_ms_ = NowMs(); });
        volume_up_button_.OnClick([this]() { ChangeVolume(10); });
        volume_up_button_.OnLongPress([this]() { ChangeVolume(100); });
        volume_down_button_.OnClick([this]() { ChangeVolume(-10); });
        volume_down_button_.OnLongPress([this]() { ChangeVolume(-100); });

        // The press that switched the unit on must not switch it off again, so the key
        // is armed only after it has been seen released.
        power_button_armed_ = gpio_get_level(POWER_BUTTON_GPIO) == 0;
        power_button_.OnPressUp([this]() {
            NoteActivity();
            if (power_off_requested_) SwitchOff();
            power_off_requested_ = false;
            power_button_armed_ = true;
        });
        power_button_.OnLongPress([this]() {
            if (power_button_armed_) {
                power_off_requested_ = true;
                GetDisplay()->ShowNotification("Release to switch off");
            }
        });
    }

public:
    KukuGotchiBoard()
        : boot_button_(BOOT_BUTTON_GPIO),
          volume_up_button_(VOLUME_UP_BUTTON_GPIO),
          volume_down_button_(VOLUME_DOWN_BUTTON_GPIO),
          power_button_(POWER_BUTTON_GPIO, true, 2000) {
        InitializePowerLatch();
        InitializeI2c();
        InitializeDisplay();
        InitializeTouch();
        InitializeButtons();
        battery_ = new KukuBattery();
        GetBacklight()->RestoreBrightness();
        ConnectPanel();
        StartInput();
    }

    AudioCodec* GetAudioCodec() override {
        static KukuAudioCodec codec(i2c_bus_, AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
                                   AUDIO_I2S_GPIO_MCLK, AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS,
                                   AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN, AUDIO_CODEC_PA_PIN,
                                   AUDIO_CODEC_ES8311_ADDR, AUDIO_CODEC_ES7210_ADDR, AUDIO_INPUT_REFERENCE,
                                   AUDIO_INPUT_GAIN_DB, AUDIO_REFERENCE_MIC_INDEX, AUDIO_REFERENCE_GAIN_DB);
        return &codec;
    }

    Display* GetDisplay() override { return display_; }

    Backlight* GetBacklight() override {
        static PwmBacklight backlight(DISPLAY_BACKLIGHT_PIN, false, 25000);
        return &backlight;
    }

    bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        const int mv = battery_ != nullptr ? battery_->Millivolts() : 0;
        if (mv == 0) {
            return false;
        }
        level = KukuBattery::Level(mv);
        charging = false;  // no usable charge-detect signal
        discharging = true;
        return true;
    }
};

DECLARE_BOARD(KukuGotchiBoard);
