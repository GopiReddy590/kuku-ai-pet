#include "wifi_control.h"

#include <esp_log.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <freertos/task.h>
#include <ssid_manager.h>
#include <wifi_manager.h>

#include <algorithm>
#include <cstring>

namespace {
constexpr int kConnectWaitMs = 25000;
constexpr int kMaxListed = 15;

int SavedIndex(const std::string& name) {
    const auto& list = SsidManager::GetInstance().GetSsidList();
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].ssid == name) return static_cast<int>(i);
    }
    return -1;
}

bool Supported(wifi_auth_mode_t mode) {
    return mode == WIFI_AUTH_OPEN || mode == WIFI_AUTH_OWE || mode == WIFI_AUTH_WEP || mode == WIFI_AUTH_WPA_PSK ||
           mode == WIFI_AUTH_WPA2_PSK || mode == WIFI_AUTH_WPA_WPA2_PSK || mode == WIFI_AUTH_WPA3_PSK ||
           mode == WIFI_AUTH_WPA2_WPA3_PSK;
}

// Phone setup (the pet's own hotspot) blocks joining from the screen. Leaving it first lets the screen's
// own network list and keyboard work. True when it was on.
bool LeaveSetup() {
    auto& wifi = WifiManager::GetInstance();
    if (!wifi.IsConfigMode()) return false;
    wifi.StopConfigAp();
    return true;
}
}  // namespace

void WifiControl::Start() {
    jobs_ = xQueueCreate(4, sizeof(std::function<void()>*));
    xTaskCreate(
        [](void* arg) {
            auto* self = static_cast<WifiControl*>(arg);
            std::function<void()>* job = nullptr;
            for (;;) {
                if (xQueueReceive(self->jobs_, &job, portMAX_DELAY) == pdTRUE) {
                    (*job)();
                    delete job;
                }
            }
        },
        "kuku_wifi", 8192, this, 2, nullptr);
}

void WifiControl::Post(std::function<void()> job) {
    auto* queued = new std::function<void()>(std::move(job));
    if (xQueueSend(jobs_, &queued, 0) != pdTRUE) {
        delete queued;
        Message("Wi-Fi is busy. Try again shortly");
    }
}

void WifiControl::Message(const std::string& text) {
    if (on_message) on_message(text);
}

std::string WifiControl::Status() {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return status_;
}

bool WifiControl::InPhoneSetup() {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return phone_setup_;
}

std::vector<std::string> WifiControl::SavedNetworks() {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return saved_;
}

void WifiControl::Current(std::string& name, std::string& signal) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    name = current_;
    signal = signal_;
}

void WifiControl::Refresh() {
    // Silently skipped while the Wi-Fi task is busy; it updates the state itself.
    if (uxQueueMessagesWaiting(jobs_) > 0) return;
    auto* job = new std::function<void()>([this]() { UpdateState(); });
    if (xQueueSend(jobs_, &job, 0) != pdTRUE) delete job;
}

// The stored list is only touched by the Wi-Fi task; the panel reads this copy.
void WifiControl::UpdateState() {
    auto& wifi = WifiManager::GetInstance();
    const bool setup = wifi.IsConfigMode();
    std::string status = "Not connected";
    std::string current;
    std::string signal;
    if (setup) {
        status = "Phone setup is on";
    } else if (wifi.IsConnected()) {
        const int rssi = wifi.GetRssi();
        current = wifi.GetSsid();
        signal = rssi >= -60 ? "strong" : rssi >= -72 ? "fair" : "weak";
        status = current + ", " + signal;
    }
    std::vector<std::string> names;
    for (const auto& item : SsidManager::GetInstance().GetSsidList()) names.push_back(item.ssid);
    std::lock_guard<std::mutex> lock(state_mutex_);
    phone_setup_ = setup;
    status_ = std::move(status);
    current_ = std::move(current);
    signal_ = std::move(signal);
    saved_ = std::move(names);
}

void WifiControl::Restart() {
    auto& wifi = WifiManager::GetInstance();
    wifi.StopStation();
    wifi.StartStation();
}

