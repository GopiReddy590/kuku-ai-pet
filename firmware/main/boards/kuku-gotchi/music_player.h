// Plays a song that the website streams to the AI Pet. Nothing is saved: the bytes pass through a small
// buffer in memory, are decoded (MP3) and sent to the speaker. Runs on its own task, only while the AI Pet
// is idle, and stops when a conversation starts.
#pragma once

#include <freertos/FreeRTOS.h>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

class WebSocket;
class AudioCodec;

class MusicPlayer {
public:
    // `codec` plays the sound; `changed` is told the song's name and state (0 stopped, 1 playing, 2 paused) so the
    // screen can show it.
    void Start(AudioCodec* codec, std::function<void(const std::string&, int)> changed);
    // The website asked for music: connects to the server and plays what arrives.
    void Open();
    void Stop();
    // From the AI Pet's own screen: "pause", "resume", "prev", "next" or "stop". The page is told.
    void Action(const std::string& what);
    bool active() const { return active_; }

private:
    void Run();
    bool Connect();
    void Handle(const std::string& message);
    void Send(const std::string& message);

    AudioCodec* codec_ = nullptr;
    std::function<void(const std::string&, int)> changed_;
    std::string name_;
    std::atomic<bool> active_{false};
    std::atomic<bool> stop_{false};
    std::atomic<bool> paused_{false};
    std::atomic<bool> restart_{false};
    std::atomic<bool> overflow_{false};
    std::unique_ptr<WebSocket> socket_;

    // A ring buffer in external memory: filled by the socket, emptied by the player task.
    std::mutex mutex_;
    uint8_t* ring_ = nullptr;
    size_t head_ = 0;
    size_t tail_ = 0;
    size_t used_ = 0;
    std::atomic<uint32_t> consumed_{0};
    int channels_ = 2;
    std::atomic<int> seq_{0};
    std::deque<std::string> messages_;
};
