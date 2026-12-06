// Optional microphone level log for bring-up. Enabled by CONFIG_KUKU_MIC_METER.
#pragma once

#include "codecs/box_audio_codec.h"
#include "sdkconfig.h"

#if CONFIG_KUKU_MIC_METER
#include <esp_log.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>

// Captured frames are interleaved: microphone, then echo reference.
class KukuAudioCodec : public BoxAudioCodec {
public:
    using BoxAudioCodec::BoxAudioCodec;

protected:
    int Read(int16_t* dest, int samples) override {
        const int count = BoxAudioCodec::Read(dest, samples);
        for (int i = 0; i + 1 < count; i += 2) {
            for (int channel = 0; channel < 2; ++channel) {
                const int value = dest[i + channel];
                const int size = std::abs(value);
                squares_[channel] += static_cast<int64_t>(value) * value;
                if (size > peak_[channel]) peak_[channel] = size;
                if (value == 0) ++zeros_[channel];
                if (size >= 32700) ++clipped_[channel];
            }
            ++frames_;
        }
        if (frames_ >= input_sample_rate_) {
            Report();
        }
        return count;
    }

private:
    void Report() {
        int rms[2];
        for (int channel = 0; channel < 2; ++channel) {
            rms[channel] = static_cast<int>(std::sqrt(static_cast<double>(squares_[channel]) / frames_));
        }
        ESP_LOGI("MicMeter", "mic rms=%d peak=%d zero=%d%% clip=%d | ref rms=%d peak=%d zero=%d%%",
                 rms[0], peak_[0], zeros_[0] * 100 / frames_, clipped_[0], rms[1], peak_[1],
                 zeros_[1] * 100 / frames_);
        for (int channel = 0; channel < 2; ++channel) {
            squares_[channel] = 0;
            peak_[channel] = zeros_[channel] = clipped_[channel] = 0;
        }
        frames_ = 0;
    }

    int64_t squares_[2] = {};
    int peak_[2] = {};
    int zeros_[2] = {};
    int clipped_[2] = {};
    int frames_ = 0;
};
#else
using KukuAudioCodec = BoxAudioCodec;
#endif