bool WifiControl::SwitchTo(const std::string& name) {
    auto& wifi = WifiManager::GetInstance();
    SsidManager::GetInstance().SetPreferred(name);
    Restart();
    UpdateState();
    bool connected = false;
    for (int waited = 0; waited < kConnectWaitMs; waited += 250) {
        vTaskDelay(pdMS_TO_TICKS(250));
        if (wifi.IsConnected()) {
            // Connected to something else means the chosen network failed.
            connected = wifi.GetSsid() == name;
            break;
        }
    }
    SsidManager::GetInstance().SetPreferred("");
    UpdateState();
    return connected;
}

void WifiControl::ConnectSaved(const std::string& name) {
    Post([this, name]() {
        if (WifiManager::GetInstance().IsConfigMode()) return;
        if (WifiManager::GetInstance().IsConnected() && WifiManager::GetInstance().GetSsid() == name) {
            Message("Already connected to " + name);
        } else if (SwitchTo(name)) {
            Message("Connected to " + name);
        } else {
            Message("Could not connect to " + name);
            if (!WifiManager::GetInstance().IsConnected()) Restart();
        }
    });
}

void WifiControl::Join(const std::string& name, const std::string& password) {
    Post([this, name, password]() {
        const bool was_setup = LeaveSetup();
        auto& saved = SsidManager::GetInstance();
        const int existing = SavedIndex(name);
        const std::string previous = existing >= 0 ? saved.GetSsidList()[existing].password : "";
        saved.AddSsid(name, password);
        if (SwitchTo(name)) {
            Message("Connected to " + name);
            if (was_setup) {
                // The rest of the start-up was waiting for the hotspot; a restart picks up the saved network.
                vTaskDelay(pdMS_TO_TICKS(1500));
                esp_restart();
            }
        } else {
            // Do not keep a password that did not work.
            if (existing >= 0) {
                saved.AddSsid(name, previous);
            } else {
                saved.RemoveSsid(SavedIndex(name));
            }
            Restart();
            Message("Could not join. Check the password");
        }
        UpdateState();
    });
}

void WifiControl::Forget(const std::string& name) {
    Post([this, name]() {
        const int index = SavedIndex(name);
        if (index < 0) return;
        const bool current = WifiManager::GetInstance().GetSsid() == name;
        SsidManager::GetInstance().RemoveSsid(index);
        if (current && !WifiManager::GetInstance().IsConfigMode()) Restart();
        UpdateState();
        Message("Forgot " + name);
    });
}

// The connection pauses while looking, so the background connector cannot interfere.
void WifiControl::Scan() {
    Post([this]() {
        std::vector<kuku::WifiNetwork> found;
        if (LeaveSetup()) UpdateState();
        {
            WifiManager::GetInstance().StopStation();
            std::vector<wifi_ap_record_t> records;
            if (esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK && esp_wifi_start() == ESP_OK) {
                vTaskDelay(pdMS_TO_TICKS(100));
                uint16_t count = 0;
                if (esp_wifi_scan_start(nullptr, true) == ESP_OK && esp_wifi_scan_get_ap_num(&count) == ESP_OK) {
                    records.resize(std::min<uint16_t>(count, 40));
                    count = records.size();
                    if (esp_wifi_scan_get_ap_records(&count, records.data()) != ESP_OK) count = 0;
                    records.resize(count);
                }
                esp_wifi_stop();
            }
            std::sort(records.begin(), records.end(),
                      [](const wifi_ap_record_t& a, const wifi_ap_record_t& b) { return a.rssi > b.rssi; });
            for (const auto& record : records) {
                const char* raw = reinterpret_cast<const char*>(record.ssid);
                const std::string name(raw, strnlen(raw, sizeof(record.ssid)));
                const bool listed = std::any_of(found.begin(), found.end(),
                                                [&name](const kuku::WifiNetwork& n) { return n.name == name; });
                if (name.empty() || listed || found.size() >= kMaxListed) continue;
                found.push_back({name, record.rssi,
                                 record.authmode != WIFI_AUTH_OPEN && record.authmode != WIFI_AUTH_OWE,
                                 Supported(record.authmode)});
            }
            // Nothing saved means nothing to reconnect to.
            if (!SsidManager::GetInstance().GetSsidList().empty()) WifiManager::GetInstance().StartStation();
        }
        ESP_LOGI("KukuWifi", "Found %u networks", static_cast<unsigned>(found.size()));
        if (on_scan) on_scan(found);
    });
}
