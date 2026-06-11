#pragma once

#include <Arduino.h>

namespace AirConfig {
static constexpr const char *PROJECT_NAME = "AIR MONITORING";
static constexpr const char *TFT_TITLE = "AIR MONITORING";

static constexpr const char *SENSOR_BLE_NAME = "AIR_SENSOR_01";
static constexpr const char *DISPLAY_BLE_NAME = "AIR_DISPLAY_01";
static constexpr const char *SERVICE_UUID = "12345678-1234-1234-1234-1234567890ab";
static constexpr const char *CHAR_UUID = "abcd1234-5678-90ab-cdef-1234567890ab";

static constexpr uint32_t UPDATE_PERIOD_MS = 2000;
static constexpr uint32_t MAX_DATA_AGE_MS = 7000;

static constexpr const char *AP_SSID = "AIR_MONITORING";
static constexpr const char *AP_PASSWORD = "12345678";
static constexpr const char *MDNS_HOST = "air-monitoring";

static constexpr uint8_t TFT_SCK = 18;
static constexpr uint8_t TFT_MOSI = 23;
static constexpr uint8_t TFT_CS = 5;
static constexpr uint8_t TFT_DC = 27;
static constexpr uint8_t TFT_RST = 14;
static constexpr uint8_t TFT_BL = 13;
static constexpr uint8_t TOUCH_PIN = 25;

static constexpr uint8_t I2C_SDA = 21;
static constexpr uint8_t I2C_SCL = 22;
static constexpr uint8_t MHZ_RX = 16;
static constexpr uint8_t MHZ_TX = 17;
static constexpr uint8_t PMS_RX = 32;
static constexpr uint8_t PMS_TX = 33;
static constexpr uint8_t MIC_PIN = 23;
}  // namespace AirConfig
