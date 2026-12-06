// Drives the control panel with simulated taps on a computer. Build against a host build of
// LVGL (32-bit colour, keyboard and Montserrat 14 and 20 enabled):
//   panel_test <screenshots.ppm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../panel.h"

namespace {
constexpr int kWidth = 296;
constexpr int kHeight = 240;
uint32_t frame[kWidth * kHeight];
uint32_t draw_buffer[kWidth * kHeight];
uint32_t clock_ms = 0;
int touch_x = 0;
int touch_y = 0;
bool touching = false;
std::vector<std::vector<uint32_t>> shots;

void Flush(lv_display_t* display, const lv_area_t* area, uint8_t* pixels) {
    const auto* source = reinterpret_cast<const uint32_t*>(pixels);
    const int width = lv_area_get_width(area);
    for (int y = area->y1; y <= area->y2; ++y, source += width) {
        std::memcpy(&frame[y * kWidth + area->x1], source, width * sizeof(uint32_t));
    }
    lv_display_flush_ready(display);
}

void Run(int ms) {
    for (int t = 0; t < ms; t += 10) {
        clock_ms += 10;
        lv_timer_handler();
    }
}
void Tap(int x, int y) {
    touch_x = x;
    touch_y = y;
    touching = true;
    Run(120);
    touching = false;
    Run(150);
}
void Drag(int x0, int y0, int x1, int y1) {
    touching = true;
    for (int i = 0; i <= 10; ++i) {
        touch_x = x0 + (x1 - x0) * i / 10;
        touch_y = y0 + (y1 - y0) * i / 10;
        Run(40);
    }
    touching = false;
    Run(150);
}

// The visible label showing `text`, anywhere under `object`.
lv_obj_t* FindLabel(lv_obj_t* object, const std::string& text) {
    if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return nullptr;
    if (lv_obj_check_type(object, &lv_label_class) && std::string(lv_label_get_text(object)).find(text) != std::string::npos) {
        return object;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); ++i) {
        if (lv_obj_t* found = FindLabel(lv_obj_get_child(object, i), text)) return found;
    }
    return nullptr;
}
bool Shows(const std::string& text) { return FindLabel(lv_screen_active(), text) != nullptr; }
// Taps the middle of the button (or label) showing `text`, which must be on screen.
void TapText(const std::string& text) {
    lv_obj_t* label = FindLabel(lv_screen_active(), text);
    if (label == nullptr) {
        std::fprintf(stderr, "not on screen: %s\n", text.c_str());
        assert(false);
    }
    lv_obj_t* target = lv_obj_check_type(lv_obj_get_parent(label), &lv_button_class) ? lv_obj_get_parent(label) : label;
    lv_area_t area;
    lv_obj_get_coords(target, &area);
    assert(area.x1 >= 0 && area.y1 >= 0 && area.x2 < kWidth && area.y2 < kHeight);
    Tap((area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
}
void Shot() {
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(nullptr);
    shots.emplace_back(frame, frame + kWidth * kHeight);
}

struct FakeHost : kuku::PanelHost {
    int volume = 70, brightness = 75, doze = 2;
    int saved_volume_calls = 0, brightness_saves = 0, scans = 0, restarts = 0, power_offs = 0, phone = 0;
    std::vector<std::string> saved = {"Home Network", "Office"};
    std::vector<std::string> connected, forgotten;
    std::vector<std::pair<std::string, std::string>> joined;
    std::string battery = "Battery 84%";
    bool setup = false;
    int Volume() override { return volume; }
    void SetVolume(int v) override { volume = v, ++saved_volume_calls; }
    int Brightness() override { return brightness; }
    void SetBrightness(int b, bool save) override { brightness = b, brightness_saves += save; }
    std::string BatteryText() override { return battery; }
    std::string WifiStatus() override { return "Home Network, strong"; }
    bool InPhoneSetup() override { return setup; }
    std::vector<std::string> SavedNetworks() override { return saved; }
    void ConnectSaved(const std::string& name) override { connected.push_back(name); }
    void Forget(const std::string& name) override {
        forgotten.push_back(name);
        for (size_t i = 0; i < saved.size(); ++i) {
            if (saved[i] == name) saved.erase(saved.begin() + i);
        }
    }
    void Scan() override { ++scans; }
    void Join(const std::string& name, const std::string& password) override { joined.emplace_back(name, password); }
    void PhoneSetup() override { ++phone; }
    int DozeMinutes() override { return doze; }
    void SetDozeMinutes(int m) override { doze = m; }
    void Restart() override { ++restarts; }
    bool web = false, web_connected = false;
    std::string WebText() override { return !web ? "Web: off" : web_connected ? "Web: connected" : "Web: connecting"; }
    void ToggleWeb() override { web = !web; web_connected = false; }
    void PowerOff() override { ++power_offs; }
};
}  // namespace

int main(int argc, char** argv) {
    lv_init();
    lv_tick_set_cb([]() -> uint32_t { return clock_ms; });
    lv_display_t* display = lv_display_create(kWidth, kHeight);
    lv_display_set_flush_cb(display, Flush);
    lv_display_set_buffers(display, draw_buffer, nullptr, sizeof(draw_buffer), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_indev_t* input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(input, [](lv_indev_t*, lv_indev_data_t* data) {
        data->point.x = touch_x;
        data->point.y = touch_y;
        data->state = touching ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });

    FakeHost host;
    kuku::ControlPanel panel(host);
    panel.Create(lv_screen_active(), kWidth, kHeight, &lv_font_montserrat_20);
    assert(!panel.IsOpen());
    panel.Open();
    Run(100);
    assert(panel.IsOpen() && Shows("Battery 84%") && Shows("Home Network, strong"));
    Shot();

    // Volume: drag, mute, unmute.
    Drag(180, 61, 232, 61);
    assert(host.volume >= 95 && host.saved_volume_calls == 1);
    const int loud = host.volume;
    Tap(30, 61);
    assert(host.volume == 0 && Shows("0%"));
    Tap(30, 61);
    assert(host.volume == loud);
    // Brightness never goes fully dark, and is saved on release only.
    Drag(150, 101, 10, 101);
    assert(host.brightness == kuku::ControlPanel::kMinBrightness && host.brightness_saves == 1);
    Drag(80, 101, 180, 101);
    assert(host.brightness > 50 && host.brightness_saves == 2);
    // Doze time cycles.
    TapText("Doze: 2 min");
    assert(host.doze == 5 && Shows("Doze: 5 min"));
    TapText("Doze: 5 min");
    TapText("Doze: 10 min");
    assert(host.doze == 0 && Shows("Doze: never"));
    assert(!Shows("Face"));
    // The website connection is switched here and shows its state.
    TapText("Web: off");
    assert(host.web && Shows("Web: connecting"));
    host.web_connected = true;
    panel.Refresh();
    assert(Shows("Web: connected"));
    TapText("Web: connected");
    assert(!host.web && Shows("Web: off"));
    host.battery = "Battery 83%";
    panel.Refresh();
    assert(Shows("Battery 83%"));

    // Wi-Fi: switch to a saved network, and forget one with confirmation.
    TapText("Home Network, strong");
    assert(panel.page() == kuku::ControlPanel::Page::kWifi);
    Shot();
    TapText("Office");
    assert(host.connected.size() == 1 && host.connected[0] == "Office" && Shows("Connecting to Office"));
    Run(4500);
    assert(!Shows("Connecting to Office"));
    Tap(265, 64 + 38 + 17);  // second row's bin
    assert(Shows("Forget this network?"));
    Shot();
    TapText("Cancel");
    assert(host.forgotten.empty() && panel.page() == kuku::ControlPanel::Page::kWifi);
    Tap(265, 64 + 38 + 17);
    TapText("Yes");
    assert(host.forgotten.size() == 1 && host.forgotten[0] == "Office");
    assert(!Shows("Office"));

    // Scan, join an open network, then one with a password.
    TapText("Find networks");
    assert(host.scans == 1 && Shows("Searching"));
    panel.ShowScanResults({{"Cafe Guest", -55, false, true}, {"Neighbour", -70, true, true}, {"Corp", -66, true, false},
                           {"A very long network name that must be shortened", -80, true, true}});
    Run(100);
    assert(Shows("Cafe Guest") && Shows("open") && Shows("fair"));
    Shot();
    TapText("Corp");
    assert(host.joined.empty() && Shows("not supported"));
    TapText("Cafe Guest");
    assert(host.joined.size() == 1 && host.joined[0].first == "Cafe Guest" && host.joined[0].second.empty());
    assert(panel.page() == kuku::ControlPanel::Page::kWifi && Shows("Joining Cafe Guest"));
    TapText("Find networks");
    panel.ShowScanResults({{"Neighbour", -70, true, true}});
    Run(100);
    TapText("Neighbour");
    assert(panel.page() == kuku::ControlPanel::Page::kPassword);
    // Real key taps: the first letters of the first row, then OK too early.
    Tap(60, 105);
    Tap(90, 105);
    lv_obj_t* box = nullptr;
    lv_obj_t* content = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 0), 0);
    lv_obj_t* keyboard = nullptr;
    for (uint32_t i = 0; i < lv_obj_get_child_count(content); ++i) {
        lv_obj_t* child = lv_obj_get_child(content, i);
        if (lv_obj_check_type(child, &lv_textarea_class)) box = child;
        if (lv_obj_check_type(child, &lv_keyboard_class)) keyboard = child;
    }
    assert(box != nullptr && keyboard != nullptr);
    assert(std::strlen(lv_textarea_get_text(box)) == 2);
    Shot();
    Tap(255, 213);  // OK key, bottom right
    assert(host.joined.size() == 1 && Shows("at least 8"));
    lv_textarea_set_text(box, "example-pass");
    Tap(255, 213);
    assert(host.joined.size() == 2 && host.joined[1].first == "Neighbour" && host.joined[1].second == "example-pass");
    assert(panel.page() == kuku::ControlPanel::Page::kWifi);

    // Phone setup closes the panel.
    TapText("Use my phone");
    assert(host.phone == 1 && !panel.IsOpen());
    host.setup = true;
    panel.Open();
    Run(100);
    TapText("Home Network, strong");
    assert(Shows("Stop setup"));
    Tap(58, 21);  // back
    host.setup = false;

    // Restart and power off ask first.
    TapText("Restart");
    TapText("Cancel");
    assert(host.restarts == 0);
    TapText("Restart");
    TapText("Yes");
    assert(host.restarts == 1);
    TapText("Power off");
    Shot();
    TapText("Yes");
    assert(host.power_offs == 1);

    // Closing: the cross, or a swipe up.
    Tap(241, 21);
    assert(!panel.IsOpen());
    panel.Open();
    Run(100);
    Drag(150, 200, 150, 40);
    assert(!panel.IsOpen());

    if (argc > 1) {
        const int columns = 3, gap = 6;
        const int rows = (static_cast<int>(shots.size()) + columns - 1) / columns;
        const int sheet_width = columns * (kWidth + gap) + gap, sheet_height = rows * (kHeight + gap) + gap;
        std::vector<uint32_t> sheet(sheet_width * sheet_height, 0xff6a6a6a);
        for (size_t i = 0; i < shots.size(); ++i) {
            const int left = gap + (i % columns) * (kWidth + gap), top = gap + (i / columns) * (kHeight + gap);
            for (int y = 0; y < kHeight; ++y) {
                std::memcpy(&sheet[(top + y) * sheet_width + left], &shots[i][y * kWidth], kWidth * 4);
            }
        }
        FILE* out = std::fopen(argv[1], "wb");
        assert(out != nullptr);
        std::fprintf(out, "P6\n%d %d\n255\n", sheet_width, sheet_height);
        for (uint32_t pixel : sheet) {
            const unsigned char rgb[3] = {static_cast<unsigned char>(pixel >> 16),
                                          static_cast<unsigned char>(pixel >> 8), static_cast<unsigned char>(pixel)};
            std::fwrite(rgb, 1, 3, out);
        }
        std::fclose(out);
    }
    std::puts("control panel checks passed");
    return 0;
}
