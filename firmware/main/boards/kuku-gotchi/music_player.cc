#include "music_player.h"

#include "application.h"
#include "audio/audio_codec.h"
#include "board.h"
#include "settings.h"
#include "system_info.h"

#include <cJSON.h>
#include <esp_audio_dec_default.h>
#include <esp_audio_simple_dec.h>
#include <esp_audio_simple_dec_default.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/task.h>
#include <web_socket.h>

#include <algorithm>
#include <vector>

#define TAG "Music"

namespace {
constexpr size_t kRing = 192 * 1024;     // about 12 seconds of a 128 kbps song
constexpr size_t kPiece = 4096;          // bytes given to the decoder at a time
constexpr size_t kOutput = 8192;         // room for one decoded MP3 frame
constexpr int64_t kAckMs = 250;
constexpr int64_t kIdleMs = 60000;       // no song for this long closes the connection

int64_t NowMs() { return esp_timer_get_time() / 1000; }

// Averages the source down (or repeats it up) to the speaker's rate, as mono.
class Resampler {
public:
    void Reset(int source_rate, int target_rate) {
        step_ = static_cast<float>(source_rate) / target_rate;
        phase_ = 0;
        sum_ = 0;
        count_ = 0;
        last_ = 0;
    }
    void Add(int sample, std::vector<int16_t>& out) {
        sum_ += sample;
        ++count_;
        phase_ += 1.0f;
        while (phase_ >= step_) {
            if (count_ > 0) last_ = static_cast<int16_t>(sum_ / count_);
            out.push_back(last_);
            sum_ = 0;
            count_ = 0;
            phase_ -= step_;
        }
    }

private:
    float step_ = 1;
    float phase_ = 0;
    long sum_ = 0;
    int count_ = 0;
    int16_t last_ = 0;
};
}  // namespace

void MusicPlayer::Start(AudioCodec* codec, std::function<void(const std::string&, int)> changed) {
    codec_ = codec;
    changed_ = std::move(changed);
}

void MusicPlayer::Action(const std::string& what) {
    if (!active_) return;
    if (what == "pause" || what == "resume") {
        paused_ = what == "pause";
        if (changed_) changed_(name_, paused_ ? 2 : 1);
    } else if (what == "stop") {
        stop_ = true;
        return;
    }
    Send("{\"type\":\"control\",\"action\":\"" + what + "\"}");
}

void MusicPlayer::Open() {
    if (active_.exchange(true)) return;
    stop_ = false;
    xTaskCreate([](void* arg) { static_cast<MusicPlayer*>(arg)->Run(); vTaskDelete(nullptr); }, "kuku_music", 12288, this, 3, nullptr);
}

void MusicPlayer::Stop() { stop_ = true; }

void MusicPlayer::Send(const std::string& message) {
    if (socket_ && socket_->IsConnected()) socket_->Send(message);
}

bool MusicPlayer::Connect() {
    Settings settings("websocket", false);
    std::string url = settings.GetString("url");
    const std::string token = settings.GetString("token");
    const std::string voice = "/device/ws";
    const auto at = url.rfind(voice);
    if (token.empty() || at == std::string::npos) return false;
    url.replace(at, voice.size(), "/device/music");

    socket_ = Board::GetInstance().GetNetwork()->CreateWebSocket(3);
    if (!socket_) return false;
    socket_->SetHeader("Authorization", ("Bearer " + token).c_str());
    socket_->SetHeader("Device-Id", SystemInfo::GetMacAddress().c_str());
    socket_->SetHeader("Client-Id", Board::GetInstance().GetUuid().c_str());
    socket_->OnData([this](const char* data, size_t length, bool binary) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!binary) {
            if (length < 512 && messages_.size() < 8) messages_.emplace_back(data, length);
            return;
        }
        if (ring_ == nullptr || length > kRing - used_) {
            overflow_ = true;  // the page sent faster than the player takes it
            return;
        }
        for (size_t i = 0; i < length;) {
            const size_t room = std::min(length - i, kRing - head_);
            memcpy(ring_ + head_, data + i, room);
            head_ = (head_ + room) % kRing;
            i += room;
        }
        used_ += length;
    });
    socket_->OnDisconnected([this]() { stop_ = true; });
    return static_cast<bool>(socket_->Connect(url.c_str()));
}

void MusicPlayer::Handle(const std::string& message) {
    cJSON* root = cJSON_Parse(message.c_str());
    if (root == nullptr) return;
    const cJSON* type = cJSON_GetObjectItem(root, "type");
    if (cJSON_IsString(type)) {
        const std::string what = type->valuestring;
        if (what == "track") {
            // A new song: forget what was left of the last one.
            const cJSON* name = cJSON_GetObjectItem(root, "name");
            const cJSON* seq = cJSON_GetObjectItem(root, "seq");
            seq_ = cJSON_IsNumber(seq) ? seq->valueint : 0;
            consumed_ = 0;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                head_ = tail_ = used_ = 0;
            }
            restart_ = true;
            paused_ = false;
            if (cJSON_IsString(name)) name_ = name->valuestring;
            if (changed_) changed_(name_, 1);
        } else if (what == "pause") {
            paused_ = true;
            if (changed_) changed_(name_, 2);
        } else if (what == "resume") {
            paused_ = false;
            if (changed_) changed_(name_, 1);
        } else if (what == "stop") {
            stop_ = true;
        }
    }
    cJSON_Delete(root);
}

