#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

// Kuku Gotchi: Cheeko Gotchi hardware (OSTB_XIAOZHI_V1.2), ESP32-S3R8.
#include <driver/gpio.h>

// Soft power latch. Low keeps the unit on; high switches it off on battery.
#define POWER_LATCH_GPIO            GPIO_NUM_2
#define POWER_BUTTON_GPIO           GPIO_NUM_3   // active high, external pull-down

// 16 kHz was verified on this board and is what wake word and AFE need.
#define AUDIO_INPUT_SAMPLE_RATE     16000
#define AUDIO_OUTPUT_SAMPLE_RATE    16000

#define AUDIO_I2S_GPIO_MCLK         GPIO_NUM_5
#define AUDIO_I2S_GPIO_BCLK         GPIO_NUM_15
#define AUDIO_I2S_GPIO_WS           GPIO_NUM_16
#define AUDIO_I2S_GPIO_DOUT         GPIO_NUM_6
#define AUDIO_I2S_GPIO_DIN          GPIO_NUM_7
#define AUDIO_CODEC_PA_PIN          GPIO_NUM_4
#define AUDIO_CODEC_ES8311_ADDR     ES8311_CODEC_DEFAULT_ADDR
#define AUDIO_CODEC_ES7210_ADDR     ES7210_CODEC_DEFAULT_ADDR
// ES7210 MIC3 is a loopback of the speaker signal (echo reference).
#define AUDIO_INPUT_REFERENCE       true
#define AUDIO_REFERENCE_MIC_INDEX   2
// Speech was very quiet at 18 dB. The speaker overloads the microphones during playback,
// which device echo cancellation will have to handle.
#define AUDIO_INPUT_GAIN_DB         30.0f
#define AUDIO_REFERENCE_GAIN_DB     30.0f

#define I2C_SDA_PIN                 GPIO_NUM_12
#define I2C_SCL_PIN                 GPIO_NUM_11
#define TOUCH_I2C_ADDRESS           0x15         // CST810

// The touch controller already reports screen coordinates (x 0-295, y 0-239).
// Confirmed on the device from corner taps on 1 December.
#define TOUCH_SWAP_XY               false
#define TOUCH_FLIP_X                false
#define TOUCH_FLIP_Y                false
// The control panel opens with a downward swipe that starts this close to the top.
#define PANEL_SWIPE_EDGE            40
#define PANEL_SWIPE_DISTANCE        50

// Accelerometer, SC7A20 / LIS2DH12 compatible.
#define MOTION_I2C_ADDRESS          0x19
// How the sensor sits in the case, measured on 1 December: x points to the bottom of the
// screen and z out of the back (screen facing up reads z = -1 g). y points to the screen's
// left by the right-hand rule; that direction was not separately confirmed.
#define MOTION_SCREEN_AXIS          2
#define MOTION_SCREEN_SIGN          (-1)
#define MOTION_LOOK_X_AXIS          1     // right edge down: eyes look right
#define MOTION_LOOK_X_SIGN          1
#define MOTION_LOOK_Y_AXIS          2     // tipped back: eyes look up
#define MOTION_LOOK_Y_SIGN          1
#define MOTION_AXES_CALIBRATED      true  // face-down sleep

// Left alone this long, Kuku dozes and the screen dims. Changed on the control panel.
#define KUKU_DOZE_MINUTES           2
#define KUKU_SLEEP_BRIGHTNESS       15

#define BOOT_BUTTON_GPIO            GPIO_NUM_0
#define VOLUME_DOWN_BUTTON_GPIO     GPIO_NUM_39
#define VOLUME_UP_BUTTON_GPIO       GPIO_NUM_40

// JD9853 240x296 panel shown as 296x240 landscape, at the factory 40 MHz.
// GPIO17 is deliberately not used as the panel reset: it senses the battery.
#define DISPLAY_SPI_SCLK_PIN        GPIO_NUM_9
#define DISPLAY_SPI_MOSI_PIN        GPIO_NUM_10
#define DISPLAY_CS_PIN              GPIO_NUM_14
#define DISPLAY_DC_PIN              GPIO_NUM_8
#define DISPLAY_BACKLIGHT_PIN       GPIO_NUM_13
#define DISPLAY_SPI_CLOCK_HZ        (40 * 1000 * 1000)
#define DISPLAY_WIDTH               296
#define DISPLAY_HEIGHT              240
#define DISPLAY_SWAP_XY             true
#define DISPLAY_MIRROR_X            false
#define DISPLAY_MIRROR_Y            true
#define DISPLAY_PANEL_GAP_X         24
#define DISPLAY_PANEL_GAP_Y         0

// Battery sense: GPIO17 (ADC2 channel 6) through a 1:2 divider.
#define BATTERY_ADC_UNIT            ADC_UNIT_2
#define BATTERY_ADC_CHANNEL         ADC_CHANNEL_6
#define BATTERY_DIVIDER_RATIO       2

#endif  // _BOARD_CONFIG_H_
