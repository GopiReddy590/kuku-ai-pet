// The pull-down control panel: volume, brightness, Wi-Fi, dozing, restart and power off.
// Depends on LVGL only; tests/panel_test.cc drives it with simulated taps on a computer.
#pragma once

#include "safe_area.h"
#include <lvgl.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kuku {

struct WifiNetwork {
    std::string name;
    int rssi;
    bool secure;
    bool supported;  // false for enterprise networks
};

// What the panel can do. Every call comes from the screen task and must return quickly.
class PanelHost {
public:
    virtual ~PanelHost() = default;
    virtual int Volume() = 0;
    virtual void SetVolume(int volume) = 0;
    virtual int Brightness() = 0;
    virtual void SetBrightness(int brightness, bool save) = 0;
    virtual std::string BatteryText() = 0;
    virtual std::string WifiStatus() = 0;
    virtual bool InPhoneSetup() = 0;
    virtual std::vector<std::string> SavedNetworks() = 0;
    virtual void ConnectSaved(const std::string& name) = 0;
    virtual void Forget(const std::string& name) = 0;
    virtual void Scan() = 0;  // answered later through ShowScanResults
    virtual void Join(const std::string& name, const std::string& password) = 0;
    virtual void PhoneSetup() = 0;
    virtual int DozeMinutes() = 0;  // 0 = never
    virtual void SetDozeMinutes(int minutes) = 0;
    virtual std::string WebText() = 0;  // the website connection's state
    virtual void ToggleWeb() = 0;
    virtual void Restart() = 0;
    virtual void PowerOff() = 0;
};

class ControlPanel {
public:
    enum class Page { kHome, kWifi, kScan, kPassword, kConfirm };
    static constexpr int kMinBrightness = 10;  // never a black screen

    explicit ControlPanel(PanelHost& host) : host_(host) {}

    // `name_font` draws network names, which may use characters the symbol font lacks.
    void Create(lv_obj_t* parent, int width, int height, const lv_font_t* name_font);
    // The screen's text font can be replaced while running.
    void SetNameFont(const lv_font_t* font) { name_font_ = font; }
    void Open();
    void Close();
    bool IsOpen() const { return open_; }
    Page page() const { return page_; }

    // The following are called with the screen locked, from any task.
    void ShowScanResults(const std::vector<WifiNetwork>& networks);
    void ShowMessage(const std::string& message);
    // Updates changing text (battery, Wi-Fi state, saved networks) on the current page.
    void Refresh();

private:
    // Distance from the side edges that keeps something covering rows top to bottom clear of the rounded corners.
    int Safe(int top, int bottom, int minimum = 8) const { return SafeInset(top, bottom, height_, minimum); }
    void Go(Page page);
    void Build();
    void BuildHome();
    void BuildWifi();
    void BuildScan();
    void BuildPassword();
    void BuildConfirm();
    void Ask(const std::string& question, std::function<void()> yes, Page back);
    void StartScan();

    lv_obj_t* Label(const std::string& text, int x, int y, int width);
    lv_obj_t* Button(lv_obj_t* parent, const std::string& text, int x, int y, int width, int height,
                     std::function<void()> action);
    lv_obj_t* Slider(int y, int low, int high, int value);
    lv_obj_t* List(int y, int height);
    void Header(const std::string& title, Page back);
    void OnEvent(lv_obj_t* object, lv_event_code_t code, std::function<void()> action);

    PanelHost& host_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* content_ = nullptr;
    lv_obj_t* toast_ = nullptr;
    lv_obj_t* live_label_ = nullptr;  // battery or Wi-Fi state
    lv_obj_t* wifi_label_ = nullptr;
    lv_obj_t* web_label_ = nullptr;
    lv_obj_t* password_box_ = nullptr;
    lv_timer_t* toast_timer_ = nullptr;
    const lv_font_t* name_font_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool open_ = false;
    Page page_ = Page::kHome;
    Page next_page_ = Page::kHome;
    bool switching_ = false;
    bool scanning_ = false;
    int volume_before_mute_ = 70;
    std::vector<WifiNetwork> networks_;
    std::vector<std::string> shown_saved_;
    WifiNetwork joining_ = {};
    std::string question_;
    std::string pending_message_;
    std::function<void()> confirmed_;
    Page confirm_back_ = Page::kHome;
    std::vector<std::unique_ptr<std::function<void()>>> actions_;
};

}  // namespace kuku
