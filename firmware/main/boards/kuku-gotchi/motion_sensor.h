// SC7A20 / LIS2DH12-compatible accelerometer: 100 Hz, +/-2 g, high resolution.
#pragma once

#include "gestures.h"

#include <driver/i2c_master.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstdint>

class MotionSensor {
public:
    bool Initialize(i2c_master_bus_handle_t bus, uint8_t address) {
        i2c_device_config_t config = {};
        config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        config.device_address = address;
        config.scl_speed_hz = 100 * 1000;
        if (i2c_master_bus_add_device(bus, &config, &device_) != ESP_OK) return false;
        uint8_t id = 0;
        if (!ReadRegisters(0x0f, &id, 1)) {
            ESP_LOGW("Motion", "Accelerometer not answering");
            return false;
        }
        LogRegisters("found");
        if (!Configure()) {
            ESP_LOGW("Motion", "Accelerometer not available");
            return false;
        }
        ESP_LOGI("Motion", "Accelerometer ready, id 0x%02x", id);
        ready_ = true;
        return true;
    }

    bool Read(kuku::Acceleration& result) {
        if (!ready_) return false;
        uint8_t data[6];
        if (!ReadRegisters(0x28, data, sizeof(data))) return false;
        // 12-bit left-justified values, 1 mg per step.
        result.x = static_cast<int16_t>(data[0] | (data[1] << 8)) >> 4;
        result.y = static_cast<int16_t>(data[2] | (data[3] << 8)) >> 4;
        result.z = static_cast<int16_t>(data[4] | (data[5] << 8)) >> 4;
        // A working sensor is never perfectly still. It has been seen to stop updating,
        // and it stays powered while the processor restarts, so set it up afresh.
        if (result.x == last_.x && result.y == last_.y && result.z == last_.z) {
            if (++repeats_ >= kFrozenReads) {
                repeats_ = 0;
                LogRegisters("stopped updating");
                Configure();
            }
            if (repeats_ >= kStaleReads) return false;
        } else {
            repeats_ = 0;
            last_ = result;
        }
        return true;
    }

private:
    static constexpr int kStaleReads = 25;    // identical readings ignored after this many
    static constexpr int kFrozenReads = 250;  // and the sensor is reset after this many

    // Reload the factory settings, then 100 Hz on all axes, +/-2 g, high resolution.
    bool Configure() {
        if (!Write(0x24, 0x80)) return false;  // reboot the sensor's memory
        vTaskDelay(pdMS_TO_TICKS(20));
        return Write(0x20, 0x00) && Write(0x21, 0x00) && Write(0x22, 0x00) && Write(0x24, 0x00) &&
               Write(0x25, 0x00) && Write(0x2e, 0x00) &&  // no filters, interrupts or buffer
               Write(0x23, 0x88) && Write(0x20, 0x57);
    }

    bool ReadRegisters(uint8_t first, uint8_t* data, size_t length) {
        const uint8_t address = length > 1 ? first | 0x80 : first;  // auto-increment
        return i2c_master_transmit_receive(device_, &address, 1, data, length, 50) == ESP_OK;
    }

    void LogRegisters(const char* when) {
        uint8_t control[8] = {};  // 0x20 to 0x27
        if (!ReadRegisters(0x20, control, sizeof(control))) return;
        ESP_LOGI("Motion", "Registers when %s: %02x %02x %02x %02x %02x %02x %02x status %02x", when, control[0],
                 control[1], control[2], control[3], control[4], control[5], control[6], control[7]);
    }

    bool Write(uint8_t reg, uint8_t value) {
        const uint8_t data[2] = {reg, value};
        return i2c_master_transmit(device_, data, sizeof(data), 50) == ESP_OK;
    }

    i2c_master_dev_handle_t device_ = nullptr;
    bool ready_ = false;
    kuku::Acceleration last_ = {};
    int repeats_ = 0;
};
