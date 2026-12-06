// The "Web" switch: while it is on, a second connection to the Kuku server reports the
// settings shown on the website and receives the owner's commands. Runs on its own task.
#pragma once

#include <freertos/FreeRTOS.h>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

class WebSocket;

class WebControl {
public:
    enum class Status { kOff, kNotPaired, kConnecting, kConnected };

    // `report` describes the current settings as a JSON message; `command` carries one out.
    // Both are called from the web task.
    void Start(bool enabled, std::function<std::string()> report, std::function<void(const std::string&)> command);

    void SetEnabled(bool enabled) { enabled_ = enabled; }
    bool enabled() const { return enabled_; }
    Status status() const { return status_; }

private:
    void Run();
    bool Connect();
    void Close();

    std::function<std::string()> report_;
    std::function<void(const std::string&)> command_;
    std::atomic<bool> enabled_{false};
    std::atomic<bool> lost_{false};
    std::atomic<Status> status_{Status::kOff};
    std::unique_ptr<WebSocket> socket_;
    // Filled by the connection's receive task, emptied by the web task.
    std::mutex inbox_mutex_;
    std::deque<std::string> commands_;
    std::deque<std::string> pings_;
};
