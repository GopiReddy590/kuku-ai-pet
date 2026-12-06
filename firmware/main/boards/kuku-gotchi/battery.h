#pragma once

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>

#include "config.h"

// Reads the battery voltage and maps it to an approximate charge level. ADC2 is
// shared with Wi-Fi, so a read can fail; the last good value is kept. There is no
// usable charging-detect pin (GPIO33-37 belong to the PSRAM).
class KukuBattery {
public:
    KukuBattery() {
        adc_oneshot_unit_init_cfg_t unit = {};
        unit.unit_id = BATTERY_ADC_UNIT;
        ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit, &adc_));
        adc_oneshot_chan_cfg_t channel = {};
        channel.atten = ADC_ATTEN_DB_12;
        channel.bitwidth = ADC_BITWIDTH_DEFAULT;
        ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_, BATTERY_ADC_CHANNEL, &channel));
        adc_cali_curve_fitting_config_t calibration = {};
        calibration.unit_id = BATTERY_ADC_UNIT;
        calibration.chan = BATTERY_ADC_CHANNEL;
        calibration.atten = ADC_ATTEN_DB_12;
        calibration.bitwidth = ADC_BITWIDTH_DEFAULT;
        ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&calibration, &calibration_));
    }

    // Battery millivolts, or 0 while no reading has succeeded.
    int Millivolts() {
        int total = 0, good = 0;
        for (int i = 0; i < 8; ++i) {
            int raw = 0, mv = 0;
            if (adc_oneshot_read(adc_, BATTERY_ADC_CHANNEL, &raw) == ESP_OK &&
                adc_cali_raw_to_voltage(calibration_, raw, &mv) == ESP_OK) {
                total += mv;
                ++good;
            }
        }
        if (good > 0) {
            last_mv_ = total / good * BATTERY_DIVIDER_RATIO;
        }
        return last_mv_;
    }

    // Piecewise estimate for a single lithium cell; not calibrated for this battery.
    static int Level(int mv) {
        static constexpr struct { int mv; int percent; } curve[] = {
            {3300, 0}, {3600, 10}, {3700, 30}, {3800, 50}, {3950, 70}, {4100, 90}, {4180, 100}};
        if (mv <= curve[0].mv) return 0;
        for (size_t i = 1; i < sizeof(curve) / sizeof(curve[0]); ++i) {
            if (mv < curve[i].mv) {
                return curve[i - 1].percent + (mv - curve[i - 1].mv) *
                       (curve[i].percent - curve[i - 1].percent) / (curve[i].mv - curve[i - 1].mv);
            }
        }
        return 100;
    }

private:
    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_cali_handle_t calibration_ = nullptr;
    int last_mv_ = 0;
};
