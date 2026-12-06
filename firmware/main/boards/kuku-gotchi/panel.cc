#include "panel.h"

namespace kuku {
namespace {

constexpr uint32_t kBackground = 0x121833;
constexpr uint32_t kRaised = 0x252E57;
constexpr uint32_t kAccent = 0x7158D6;
constexpr uint32_t kText = 0xEFEDFF;
constexpr uint32_t kMuted = 0xA8A4CC;
constexpr uint32_t kBackgroundEnd = 0x0B0F22;  // the page fades slightly darker towards the bottom
constexpr uint32_t kOutline = 0x3A4580;
constexpr uint32_t kDanger = 0x4A2438;
constexpr uint32_t kDangerPressed = 0xB03A5A;
constexpr int kDozeChoices[] = {1, 2, 5, 10, 0};

std::string Percent(int value) { return std::to_string(value) + "%"; }

std::string DozeText(int minutes) {
    if (minutes == 0) return LV_SYMBOL_PAUSE "  Doze: never";
    return LV_SYMBOL_PAUSE "  Doze: " + std::to_string(minutes) + " min";
}


const char* SignalText(int rssi) { return rssi >= -60 ? "strong" : rssi >= -72 ? "fair" : "weak"; }

const char* VolumeIcon(int volume) { return volume == 0 ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX; }

void Plain(lv_obj_t* object) {
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
}

void SetFont(lv_obj_t* label, const lv_font_t* font) {
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_height(label, lv_font_get_line_height(font));
}

}  // namespace

void ControlPanel::Create(lv_obj_t* parent, int width, int height, const lv_font_t* name_font) {
    width_ = width;
    height_ = height;
    name_font_ = name_font;
    root_ = lv_obj_create(parent);
    Plain(root_);
    lv_obj_set_size(root_, width, height);
    lv_obj_set_style_bg_color(root_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_grad_color(root_, lv_color_hex(kBackgroundEnd), 0);
    lv_obj_set_style_bg_grad_dir(root_, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_text_color(root_, lv_color_hex(kText), 0);
    lv_obj_set_style_text_font(root_, &lv_font_montserrat_14, 0);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);  // nothing behind receives taps
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    // Swiping up on the first page shuts the panel.
    lv_obj_add_event_cb(
        root_,
        [](lv_event_t* event) {
            auto* self = static_cast<ControlPanel*>(lv_event_get_user_data(event));
            lv_indev_t* input = lv_indev_active();
            if (self->page_ == Page::kHome && input != nullptr && lv_indev_get_gesture_dir(input) == LV_DIR_TOP) {
                lv_indev_wait_release(input);
                self->Close();
            }
        },
        LV_EVENT_GESTURE, this);
}

void ControlPanel::Open() {
    if (open_ || root_ == nullptr) return;
    open_ = true;
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(root_);
    page_ = next_page_ = Page::kHome;
    pending_message_.clear();
    Build();
}

void ControlPanel::Close() {
    if (!open_) return;
    open_ = false;
    scanning_ = false;
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
}

void ControlPanel::Go(Page page) {
    // Pages change after the current event, which may belong to a widget about to be deleted.
    next_page_ = page;
    if (switching_) return;
    switching_ = true;
    lv_async_call(
        [](void* data) {
            auto* self = static_cast<ControlPanel*>(data);
            self->switching_ = false;
            self->page_ = self->next_page_;
            if (self->open_) self->Build();
        },
        this);
}

void ControlPanel::Build() {
    if (content_ != nullptr) lv_obj_delete(content_);
    actions_.clear();
    live_label_ = wifi_label_ = web_label_ = password_box_ = toast_ = nullptr;
    if (toast_timer_ != nullptr) {
        lv_timer_delete(toast_timer_);
        toast_timer_ = nullptr;
    }
    content_ = lv_obj_create(root_);
    Plain(content_);
    lv_obj_set_size(content_, width_, height_);
    lv_obj_add_flag(content_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    switch (page_) {
        case Page::kHome:
            BuildHome();
            break;
        case Page::kWifi:
            BuildWifi();
            break;
        case Page::kScan:
            BuildScan();
            break;
        case Page::kPassword:
            BuildPassword();
            break;
        case Page::kConfirm:
            BuildConfirm();
            break;
    }
    if (!pending_message_.empty()) {
        const std::string message = pending_message_;
        pending_message_.clear();
        ShowMessage(message);
    }
}

void ControlPanel::OnEvent(lv_obj_t* object, lv_event_code_t code, std::function<void()> action) {
    actions_.push_back(std::make_unique<std::function<void()>>(std::move(action)));
    lv_obj_add_event_cb(
        object, [](lv_event_t* event) { (*static_cast<std::function<void()>*>(lv_event_get_user_data(event)))(); },
        code, actions_.back().get());
}

lv_obj_t* ControlPanel::Label(const std::string& text, int x, int y, int width) {
    lv_obj_t* label = lv_label_create(content_);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_width(label, width);
    SetFont(label, &lv_font_montserrat_14);
    lv_label_set_text(label, text.c_str());
    return label;
}

lv_obj_t* ControlPanel::Button(lv_obj_t* parent, const std::string& text, int x, int y, int width, int height,
                               std::function<void()> action) {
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
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    SetFont(label, &lv_font_montserrat_14);
    lv_obj_set_width(label, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(label, width - 8, 0);
    lv_label_set_text(label, text.c_str());
    lv_obj_center(label);
    OnEvent(button, LV_EVENT_CLICKED, std::move(action));
    return button;
}

lv_obj_t* ControlPanel::Slider(int y, int low, int high, int value) {
    lv_obj_t* slider = lv_slider_create(content_);
    lv_obj_set_pos(slider, 68, y + 12);
    lv_obj_set_size(slider, 164, 10);
    lv_slider_set_range(slider, low, high);
    lv_slider_set_value(slider, value, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_hex(kRaised), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(kAccent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(kText), LV_PART_KNOB);
    lv_obj_set_style_border_width(slider, 3, LV_PART_KNOB);
    lv_obj_set_style_border_color(slider, lv_color_hex(kAccent), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 7, LV_PART_KNOB);  // large enough for a finger
    lv_obj_set_ext_click_area(slider, 12);
    lv_obj_remove_flag(slider, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return slider;
}

lv_obj_t* ControlPanel::List(int y, int height) {
    lv_obj_t* list = lv_obj_create(content_);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 0, y);
    lv_obj_set_size(list, width_, height);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return list;
}

void ControlPanel::Header(const std::string& title, Page back) {
    const int side = Safe(6, 36);
    Button(content_, LV_SYMBOL_LEFT, side, 6, 46, 30, [this, back]() { Go(back); });
    lv_obj_t* label = Label(title, side + 54, 0, width_ - 2 * side - 54);
    SetFont(label, name_font_);
    lv_obj_set_y(label, 21 - lv_font_get_line_height(name_font_) / 2);
}

void ControlPanel::BuildHome() {
    const int side = Safe(6, 36);
    Label("Controls", Safe(13, 27, 12), 13, 80);
    live_label_ = Label(host_.BatteryText(), 96, 13, width_ - side - 52 - 96);
    lv_obj_set_style_text_align(live_label_, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_color(live_label_, lv_color_hex(kMuted), 0);
    Button(content_, LV_SYMBOL_CLOSE, width_ - side - 44, 6, 44, 30, [this]() { Close(); });

    // Volume; its icon is the mute button.
    const int volume = host_.Volume();
    lv_obj_t* volume_slider = Slider(44, 0, 100, volume);
    lv_obj_t* volume_value = Label(Percent(volume), width_ - 46, 53, 44);
    auto mute_button = std::make_shared<lv_obj_t*>(nullptr);
    *mute_button = Button(content_, VolumeIcon(volume), 8, 44, 44, 34,
                          [this, volume_slider, volume_value, mute_button]() {
                              const int current = host_.Volume();
                              if (current > 0) volume_before_mute_ = current;
                              const int level = current > 0 ? 0 : volume_before_mute_;
                              host_.SetVolume(level);
                              lv_slider_set_value(volume_slider, level, LV_ANIM_OFF);
                              lv_label_set_text(volume_value, Percent(level).c_str());
                              lv_label_set_text(lv_obj_get_child(*mute_button, 0), VolumeIcon(level));
                          });
    OnEvent(volume_slider, LV_EVENT_VALUE_CHANGED, [volume_slider, volume_value]() {
        lv_label_set_text(volume_value, Percent(lv_slider_get_value(volume_slider)).c_str());
    });
    // Applied when the finger lifts, so the setting is saved once.
    OnEvent(volume_slider, LV_EVENT_RELEASED, [this, volume_slider, mute_button]() {
        const int level = lv_slider_get_value(volume_slider);
        host_.SetVolume(level);
        lv_label_set_text(lv_obj_get_child(*mute_button, 0), VolumeIcon(level));
    });

    const int brightness = host_.Brightness();
    Label(LV_SYMBOL_EYE_OPEN, 22, 93, 30);
    lv_obj_t* light_slider = Slider(84, kMinBrightness, 100, brightness);
    lv_obj_t* light_value = Label(Percent(brightness), width_ - 46, 93, 44);
    OnEvent(light_slider, LV_EVENT_VALUE_CHANGED, [this, light_slider, light_value]() {
        const int level = lv_slider_get_value(light_slider);
        host_.SetBrightness(level, false);
        lv_label_set_text(light_value, Percent(level).c_str());
    });
    OnEvent(light_slider, LV_EVENT_RELEASED,
            [this, light_slider]() { host_.SetBrightness(lv_slider_get_value(light_slider), true); });

    lv_obj_t* wifi = Button(content_, LV_SYMBOL_WIFI "  " + host_.WifiStatus(), 8, 124, width_ - 16, 34,
                            [this]() { Go(Page::kWifi); });
    wifi_label_ = lv_obj_get_child(wifi, 0);

    const int column = (width_ - 24) / 2;
    auto doze_button = std::make_shared<lv_obj_t*>(nullptr);
    *doze_button = Button(content_, DozeText(host_.DozeMinutes()), 8, 163, column, 32, [this, doze_button]() {
        const int count = sizeof(kDozeChoices) / sizeof(kDozeChoices[0]);
        int next = 0;
        for (int i = 0; i < count; ++i) {
            if (kDozeChoices[i] == host_.DozeMinutes()) next = (i + 1) % count;
        }
        host_.SetDozeMinutes(kDozeChoices[next]);
        lv_label_set_text(lv_obj_get_child(*doze_button, 0), DozeText(kDozeChoices[next]).c_str());
    });
    lv_obj_t* web = Button(content_, host_.WebText(), 16 + column, 163, column, 32, [this]() {
        host_.ToggleWeb();
        lv_label_set_text(web_label_, host_.WebText().c_str());
    });
    web_label_ = lv_obj_get_child(web, 0);

    const int foot = Safe(201, 233);
    const int half = (width_ - 2 * foot - 8) / 2;
    Button(content_, LV_SYMBOL_REFRESH "  Restart", foot, 201, half, 32,
           [this]() { Ask("Restart your AI Pet?", [this]() { host_.Restart(); }, Page::kHome); });
    lv_obj_t* power = Button(content_, LV_SYMBOL_POWER "  Power off", foot + half + 8, 201, half, 32, [this]() {
        Ask("Switch your AI Pet off?\nIt stays on while USB is connected.", [this]() { host_.PowerOff(); }, Page::kHome);
    });
    // Reddish, so the one button that switches the pet off stands apart.
    lv_obj_set_style_bg_color(power, lv_color_hex(kDanger), 0);
    lv_obj_set_style_bg_color(power, lv_color_hex(kDangerPressed), LV_STATE_PRESSED);
}

void ControlPanel::BuildWifi() {
    Header("Wi-Fi", Page::kHome);
    live_label_ = Label(host_.WifiStatus(), 12, 42, width_ - 24);
    lv_obj_set_style_text_color(live_label_, lv_color_hex(kMuted), 0);
    if (host_.InPhoneSetup()) {
        Label("Join from your phone (connect to", 12, 80, width_ - 24);
        Label("the pet's hotspot), or pick here.", 12, 102, width_ - 24);
        const int foot = Safe(201, 233);
        const int half = (width_ - 2 * foot - 8) / 2;
        Button(content_, LV_SYMBOL_REFRESH "  Find Wi-Fi", foot, 201, half, 32, [this]() {
            StartScan();
            Go(Page::kScan);
        });
        Button(content_, "Restart", foot + half + 8, 201, half, 32, [this]() { host_.Restart(); });
        return;
    }
    shown_saved_ = host_.SavedNetworks();
    lv_obj_t* list = List(64, 132);
    if (shown_saved_.empty()) Label("No saved networks yet.", 12, 90, width_ - 24);
    for (size_t i = 0; i < shown_saved_.size(); ++i) {
        const std::string name = shown_saved_[i];
        const int y = static_cast<int>(i) * 38;
        lv_obj_t* row = Button(list, name, 8, y, width_ - 70, 34, [this, name]() {
            host_.ConnectSaved(name);
            ShowMessage("Connecting to " + name);
        });
        SetFont(lv_obj_get_child(row, 0), name_font_);
        Button(list, LV_SYMBOL_TRASH, width_ - 54, y, 46, 34, [this, name]() {
            Ask("Forget this network?\n" + name, [this, name]() { host_.Forget(name); }, Page::kWifi);
        });
    }
    const int foot = Safe(201, 233);
    const int half = (width_ - 2 * foot - 8) / 2;
    Button(content_, LV_SYMBOL_REFRESH "  Find Wi-Fi", foot, 201, half, 32, [this]() {
        StartScan();
        Go(Page::kScan);
    });
    Button(content_, "Use my phone", foot + half + 8, 201, half, 32, [this]() {
        host_.PhoneSetup();
        Close();
    });
}

void ControlPanel::StartScan() {
    scanning_ = true;
    networks_.clear();
    host_.Scan();
}

void ControlPanel::BuildScan() {
    Header("Choose a network", Page::kWifi);
    if (scanning_) {
        Label("Searching... Wi-Fi pauses briefly.", 12, 110, width_ - 24);
        return;
    }
    lv_obj_t* list = List(44, 152);
    if (networks_.empty()) Label("No 2.4 GHz networks found.", 12, 110, width_ - 24);
    for (size_t i = 0; i < networks_.size(); ++i) {
        const WifiNetwork network = networks_[i];
        const int y = static_cast<int>(i) * 38;
        lv_obj_t* row = Button(list, "", 8, y, width_ - 16, 34, [this, network]() {
            if (!network.supported) {
                ShowMessage("That network type is not supported");
            } else if (network.secure) {
                joining_ = network;
                Go(Page::kPassword);
            } else {
                host_.Join(network.name, "");
                pending_message_ = "Joining " + network.name;
                Go(Page::kWifi);
            }
        });
        lv_obj_t* name = lv_obj_get_child(row, 0);
        SetFont(name, name_font_);
        lv_obj_set_width(name, width_ - 110);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 8, 0);
        lv_label_set_text(name, network.name.c_str());
        lv_obj_t* detail = lv_label_create(row);
        lv_label_set_text(detail, network.secure ? SignalText(network.rssi) : "open");
        lv_obj_set_style_text_color(detail, lv_color_hex(kMuted), 0);
        lv_obj_align(detail, LV_ALIGN_RIGHT_MID, -10, 0);
    }
    const int foot = Safe(201, 233);
    Button(content_, LV_SYMBOL_REFRESH "  Search again", foot, 201, width_ - 2 * foot, 32, [this]() {
        StartScan();
        Go(Page::kScan);
    });
}

void ControlPanel::BuildPassword() {
    Header(joining_.name, Page::kScan);
    password_box_ = lv_textarea_create(content_);
    lv_obj_set_pos(password_box_, 8, 42);
    lv_obj_set_size(password_box_, width_ - 70, 38);
    lv_textarea_set_one_line(password_box_, true);
    lv_textarea_set_password_mode(password_box_, true);
    lv_textarea_set_max_length(password_box_, 63);
    lv_textarea_set_placeholder_text(password_box_, "Password");
    lv_obj_set_style_bg_color(password_box_, lv_color_hex(kRaised), 0);
    lv_obj_set_style_text_color(password_box_, lv_color_hex(kText), 0);
    lv_obj_set_style_pad_ver(password_box_, 9, 0);
    lv_obj_add_state(password_box_, LV_STATE_FOCUSED);
    lv_obj_t* box = password_box_;
    Button(content_, LV_SYMBOL_EYE_OPEN, width_ - 54, 43, 46, 36,
           [box]() { lv_textarea_set_password_mode(box, !lv_textarea_get_password_mode(box)); });

    lv_obj_t* keyboard = lv_keyboard_create(content_);
    // Narrower and raised, so the bottom keys clear the rounded corners.
    const int keys = Safe(86, 230);
    lv_obj_set_pos(keyboard, keys, 86);
    lv_obj_set_size(keyboard, width_ - 2 * keys, 144);
    lv_obj_set_style_pad_all(keyboard, 2, 0);
    lv_obj_set_style_pad_gap(keyboard, 2, 0);
    lv_obj_set_style_text_font(keyboard, &lv_font_montserrat_14, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(kBackground), 0);
    lv_obj_remove_flag(keyboard, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_keyboard_set_textarea(keyboard, box);
    OnEvent(keyboard, LV_EVENT_READY, [this, box]() {
        const std::string password = lv_textarea_get_text(box);
        if (password.size() < 8) {
            ShowMessage("Use at least 8 characters");
            return;
        }
        host_.Join(joining_.name, password);
        pending_message_ = "Joining " + joining_.name;
        Go(Page::kWifi);
    });
    OnEvent(keyboard, LV_EVENT_CANCEL, [this]() { Go(Page::kScan); });
}

void ControlPanel::Ask(const std::string& question, std::function<void()> yes, Page back) {
    question_ = question;
    confirmed_ = std::move(yes);
    confirm_back_ = back;
    Go(Page::kConfirm);
}

void ControlPanel::BuildConfirm() {
    lv_obj_t* label = lv_label_create(content_);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, width_ - 24);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(label, name_font_, 0);
    lv_label_set_text(label, question_.c_str());
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 56);
    const int half = (width_ - 36) / 2;
    Button(content_, "Cancel", 12, 168, half, 42, [this]() { Go(confirm_back_); });
    Button(content_, "Yes", 24 + half, 168, half, 42, [this]() {
        Go(confirm_back_);
        if (confirmed_) confirmed_();
    });
}

void ControlPanel::ShowScanResults(const std::vector<WifiNetwork>& networks) {
    networks_ = networks;
    scanning_ = false;
    if (open_ && page_ == Page::kScan && !switching_) Build();
}

void ControlPanel::ShowMessage(const std::string& message) {
    if (!open_ || content_ == nullptr || switching_) {
        pending_message_ = message;
        return;
    }
    if (toast_ == nullptr) {
        toast_ = lv_label_create(content_);
        lv_label_set_long_mode(toast_, LV_LABEL_LONG_WRAP);
        lv_obj_set_size(toast_, width_ - 32, LV_SIZE_CONTENT);
        lv_obj_set_style_text_font(toast_, &lv_font_montserrat_14, 0);
        lv_obj_set_style_pad_all(toast_, 6, 0);
        lv_obj_set_style_radius(toast_, 8, 0);
        lv_obj_set_style_bg_color(toast_, lv_color_hex(kAccent), 0);
        lv_obj_set_style_bg_opa(toast_, LV_OPA_COVER, 0);
        lv_obj_set_style_text_align(toast_, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_label_set_text(toast_, message.c_str());
    // Over the keyboard's top row on the password page, above the buttons elsewhere.
    lv_obj_set_pos(toast_, 16, page_ == Page::kPassword ? 84 : 156);
    lv_obj_move_foreground(toast_);
    if (toast_timer_ != nullptr) lv_timer_delete(toast_timer_);
    toast_timer_ = lv_timer_create(
        [](lv_timer_t* timer) {
            auto* self = static_cast<ControlPanel*>(lv_timer_get_user_data(timer));
            if (self->toast_ != nullptr) lv_obj_delete(self->toast_);
            self->toast_ = nullptr;
            self->toast_timer_ = nullptr;
            lv_timer_delete(timer);
        },
        4000, this);
}

void ControlPanel::Refresh() {
    if (!open_ || switching_) return;
    if (page_ == Page::kHome) {
        lv_label_set_text(live_label_, host_.BatteryText().c_str());
        lv_label_set_text(wifi_label_, (LV_SYMBOL_WIFI "  " + host_.WifiStatus()).c_str());
        lv_label_set_text(web_label_, host_.WebText().c_str());
    } else if (page_ == Page::kWifi) {
        if (!host_.InPhoneSetup() && host_.SavedNetworks() != shown_saved_) {
            if (toast_ != nullptr) pending_message_ = lv_label_get_text(toast_);
            Build();
            return;
        }
        lv_label_set_text(live_label_, host_.WifiStatus().c_str());
    }
}

}  // namespace kuku