void MusicPlayer::Run() {
    ring_ = static_cast<uint8_t*>(heap_caps_malloc(kRing, MALLOC_CAP_SPIRAM));
    auto* piece = static_cast<uint8_t*>(heap_caps_malloc(kPiece, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    auto* pcm = static_cast<uint8_t*>(heap_caps_malloc(kOutput, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    esp_audio_simple_dec_handle_t decoder = nullptr;
    bool ok = ring_ && piece && pcm;
    if (ok) {
        head_ = tail_ = used_ = 0;
        consumed_ = 0;
        overflow_ = false;
        paused_ = false;
        restart_ = false;
        esp_audio_dec_register_default();
        esp_audio_simple_dec_register_default();
        ok = Connect();
    }
    ESP_LOGI(TAG, "Music %s", ok ? "connected" : "could not start");

    std::vector<int16_t> out;
    out.reserve(kOutput);
    Resampler resampler;
    bool have_info = false;
    size_t pending = 0;  // bytes in `piece` not yet taken by the decoder
    int64_t acked_at = 0;
    int64_t last_data = NowMs();
    auto open_decoder = [&]() {
        if (decoder) esp_audio_simple_dec_close(decoder);
        decoder = nullptr;
        esp_audio_simple_dec_cfg_t cfg = {};
        cfg.dec_type = ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;
        have_info = false;
        pending = 0;
        return esp_audio_simple_dec_open(&cfg, &decoder) == ESP_AUDIO_ERR_OK;
    };
    if (ok) ok = open_decoder();

    bool was_talking = false;
    while (ok && !stop_) {
        // A conversation has priority: the song waits where it is and goes on when the AI Pet is idle again.
        const bool talking = Application::GetInstance().GetDeviceState() != kDeviceStateIdle;
        if (talking != was_talking) {
            was_talking = talking;
            if (!talking) last_data = NowMs();
            if (changed_) changed_(name_, talking || paused_ ? 2 : 1);
        }
        std::deque<std::string> messages;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            messages.swap(messages_);
        }
        for (const auto& message : messages) Handle(message);
        if (restart_.exchange(false) && !open_decoder()) break;

        const int64_t now = NowMs();
        if (now - acked_at >= kAckMs) {
            acked_at = now;
            Send(std::string("{\"type\":\"ack\",\"seq\":") + std::to_string(seq_.load()) + ",\"bytes\":" + std::to_string(consumed_.load()) + ",\"state\":\"" +
                 (paused_ || talking ? "paused" : "playing") + "\"}");
            Application::GetInstance().GetAudioService().NoteOutput();
        }
        if (overflow_.exchange(false)) {
            Send("{\"type\":\"error\",\"message\":\"The song arrived too fast\"}");
            break;
        }
        if (paused_ || talking) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // Top up the piece from the ring buffer.
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const size_t take = std::min(kPiece - pending, used_);
            for (size_t i = 0; i < take;) {
                const size_t run = std::min(take - i, kRing - tail_);
                memcpy(piece + pending + i, ring_ + tail_, run);
                tail_ = (tail_ + run) % kRing;
                i += run;
            }
            used_ -= take;
            pending += take;
            consumed_ += take;
        }
        if (pending == 0) {
            if (now - last_data > kIdleMs) break;
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        last_data = now;

        esp_audio_simple_dec_raw_t raw = {};
        raw.buffer = piece;
        raw.len = pending;
        while (raw.len > 0 && !stop_) {
            esp_audio_simple_dec_out_t frame = {};
            frame.buffer = pcm;
            frame.len = kOutput;
            const esp_audio_err_t err = esp_audio_simple_dec_process(decoder, &raw, &frame);
            if (err != ESP_AUDIO_ERR_OK && err != ESP_AUDIO_ERR_BUFF_NOT_ENOUGH) {
                // Skips what cannot be decoded (tags, a damaged frame) and goes on.
                ESP_LOGW(TAG, "Decoder error %d", static_cast<int>(err));
                raw.buffer += raw.len;
                raw.len = 0;
                break;
            }
            raw.buffer += raw.consumed;
            raw.len -= raw.consumed;
            if (frame.decoded_size == 0) {
                if (raw.consumed == 0) break;  // needs more bytes
                continue;
            }
            if (!have_info) {
                esp_audio_simple_dec_info_t info = {};
                if (esp_audio_simple_dec_get_info(decoder, &info) != ESP_AUDIO_ERR_OK || info.sample_rate == 0) continue;
                resampler.Reset(info.sample_rate, codec_->output_sample_rate());
                channels_ = info.channel;
                have_info = true;
                ESP_LOGI(TAG, "Song: %u Hz, %u channels", static_cast<unsigned>(info.sample_rate), static_cast<unsigned>(info.channel));
            }
            const int16_t* samples = reinterpret_cast<const int16_t*>(pcm);
            const size_t count = frame.decoded_size / sizeof(int16_t);
            out.clear();
            const int step = channels_ > 1 ? channels_ : 1;
            for (size_t i = 0; i + step <= count; i += step) {
                int mix = 0;
                for (int c = 0; c < step; ++c) mix += samples[i + c];
                resampler.Add(mix / step, out);
            }
            if (!codec_->output_enabled()) codec_->EnableOutput(true);
            codec_->OutputData(out);  // returns as the speaker takes it: this paces the player
        }
        // Keep what the decoder did not take.
        if (raw.len > 0 && raw.buffer != piece) memmove(piece, raw.buffer, raw.len);
        pending = raw.len;
    }

    Send("{\"type\":\"ended\"}");
    if (decoder) esp_audio_simple_dec_close(decoder);
    socket_.reset();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        messages_.clear();
        used_ = 0;
    }
    heap_caps_free(ring_);
    ring_ = nullptr;
    heap_caps_free(piece);
    heap_caps_free(pcm);
    ESP_LOGI(TAG, "Music stopped");
    if (changed_) changed_("", 0);
    active_ = false;
}
