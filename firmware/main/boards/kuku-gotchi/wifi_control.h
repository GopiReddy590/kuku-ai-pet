// Wi-Fi actions behind the control panel. Slow work runs on its own task, one job at a time.
#pragma once

#include "panel.h"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <functional>
#include <mutex>
#include <string>
#include <vector>

class WifiControl {
public:
    // Results are reported through these, from the Wi-Fi task.
    std::function<void(const std::string&)> on_message;
    std::function<void(const std::vector<kuku::WifiNetwork>&)> on_scan;

    void Start();

    // These return the last known state at once; the screen must never wait for Wi-Fi.
    std::string Status();
    bool InPhoneSetup();
    std::vector<std::string> SavedNetworks();
    // The network in use and its strength; empty when not connected.
    void Current(std::string& name, std::string& signal);
    // Asks for that state to be re-read.
    void Refresh();

    void ConnectSaved(const std::string& name);
    void Forget(const std::string& name);
    void Scan();
    void Join(const std::string& name, const std::string& password);

private:
    void Post(std::function<void()> job);
    // Restarts the connection preferring `name`; true once connected to it.
    bool SwitchTo(const std::string& name);
    void Restart();
    void UpdateState();  // Wi-Fi task only
    void Message(const std::string& text);

    QueueHandle_t jobs_ = nullptr;
    std::mutex state_mutex_;
    std::vector<std::string> saved_;
    std::string status_ = "Checking...";
    bool phone_setup_ = false;
    std::string current_;
    std::string signal_;
};
