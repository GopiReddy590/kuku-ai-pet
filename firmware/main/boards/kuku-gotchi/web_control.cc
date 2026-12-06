#include "web_control.h"

#include "application.h"
#include "board.h"
#include "settings.h"
#include "system_info.h"

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/task.h>
#include <web_socket.h>
#include <wifi_manager.h>

#define TAG "WebControl"

namespace {
constexpr int kStepMs = 250;
constexpr int64_t kReportMs = 1000;      // changes are sent within this
constexpr int64_t kHeartbeatMs = 20000;  // the server drops a silent device after 60 s
constexpr int64_t kRetryFirstMs = 3000;
constexpr int64_t kRetryLongestMs = 60000;
constexpr size_t kMaxCommand = 2048;  // a 400 character message and its wrapping
constexpr size_t kMaxQueued = 8;

int64_t NowMs() { return esp_timer_get_time() / 1000; }

// The settings page and pairing must be finished first.
bool Ready() {
    const auto state = Application::GetInstance().GetDeviceState();
    return WifiManager::GetInstance().IsConnected() && state != kDeviceStateStarting &&
           state != kDeviceStateActivating && state != kDeviceStateWifiConfiguring &&
           state != kDeviceStateUpgrading;
}
}  // namespace

void WebControl::Start(bool enabled, std::function<std::string()> report,
                       std::function<void(const std::string&)> command) {
    enabled_ = enabled;
    report_ = std::move(report);
    command_ = std::move(command);
    xTaskCreate([](void* arg) { static_cast<WebControl*>(arg)->Run(); }, "kuku_web", 8192, this, 1, nullptr);
}

void WebControl::Close() {
    socket_.reset();
    std::lock_guard<std::mutex> lock(inbox_mutex_);
    commands_.clear();
    pings_.clear();
}

bool WebControl::Connect() {
    Settings settings("websocket", false);
    std::string url = settings.GetString("url");
    const std::string token = settings.GetString("token");
    const std::string voice = "/device/ws";
    const auto at = url.rfind(voice);
    if (token.empty() || at == std::string::npos) {
        status_ = Status::kNotPaired;
        return false;
    }
    url.replace(at, voice.size(), "/device/control");

    socket_ = Board::GetInstance().GetNetwork()->CreateWebSocket(2);
    if (!socket_) return false;
    socket_->SetHeader("Authorization", ("Bearer " + token).c_str());
    socket_->SetHeader("Device-Id", SystemInfo::GetMacAddress().c_str());
    socket_->SetHeader("Client-Id", Board::GetInstance().GetUuid().c_str());
    socket_->OnData([this](const char* data, size_t length, bool binary) {
        if (binary || length > kMaxCommand) return;
        std::lock_guard<std::mutex> lock(inbox_mutex_);
        if (commands_.size() < kMaxQueued) commands_.emplace_back(data, length);
    });
    socket_->OnPing([this](const char* data, size_t length) {
        std::lock_guard<std::mutex> lock(inbox_mutex_);
        if (pings_.size() < kMaxQueued) pings_.emplace_back(data, length);
    });
    socket_->OnDisconnected([this]() { lost_ = true; });
    lost_ = false;
    if (!socket_->Connect(url.c_str())) {
        ESP_LOGW(TAG, "Could not connect to the website service");
        return false;
    }
    ESP_LOGI(TAG, "Connected for website control, free internal memory %u, lowest %u",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
    return true;
}

void WebControl::Run() {
    int64_t retry_at = 0;
    int64_t retry_delay = kRetryFirstMs;
    int64_t reported_at = 0;
    int64_t checked_at = 0;
    std::string reported;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(kStepMs));
        const int64_t now = NowMs();
        if (!enabled_) {
            if (socket_) {
                ESP_LOGI(TAG, "Website control switched off");
                Close();
            }
            status_ = Status::kOff;
            retry_at = 0;
            retry_delay = kRetryFirstMs;
            continue;
        }
        if (socket_ && (lost_ || !socket_->IsConnected() || !Ready())) {
            ESP_LOGI(TAG, "Website control connection closed");
            Close();
            retry_at = now + retry_delay;
        }
        if (Application::GetInstance().IsPairing()) {
            status_ = Status::kNotPaired;
            retry_at = 0;
            retry_delay = kRetryFirstMs;
            continue;
        }
        if (!socket_) {
            if (status_ != Status::kNotPaired) status_ = Status::kConnecting;
            if (!Ready() || now < retry_at) continue;
            if (!Connect()) {
                // Refused connections are how a removal on the website shows up.
                if (status_ != Status::kNotPaired) Application::GetInstance().CheckPairing();
                Close();
                retry_at = now + retry_delay;
                retry_delay = std::min(retry_delay * 2, kRetryLongestMs);
                continue;
            }
            status_ = Status::kConnected;
            retry_delay = kRetryFirstMs;
            reported.clear();
            checked_at = 0;
        }

        std::deque<std::string> commands;
        std::deque<std::string> pings;
        {
            std::lock_guard<std::mutex> lock(inbox_mutex_);
            commands.swap(commands_);
            pings.swap(pings_);
        }
        for (const auto& ping : pings) socket_->SendPong(ping.data(), ping.size());
        for (const auto& command : commands) {
            command_(command);
            checked_at = 0;  // report the result straight away
        }
        if (now - checked_at >= kReportMs) {
            checked_at = now;
            const std::string current = report_();
            if (current != reported || now - reported_at >= kHeartbeatMs) {
                if (socket_->Send(current)) {
                    reported = current;
                    reported_at = now;
                } else {
                    lost_ = true;
                }
            }
        }
    }
}
