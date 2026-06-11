#include <Arduino.h>
#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>

#include "../include/air_packet.h"
#include "kstu_logo.h"
#include "../include/shared_config.h"
#include "web_ui.h"

static constexpr uint16_t TFT_WIDTH = 240;
static constexpr uint16_t TFT_HEIGHT = 320;
static constexpr uint16_t COLOR_DARK_GREY = 0x7BEF;
static constexpr uint32_t SHORT_TOUCH_MS = 60;
static constexpr uint32_t BLE_SCAN_MS = 5000;
static constexpr uint32_t BLE_RESCAN_GAP_MS = 1500;
static constexpr uint32_t QR_CAROUSEL_MS = 3000;
static constexpr float OR_TEMP_MIN_C = 20.0f;
static constexpr float OR_TEMP_MAX_C = 23.0f;
static constexpr float OR_HUM_MIN = 30.0f;
static constexpr float OR_HUM_MAX = 60.0f;
static constexpr int OR_CO2_MAX_PPM = 1000;
static constexpr int OR_PM25_MAX_UG = 15;

Adafruit_ST7789 tft(&SPI, AirConfig::TFT_CS, AirConfig::TFT_DC, AirConfig::TFT_RST);
WebServer webServer(80);

static const NimBLEAdvertisedDevice *advDevice = nullptr;
static NimBLEClient *bleClient = nullptr;
static NimBLERemoteCharacteristic *airCharacteristic = nullptr;
static bool doConnect = false;
static uint32_t lastScanStartedMs = 0;
static bool qrZoomMode = false;
static uint8_t qrCarouselScreen = 255;
static uint32_t qrCarouselMs = 0;

struct DisplayState {
  uint8_t screen = 0;
  bool bleConnected = false;
  bool bleScanning = false;
  uint32_t packets = 0;
  uint32_t lastPacketMs = 0;
  String lastJson = "{}";
  AirPacket packet;
  AirStatus shownStatus = AirStatus::NoConnection;
};

DisplayState state;

static constexpr uint8_t HISTORY_SIZE = 30;
struct HistoryPoint {
  int16_t temp10 = -1;
  int16_t hum10 = -1;
  int16_t pressure10 = -1;
  int16_t co2 = -1;
  int16_t pm1 = -1;
  int16_t pm25 = -1;
  int16_t pm10 = -1;
  int16_t noise = -1;
};

HistoryPoint history[HISTORY_SIZE];
uint8_t historyIndex = 0;
uint8_t historyCount = 0;

static const char RU_TITLE[] = "\xD0\x9C\xD0\x9E\xD0\x9D\xD0\x98\xD0\xA2\xD0\x9E\xD0\xA0\xD0\x98\xD0\x9D\xD0\x93\x20\xD0\x92\xD0\x9E\xD0\x97\xD0\x94\xD0\xA3\xD0\xA5\xD0\x90";
static const char RU_NORMAL[] = "\xD0\x9D\xD0\x9E\xD0\xA0\xD0\x9C\xD0\x90";
static const char RU_LOADING[] = "\xD0\x97\xD0\x90\xD0\x93\xD0\xA0\xD0\xA3\xD0\x97\xD0\x9A\xD0\x90";
static const char RU_BOOT1[] = "\xD0\x91\xD0\x95\xD0\xA1\xD0\x9F\xD0\xA0\xD0\x9E\xD0\x92\xD0\x9E\xD0\x94\xD0\x9D\xD0\x9E\xD0\x99\x20\xD0\xA6\xD0\x98\xD0\xA4\xD0\xA0\xD0\x9E\xD0\x92\xD0\x9E\xD0\x99";
static const char RU_BOOT2[] = "\xD0\x9C\xD0\x9E\xD0\x9D\xD0\x98\xD0\xA2\xD0\x9E\xD0\xA0\x20\xD0\x92\xD0\x9E\xD0\x97\xD0\x94\xD0\xA3\xD0\xA5\xD0\x90";
static const char RU_BOOT3[] = "\xD0\x94\xD0\x9B\xD0\xAF\x20\xD0\x9E\xD0\x9F\xD0\x95\xD0\xA0\xD0\x90\xD0\xA6\xD0\x98\xD0\x9E\xD0\x9D\xD0\x9D\xD0\x9E\xD0\x99";
static const char RU_BOOT4[] = "\xD0\x9A\xD0\x9E\xD0\x9C\xD0\x9D\xD0\x90\xD0\xA2\xD0\xAB";
static const char RU_NO_DATA[] = "\xD0\x9D\xD0\x95\xD0\xA2\x20\xD0\x94\xD0\x90\xD0\x9D\xD0\x9D\xD0\xAB\xD0\xA5\x20\xD0\x9E\xD0\xA2\x20\xD0\xA1\xD0\x95\xD0\x9D\xD0\xA1\xD0\x9E\xD0\xA0\xD0\x90";
static const char RU_CHECK_BLE[] = "\xD0\x9F\xD0\xA0\xD0\x9E\xD0\x92\xD0\x95\xD0\xA0\xD0\xAC\xD0\xA2\xD0\x95\x20\x42\x4C\x45";
static const char RU_TEMP[] = "\xD0\xA2\xD0\x95\xD0\x9C\xD0\x9F\xD0\x95\xD0\xA0\xD0\x90\xD0\xA2\xD0\xA3\xD0\xA0\xD0\x90";
static const char RU_HUM[] = "\xD0\x92\xD0\x9B\xD0\x90\xD0\x96\xD0\x9D\xD0\x9E\xD0\xA1\xD0\xA2\xD0\xAC";
static const char RU_PARTICLES[] = "\xD0\xA7\xD0\x90\xD0\xA1\xD0\xA2\xD0\x98\xD0\xA6\xD0\xAB";
static const char RU_PRESSURE[] = "\xD0\x94\xD0\x90\xD0\x92\xD0\x9B\xD0\x95\xD0\x9D\xD0\x98\xD0\x95";
static const char RU_NOISE[] = "\xD0\xA8\xD0\xA3\xD0\x9C";
static const char RU_ABOVE_NORM[] = "\xD0\x92\xD0\xAB\xD0\xA8\xD0\x95\x20\xD0\x9D\xD0\x9E\xD0\xA0\xD0\x9C\xD0\xAB";
static const char RU_OUT_NORM[] = "\xD0\x92\xD0\x9D\xD0\x95\x20\xD0\x9D\xD0\x9E\xD0\xA0\xD0\x9C\xD0\xAB";
static const char RU_CAMERA[] = "\xD0\x9D\xD0\x90\xD0\x92\xD0\x95\xD0\x94\xD0\x98\xD0\xA2\xD0\x95\x20\xD0\x9A\xD0\x90\xD0\x9C\xD0\x95\xD0\xA0\xD0\xA3";
static const char RU_WEB[] = "\xD0\x92\xD0\x95\xD0\x91\x20\xD0\x98\xD0\x9D\xD0\xA2\xD0\x95\xD0\xA0\xD0\xA4\xD0\x95\xD0\x99\xD0\xA1";
static const char RU_QR_WIFI[] = "\xD0\x9F\xD0\x9E\xD0\x94\xD0\x9A\xD0\x9B\xD0\xAE\xD0\xA7\xD0\x95\xD0\x9D\xD0\x98\xD0\x95\x20\x57\x49\x2D\x46\x49";
static const char RU_QR_WEB[] = "\xD0\x92\xD0\x95\xD0\x91\x20\xD0\x98\xD0\x9D\xD0\xA2\xD0\x95\xD0\xA0\xD0\xA4\xD0\x95\xD0\x99\xD0\xA1";
static const char RU_GRAPH_CO2[] = "\xD0\x93\xD0\xA0\xD0\x90\xD0\xA4\xD0\x98\xD0\x9A\x20\x43\x4F\x32";
static const char RU_GRAPH_CLIMATE[] = "\xD0\x93\xD0\xA0\xD0\x90\xD0\xA4\xD0\x98\xD0\x9A\x20\xD0\xA2\xD0\x95\xD0\x9C\xD0\x9F\x2F\xD0\x92\xD0\x9B\xD0\x90\xD0\x96";
static const char RU_GRAPH_PM[] = "\xD0\x93\xD0\xA0\xD0\x90\xD0\xA4\xD0\x98\xD0\x9A\x20\xD0\xA7\xD0\x90\xD0\xA1\xD0\xA2\xD0\x98\xD0\xA6";
static const char RU_GRAPH_ENV[] = "\xD0\x93\xD0\xA0\xD0\x90\xD0\xA4\xD0\x98\xD0\x9A\x20\xD0\xA8\xD0\xA3\xD0\x9C\x2F\xD0\x94\xD0\x90\xD0\x92\xD0\x9B";
static const char RU_SCAN_WIFI[] = "\xD0\x9E\xD0\xA2\xD0\xA1\xD0\x9A\xD0\x90\xD0\x9D\xD0\x98\xD0\xA0\xD0\xA3\xD0\x99\xD0\xA2\xD0\x95\x20\x57\x49\x2D\x46\x49";
static const char RU_SCAN_WEB[] = "\xD0\x9E\xD0\xA2\xD0\x9A\xD0\xA0\xD0\x9E\xD0\x99\xD0\xA2\xD0\x95\x20\xD0\xA1\xD0\x90\xD0\x99\xD0\xA2";

static const uint32_t QR_ROWS[25] PROGMEM = {
    0x1FD437F, 0x1058A41, 0x175225D, 0x174985D, 0x1759F5D,
    0x1057641, 0x1FD557F, 0x0012300, 0x04710EE, 0x1B8B861,
    0x0FC7577, 0x17BDDF2, 0x166676B, 0x0EAE4E9, 0x14D09B7,
    0x0C0E2EA, 0x12F93F8, 0x000791F, 0x1FC7753, 0x1055F1B,
    0x17465F1, 0x174A794, 0x1748B99, 0x105E19A, 0x1FD91E3};

static const uint32_t QR_WIFI_ROWS[29] PROGMEM = {
    0x1FD4307F, 0x10587F41, 0x1752455D, 0x17493C5D, 0x17593C5D,
    0x10576641, 0x1FD5557F, 0x0012FD00, 0x0471C3EE, 0x141B4F6E,
    0x0ED74C2F, 0x0A0D89EB, 0x04D6C3FB, 0x1A36438E, 0x1D6CD4A3,
    0x14A2CF30, 0x1965C3EC, 0x0B1B43A2, 0x107FC8F7, 0x0D01E929,
    0x16FA43FB, 0x000A091C, 0x1FCC9953, 0x105E0D10, 0x17412DFC,
    0x17438423, 0x17475CF9, 0x1055EEA2, 0x1FD6431F};

bool lastTouchLevel = false;
uint32_t touchStartedAt = 0;
uint32_t lastUptimeSecond = UINT32_MAX;

const uint8_t *cyrGlyph(uint16_t code) {
  static const uint8_t A[7] = {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
  static const uint8_t BE[7] = {0x1F, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x1E};
  static const uint8_t VE[7] = {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
  static const uint8_t GE[7] = {0x1F, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10};
  static const uint8_t DE[7] = {0x0F, 0x09, 0x09, 0x09, 0x09, 0x1F, 0x11};
  static const uint8_t IE[7] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
  static const uint8_t ZHE[7] = {0x15, 0x15, 0x0E, 0x04, 0x0E, 0x15, 0x15};
  static const uint8_t ZE[7] = {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E};
  static const uint8_t I[7] = {0x11, 0x13, 0x15, 0x19, 0x11, 0x11, 0x11};
  static const uint8_t J[7] = {0x0A, 0x04, 0x11, 0x13, 0x15, 0x19, 0x11};
  static const uint8_t KA[7] = {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
  static const uint8_t EL[7] = {0x07, 0x09, 0x09, 0x09, 0x09, 0x19, 0x11};
  static const uint8_t EM[7] = {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
  static const uint8_t EN[7] = {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
  static const uint8_t O[7] = {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
  static const uint8_t PE[7] = {0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11};
  static const uint8_t ER[7] = {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
  static const uint8_t ES[7] = {0x0F, 0x10, 0x10, 0x10, 0x10, 0x10, 0x0F};
  static const uint8_t TE[7] = {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
  static const uint8_t U[7] = {0x11, 0x11, 0x11, 0x0F, 0x01, 0x11, 0x0E};
  static const uint8_t EF[7] = {0x04, 0x0E, 0x15, 0x15, 0x0E, 0x04, 0x04};
  static const uint8_t HA[7] = {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
  static const uint8_t TSE[7] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x1F, 0x01};
  static const uint8_t CHE[7] = {0x11, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x01};
  static const uint8_t SHA[7] = {0x15, 0x15, 0x15, 0x15, 0x15, 0x15, 0x1F};
  static const uint8_t SHCHA[7] = {0x15, 0x15, 0x15, 0x15, 0x15, 0x1F, 0x01};
  static const uint8_t HARD[7] = {0x18, 0x08, 0x08, 0x0E, 0x09, 0x09, 0x0E};
  static const uint8_t YERU[7] = {0x11, 0x11, 0x11, 0x1D, 0x13, 0x13, 0x1D};
  static const uint8_t SOFT[7] = {0x10, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x1E};
  static const uint8_t E[7] = {0x1E, 0x01, 0x01, 0x0F, 0x01, 0x01, 0x1E};
  static const uint8_t YU[7] = {0x11, 0x15, 0x15, 0x1D, 0x15, 0x15, 0x11};
  static const uint8_t YA[7] = {0x0F, 0x11, 0x11, 0x0F, 0x05, 0x09, 0x11};
  static const uint8_t YO[7] = {0x0A, 0x00, 0x1F, 0x10, 0x1E, 0x10, 0x1F};

  if (code >= 0x0430 && code <= 0x044F) {
    code -= 0x20;
  } else if (code == 0x0451) {
    code = 0x0401;
  }

  switch (code) {
    case 0x0410: return A;
    case 0x0411: return BE;
    case 0x0412: return VE;
    case 0x0413: return GE;
    case 0x0414: return DE;
    case 0x0415: return IE;
    case 0x0401: return YO;
    case 0x0416: return ZHE;
    case 0x0417: return ZE;
    case 0x0418: return I;
    case 0x0419: return J;
    case 0x041A: return KA;
    case 0x041B: return EL;
    case 0x041C: return EM;
    case 0x041D: return EN;
    case 0x041E: return O;
    case 0x041F: return PE;
    case 0x0420: return ER;
    case 0x0421: return ES;
    case 0x0422: return TE;
    case 0x0423: return U;
    case 0x0424: return EF;
    case 0x0425: return HA;
    case 0x0426: return TSE;
    case 0x0427: return CHE;
    case 0x0428: return SHA;
    case 0x0429: return SHCHA;
    case 0x042A: return HARD;
    case 0x042B: return YERU;
    case 0x042C: return SOFT;
    case 0x042D: return E;
    case 0x042E: return YU;
    case 0x042F: return YA;
    default: return nullptr;
  }
}

uint16_t readUtf8Codepoint(const char *text, uint16_t &index) {
  const uint8_t first = static_cast<uint8_t>(text[index++]);
  if (first < 0x80) {
    return first;
  }

  const uint8_t second = static_cast<uint8_t>(text[index++]);
  if ((first & 0xE0) == 0xC0) {
    return ((first & 0x1F) << 6) | (second & 0x3F);
  }

  return '?';
}

void drawCyrGlyph(int16_t x, int16_t y, const uint8_t *rows, uint16_t color, uint8_t scale) {
  for (uint8_t row = 0; row < 7; row++) {
    for (uint8_t col = 0; col < 5; col++) {
      if (rows[row] & (1 << (4 - col))) {
        tft.fillRect(x + col * scale, y + row * scale, scale, scale, color);
      }
    }
  }
}

void drawUtf8Text(int16_t x, int16_t y, const char *text, uint16_t color, uint8_t scale,
                  int16_t maxWidth = 0) {
  const int16_t startX = x;
  uint16_t i = 0;
  while (text[i] != '\0') {
    uint16_t code = readUtf8Codepoint(text, i);

    if (code == '\n') {
      x = startX;
      y += 9 * scale;
      continue;
    }

    const int16_t advance = 6 * scale;
    if (maxWidth > 0 && x + advance > startX + maxWidth) {
      x = startX;
      y += 9 * scale;
    }

    if (code < 0x80) {
      tft.drawChar(x, y, static_cast<char>(code), color, ST77XX_BLACK, scale);
    } else {
      const uint8_t *glyph = cyrGlyph(code);
      if (glyph != nullptr) {
        drawCyrGlyph(x, y, glyph, color, scale);
      } else {
        tft.drawChar(x, y, '?', color, ST77XX_BLACK, scale);
      }
    }

    x += advance;
  }
}

int16_t utf8TextWidth(const char *text, uint8_t scale) {
  int16_t width = 0;
  uint16_t i = 0;
  while (text[i] != '\0') {
    readUtf8Codepoint(text, i);
    width += 6 * scale;
  }
  return width;
}

void drawCenteredUtf8Text(int16_t y, const char *text, uint16_t color, uint8_t scale) {
  const int16_t x = (tft.width() - utf8TextWidth(text, scale)) / 2;
  drawUtf8Text(x < 0 ? 0 : x, y, text, color, scale);
}

void drawKstuLogoBitmap(int16_t x, int16_t y, uint16_t color) {
  for (uint8_t row = 0; row < KSTU_LOGO_HEIGHT; row++) {
    for (uint8_t col = 0; col < KSTU_LOGO_WIDTH; col++) {
      const uint16_t index = row * KSTU_LOGO_BYTES_PER_ROW + col / 8;
      const uint8_t mask = pgm_read_byte(&KSTU_LOGO_BITMAP[index]);
      if (mask & (0x80 >> (col % 8))) {
        tft.drawPixel(x + col, y + row, color);
      }
    }
  }
}

enum class NormState : uint8_t {
  NoData,
  Normal,
  Above,
  Out,
};

NormState normRange(float value, float minValue, float maxValue) {
  if (value < -0.5f) {
    return NormState::NoData;
  }
  if (value > maxValue) {
    return NormState::Above;
  }
  if (value < minValue) {
    return NormState::Out;
  }
  return NormState::Normal;
}

NormState normMax(int value, int maxValue) {
  if (value < 0) {
    return NormState::NoData;
  }
  return value > maxValue ? NormState::Above : NormState::Normal;
}

NormState co2Norm() {
  return normMax(state.packet.co2, OR_CO2_MAX_PPM);
}

NormState pm25Norm() {
  return normMax(state.packet.pm25, OR_PM25_MAX_UG);
}

NormState tempNorm() {
  return normRange(state.packet.temp, OR_TEMP_MIN_C, OR_TEMP_MAX_C);
}

NormState humNorm() {
  return normRange(state.packet.hum, OR_HUM_MIN, OR_HUM_MAX);
}

uint16_t normColor(NormState norm) {
  switch (norm) {
    case NormState::Normal: return ST77XX_GREEN;
    case NormState::Above: return ST77XX_RED;
    case NormState::Out: return ST77XX_ORANGE;
    case NormState::NoData: return COLOR_DARK_GREY;
  }
  return COLOR_DARK_GREY;
}

const char *normText(NormState norm) {
  switch (norm) {
    case NormState::Normal: return RU_NORMAL;
    case NormState::Above: return RU_ABOVE_NORM;
    case NormState::Out: return RU_OUT_NORM;
    case NormState::NoData: return "--";
  }
  return "--";
}

AirStatus effectiveStatus() {
  if (state.lastPacketMs == 0 || millis() - state.lastPacketMs > AirConfig::MAX_DATA_AGE_MS) {
    return AirStatus::NoConnection;
  }
  return state.packet.status;
}

uint32_t packetAgeMs() {
  if (state.lastPacketMs == 0) {
    return UINT32_MAX;
  }
  return millis() - state.lastPacketMs;
}

void uptimeText(char *buffer, size_t size) {
  const uint32_t totalSeconds = millis() / 1000;
  const uint8_t hours = (totalSeconds / 3600) % 100;
  const uint8_t minutes = (totalSeconds / 60) % 60;
  const uint8_t seconds = totalSeconds % 60;
  snprintf(buffer, size, "%02u.%02u.%02u", hours, minutes, seconds);
}

void drawUptime() {
  if (qrZoomMode) {
    return;
  }

  char text[9];
  uptimeText(text, sizeof(text));
  tft.fillRect(tft.width() - 64, 4, 60, 12, ST77XX_BLUE);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLUE);
  tft.setTextSize(1);
  tft.setCursor(tft.width() - 58, 6);
  tft.print(text);
}

void drawBootScreen() {
  const uint32_t start = millis();
  const uint32_t durationMs = 5000;
  int16_t lastThinProgress = -1;
  uint8_t lastDots = 255;

  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, tft.width(), tft.height(), 0x0841);

  drawKstuLogoBitmap((tft.width() - KSTU_LOGO_WIDTH) / 2, 6, ST77XX_BLUE);
  drawCenteredUtf8Text(105, RU_BOOT1, ST77XX_CYAN, 1);
  drawCenteredUtf8Text(126, RU_BOOT2, ST77XX_WHITE, 2);
  drawCenteredUtf8Text(154, RU_BOOT3, ST77XX_WHITE, 1);
  drawCenteredUtf8Text(171, RU_BOOT4, ST77XX_WHITE, 2);
  drawCenteredUtf8Text(205, RU_LOADING, ST77XX_CYAN, 1);

  tft.fillRect(34, 226, 252, 2, COLOR_DARK_GREY);

  while (millis() - start < durationMs) {
    const uint32_t elapsed = millis() - start;
    const int16_t thinProgress = map(elapsed, 0, durationMs, 0, 252);
    if (thinProgress > lastThinProgress) {
      const int16_t prevProgress = lastThinProgress < 0 ? 0 : lastThinProgress;
      tft.fillRect(34 + prevProgress, 226, thinProgress - prevProgress, 2, ST77XX_CYAN);
      lastThinProgress = thinProgress;
    }

    const uint8_t dots = (elapsed / 500) % 4;
    if (dots != lastDots) {
      tft.fillRect(188, 205, 34, 8, 0x0841);
      tft.setTextColor(ST77XX_CYAN, 0x0841);
      tft.setTextSize(1);
      tft.setCursor(188, 205);
      for (uint8_t i = 0; i < dots; i++) {
        tft.print('.');
      }
      lastDots = dots;
    }

    delay(40);
  }
}

void drawHeader(const char *name) {
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, tft.width(), 34, ST77XX_BLUE);
  const uint8_t scale = utf8TextWidth(name, 2) > 210 ? 1 : 2;
  drawCenteredUtf8Text(scale == 2 ? 8 : 12, name, ST77XX_WHITE, scale);
  drawUptime();
}

void drawMiniIndicator(int16_t x, int16_t y, const char *label, bool ok) {
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(x, y);
  tft.print(label);
  if (ok) {
    tft.fillCircle(x + 25, y + 3, 3, ST77XX_GREEN);
  } else {
    tft.drawLine(x + 22, y, x + 28, y + 6, ST77XX_RED);
    tft.drawLine(x + 28, y, x + 22, y + 6, ST77XX_RED);
  }
}

void drawStatusBar() {
  tft.fillRect(0, 206, tft.width(), 34, ST77XX_BLACK);
  tft.drawFastHLine(0, 204, tft.width(), COLOR_DARK_GREY);
  drawMiniIndicator(6, 212, "BLE", state.bleConnected);
  drawMiniIndicator(56, 212, "WiFi", WiFi.softAPgetStationNum() > 0);
  drawMiniIndicator(112, 212, "CO2", state.packet.sensors.co2);
  drawMiniIndicator(160, 212, "PM", state.packet.sensors.pm);
  drawMiniIndicator(202, 212, "T/H", state.packet.sensors.climate);
  drawMiniIndicator(250, 212, "MIC", state.packet.sensors.mic);

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(282, 228);
  tft.print('#');
  tft.print(state.packets);
}

void drawMetric(int16_t x, int16_t y, const char *label, const char *value, uint16_t color) {
  drawUtf8Text(x, y, label, COLOR_DARK_GREY, 1);
  tft.setTextColor(color, ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setCursor(x, y + 13);
  tft.print(value);
}

void clearMetricBlock(int16_t x, int16_t y, int16_t w = 138, int16_t h = 48) {
  tft.fillRect(x, y, w, h, ST77XX_BLACK);
}

void drawThermoIcon(int16_t x, int16_t y, uint16_t color) {
  tft.drawRoundRect(x + 7, y, 8, 24, 4, color);
  tft.fillCircle(x + 11, y + 26, 8, color);
  tft.drawFastVLine(x + 11, y + 6, 18, color);
}

void drawDropIcon(int16_t x, int16_t y, uint16_t color) {
  tft.fillCircle(x + 12, y + 20, 10, color);
  tft.fillTriangle(x + 3, y + 18, x + 21, y + 18, x + 12, y, color);
}

void drawCo2Icon(int16_t x, int16_t y, uint16_t color) {
  tft.drawCircle(x + 16, y + 16, 15, color);
  tft.setTextColor(color, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(x + 7, y + 13);
  tft.print("CO2");
}

void drawParticleIcon(int16_t x, int16_t y, uint16_t color) {
  tft.fillCircle(x + 7, y + 11, 4, color);
  tft.fillCircle(x + 19, y + 8, 6, color);
  tft.fillCircle(x + 15, y + 23, 5, color);
  tft.drawCircle(x + 25, y + 22, 4, color);
}

void drawPanel(int16_t x, int16_t y, int16_t w, int16_t h) {
  tft.drawRect(x, y, w, h, COLOR_DARK_GREY);
}

void formatFloat(char *buffer, size_t size, float value, const char *unit, uint8_t decimals = 1) {
  if (value < -0.5f) {
    snprintf(buffer, size, "-- %s", unit);
    return;
  }
  char number[16];
  dtostrf(value, 0, decimals, number);
  snprintf(buffer, size, "%s %s", number, unit);
}

void formatInt(char *buffer, size_t size, int value, const char *unit) {
  if (value < 0) {
    snprintf(buffer, size, "-- %s", unit);
    return;
  }
  snprintf(buffer, size, "%d %s", value, unit);
}

void addHistoryPoint(const AirPacket &packet) {
  HistoryPoint &point = history[historyIndex];
  point.temp10 = packet.temp < -0.5f ? -1 : static_cast<int16_t>(packet.temp * 10.0f);
  point.hum10 = packet.hum < -0.5f ? -1 : static_cast<int16_t>(packet.hum * 10.0f);
  point.pressure10 = packet.pressure < -0.5f ? -1 : static_cast<int16_t>(packet.pressure * 10.0f);
  point.co2 = packet.co2;
  point.pm1 = packet.pm1;
  point.pm25 = packet.pm25;
  point.pm10 = packet.pm10;
  point.noise = packet.noise;
  historyIndex = (historyIndex + 1) % HISTORY_SIZE;
  if (historyCount < HISTORY_SIZE) {
    historyCount++;
  }
}

int16_t historyValue(const HistoryPoint &point, uint8_t series) {
  switch (series) {
    case 0: return point.co2;
    case 1: return point.temp10;
    case 2: return point.hum10;
    case 3: return point.pm1;
    case 4: return point.pm25;
    case 5: return point.pm10;
    case 6: return point.pressure10;
    case 7: return point.noise;
  }
  return -1;
}


void drawMainFrame() {
  drawPanel(12, 42, 296, 76);
  drawPanel(12, 126, 92, 72);
  drawPanel(114, 126, 92, 72);
  drawPanel(216, 126, 92, 72);

  drawCo2Icon(28, 64, ST77XX_CYAN);
  drawThermoIcon(22, 144, ST77XX_ORANGE);
  drawDropIcon(124, 146, ST77XX_CYAN);
  drawParticleIcon(226, 146, ST77XX_YELLOW);

  tft.setTextColor(COLOR_DARK_GREY, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(76, 52);
  tft.print("CO2");
  drawUtf8Text(42, 132, RU_TEMP, COLOR_DARK_GREY, 1, 58);
  drawUtf8Text(144, 132, RU_HUM, COLOR_DARK_GREY, 1, 58);
  tft.setCursor(246, 132);
  tft.print("PM2.5");
}

void drawNormLabel(int16_t x, int16_t y, int16_t w, NormState norm) {
  tft.fillRect(x, y, w, 10, ST77XX_BLACK);
  const char *text = normText(norm);
  const uint16_t color = normColor(norm);
  const int16_t offset = (w - utf8TextWidth(text, 1)) / 2;
  const int16_t textX = x + (offset > 0 ? offset : 0);
  drawUtf8Text(textX, y, text, color, 1);
}

void drawMainValues() {
  char temp[18];
  char hum[18];
  char co2[18];
  char pm25[18];
  formatFloat(temp, sizeof(temp), state.packet.temp, "C");
  formatFloat(hum, sizeof(hum), state.packet.hum, "%");
  formatInt(co2, sizeof(co2), state.packet.co2, "ppm");
  formatInt(pm25, sizeof(pm25), state.packet.pm25, "ug");

  tft.fillRect(76, 70, 220, 34, ST77XX_BLACK);
  tft.setTextColor(normColor(co2Norm()), ST77XX_BLACK);
  tft.setTextSize(3);
  tft.setCursor(76, 74);
  tft.print(co2);
  drawNormLabel(76, 103, 220, co2Norm());

  tft.setTextSize(2);
  tft.fillRect(30, 160, 72, 24, ST77XX_BLACK);
  tft.setTextColor(normColor(tempNorm()), ST77XX_BLACK);
  tft.setCursor(30, 162);
  tft.print(temp);
  drawNormLabel(20, 186, 78, tempNorm());

  tft.fillRect(132, 160, 72, 24, ST77XX_BLACK);
  tft.setTextColor(normColor(humNorm()), ST77XX_BLACK);
  tft.setCursor(132, 162);
  tft.print(hum);
  drawNormLabel(122, 186, 78, humNorm());

  tft.fillRect(234, 160, 72, 24, ST77XX_BLACK);
  tft.setTextColor(normColor(pm25Norm()), ST77XX_BLACK);
  tft.setCursor(234, 162);
  tft.print(pm25);
  drawNormLabel(222, 186, 82, pm25Norm());
}

void drawMainScreen() {
  drawHeader(RU_TITLE);

  if (effectiveStatus() == AirStatus::NoConnection) {
    drawCenteredUtf8Text(78, RU_NO_DATA, ST77XX_CYAN, 2);
    drawCenteredUtf8Text(120, RU_CHECK_BLE, ST77XX_WHITE, 2);
    drawStatusBar();
    return;
  }

  drawMainFrame();
  drawMainValues();
  drawStatusBar();
}

void drawParticlesScreen() {
  drawHeader(RU_PARTICLES);

  char pm1[18];
  char pm25[18];
  char pm10[18];
  char pressure[18];
  char noise[18];
  formatInt(pm1, sizeof(pm1), state.packet.pm1, "ug");
  formatInt(pm25, sizeof(pm25), state.packet.pm25, "ug");
  formatInt(pm10, sizeof(pm10), state.packet.pm10, "ug");
  formatFloat(pressure, sizeof(pressure), state.packet.pressure, "mm", 1);
  formatInt(noise, sizeof(noise), state.packet.noise, "dB");

  drawMetric(12, 50, "PM1", pm1, ST77XX_WHITE);
  drawMetric(116, 50, "PM2.5", pm25, ST77XX_WHITE);
  drawMetric(220, 50, "PM10", pm10, ST77XX_WHITE);
  drawMetric(12, 124, RU_PRESSURE, pressure, ST77XX_CYAN);
  drawMetric(170, 124, RU_NOISE, noise, ST77XX_YELLOW);
  drawStatusBar();
}

void drawGraphGrid(const char *axisLabel) {
  tft.drawRect(22, 48, 276, 142, COLOR_DARK_GREY);
  for (uint8_t i = 1; i < 4; i++) {
    const int16_t y = 48 + i * 35;
    tft.drawFastHLine(23, y, 274, 0x2104);
  }
  for (uint8_t i = 1; i < 6; i++) {
    const int16_t x = 22 + i * 46;
    tft.drawFastVLine(x, 49, 140, 0x2104);
  }
  tft.setTextColor(COLOR_DARK_GREY, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(22, 193);
  tft.print("60s");
  tft.setCursor(276, 193);
  tft.print("now");
  tft.setCursor(22, 38);
  tft.print(axisLabel);
}

void plotHistory(uint8_t series, int16_t minValue, int16_t maxValue, uint16_t color) {
  if (historyCount < 2 || maxValue <= minValue) {
    return;
  }

  int16_t lastX = -1;
  int16_t lastY = -1;
  const uint8_t start = (historyIndex + HISTORY_SIZE - historyCount) % HISTORY_SIZE;
  for (uint8_t i = 0; i < historyCount; i++) {
    const uint8_t idx = (start + i) % HISTORY_SIZE;
    const int16_t value = historyValue(history[idx], series);
    if (value < 0) {
      lastX = -1;
      lastY = -1;
      continue;
    }

    const int16_t clamped = constrain(value, minValue, maxValue);
    const int16_t x = 24 + map(i, 0, HISTORY_SIZE - 1, 0, 272);
    const int16_t y = 188 - map(clamped, minValue, maxValue, 0, 136);
    if (lastX >= 0) {
      tft.drawLine(lastX, lastY, x, y, color);
    }
    tft.fillCircle(x, y, 2, color);
    lastX = x;
    lastY = y;
  }
}

void drawLegend(int16_t x, int16_t y, const char *label, uint16_t color) {
  tft.fillRect(x, y + 3, 12, 3, color);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(x + 16, y);
  tft.print(label);
}

void drawGraphCo2Screen() {
  drawHeader(RU_GRAPH_CO2);
  drawGraphGrid("X:60s->now  Y:400-2000 ppm");
  plotHistory(0, 400, 2000, ST77XX_CYAN);
  drawLegend(24, 196, "CO2 ppm", ST77XX_CYAN);
  drawStatusBar();
}

void drawGraphClimateScreen() {
  drawHeader(RU_GRAPH_CLIMATE);
  drawGraphGrid("X:60s->now  Y:T 0-40C H 0-100%");
  plotHistory(1, 0, 400, ST77XX_ORANGE);
  plotHistory(2, 0, 1000, ST77XX_CYAN);
  drawLegend(24, 196, "T C", ST77XX_ORANGE);
  drawLegend(92, 196, "H %", ST77XX_CYAN);
  drawStatusBar();
}

void drawGraphPmScreen() {
  drawHeader(RU_GRAPH_PM);
  drawGraphGrid("X:60s->now  Y:0-100 ug/m3");
  plotHistory(3, 0, 100, ST77XX_GREEN);
  plotHistory(4, 0, 100, ST77XX_YELLOW);
  plotHistory(5, 0, 100, ST77XX_RED);
  drawLegend(24, 196, "PM1", ST77XX_GREEN);
  drawLegend(82, 196, "PM2.5", ST77XX_YELLOW);
  drawLegend(156, 196, "PM10", ST77XX_RED);
  drawStatusBar();
}

void drawGraphEnvScreen() {
  drawHeader(RU_GRAPH_ENV);
  drawGraphGrid("X:60s->now  Y:680-780mm 20-100dB");
  plotHistory(6, 6800, 7800, ST77XX_CYAN);
  plotHistory(7, 20, 100, ST77XX_YELLOW);
  drawLegend(24, 196, "mm", ST77XX_CYAN);
  drawLegend(82, 196, "dB", ST77XX_YELLOW);
  drawStatusBar();
}

void drawQrMatrixAt(const uint32_t *rows, uint8_t size, uint8_t scale, int16_t x0, int16_t y0) {
  for (uint8_t r = 0; r < size; r++) {
    const uint32_t row = pgm_read_dword(&rows[r]);
    for (uint8_t c = 0; c < size; c++) {
      if (row & (1UL << (size - 1 - c))) {
        tft.fillRect(x0 + c * scale, y0 + r * scale, scale, scale, ST77XX_BLACK);
      }
    }
  }
}

void drawQrMatrix(const uint32_t *rows, uint8_t size, uint8_t scale, int16_t y0) {
  const int16_t qrSize = size * scale;
  const int16_t x0 = (tft.width() - qrSize) / 2;
  tft.fillRect(x0 - 10, y0 - 10, qrSize + 20, qrSize + 20, ST77XX_WHITE);
  drawQrMatrixAt(rows, size, scale, x0, y0);
}

void drawQrZoomScreen() {
  const bool wifiQr = state.screen == 6;
  const uint8_t size = wifiQr ? 29 : 25;
  const uint8_t scale = wifiQr ? 7 : 8;
  const int16_t qrSize = size * scale;
  const int16_t x0 = (tft.width() - qrSize) / 2;
  const int16_t y0 = (tft.height() - qrSize) / 2;
  tft.fillScreen(ST77XX_WHITE);
  drawQrMatrixAt(wifiQr ? QR_WIFI_ROWS : QR_ROWS, size, scale, x0, y0);
}

void drawQrWifiScreen() {
  drawHeader(RU_QR_WIFI);
  drawCenteredUtf8Text(42, RU_SCAN_WIFI, ST77XX_CYAN, 1);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(82, 56);
  tft.print(AirConfig::AP_SSID);
  drawQrMatrix(QR_WIFI_ROWS, 29, 4, 76);
  drawStatusBar();
}

void drawQrWebScreen() {
  drawHeader(RU_QR_WEB);
  drawCenteredUtf8Text(42, RU_SCAN_WEB, ST77XX_CYAN, 1);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(110, 56);
  tft.print("http://192.168.4.1");
  drawQrMatrix(QR_ROWS, 25, 5, 76);
  drawStatusBar();
}

void redraw() {
  if (state.screen < 6 || state.screen > 7) {
    qrZoomMode = false;
    qrCarouselScreen = 255;
  }

  if (state.screen == 0) {
    drawMainScreen();
  } else if (state.screen == 1) {
    drawParticlesScreen();
  } else if (state.screen == 2) {
    drawGraphCo2Screen();
  } else if (state.screen == 3) {
    drawGraphClimateScreen();
  } else if (state.screen == 4) {
    drawGraphPmScreen();
  } else if (state.screen == 5) {
    drawGraphEnvScreen();
  } else if (state.screen == 6) {
    qrZoomMode = false;
    qrCarouselScreen = state.screen;
    qrCarouselMs = millis();
    drawQrWifiScreen();
  } else if (state.screen == 7) {
    qrZoomMode = false;
    qrCarouselScreen = state.screen;
    qrCarouselMs = millis();
    drawQrWebScreen();
  } else {
    state.screen = 0;
    drawMainScreen();
  }
  state.shownStatus = effectiveStatus();
}

void updateVisibleData() {
  if (state.screen >= 2 && state.screen <= 5) {
    redraw();
    return;
  }

  if (state.screen == 6 || state.screen == 7) {
    if (!qrZoomMode) {
      drawStatusBar();
    }
    return;
  }

  if (state.screen == 0) {
    if (effectiveStatus() == AirStatus::NoConnection) {
      redraw();
      return;
    }

    drawMainValues();
    drawStatusBar();
  } else if (state.screen == 1) {
    char pm1[18];
    char pm25[18];
    char pm10[18];
    char pressure[18];
    char noise[18];
    formatInt(pm1, sizeof(pm1), state.packet.pm1, "ug");
    formatInt(pm25, sizeof(pm25), state.packet.pm25, "ug");
    formatInt(pm10, sizeof(pm10), state.packet.pm10, "ug");
    formatFloat(pressure, sizeof(pressure), state.packet.pressure, "mm", 1);
    formatInt(noise, sizeof(noise), state.packet.noise, "dB");

    clearMetricBlock(12, 50, 94);
    clearMetricBlock(116, 50, 94);
    clearMetricBlock(220, 50, 94);
    clearMetricBlock(12, 124);
    clearMetricBlock(170, 124);

    drawMetric(12, 50, "PM1", pm1, ST77XX_WHITE);
    drawMetric(116, 50, "PM2.5", pm25, ST77XX_WHITE);
    drawMetric(220, 50, "PM10", pm10, ST77XX_WHITE);
    drawMetric(12, 124, RU_PRESSURE, pressure, ST77XX_CYAN);
    drawMetric(170, 124, RU_NOISE, noise, ST77XX_YELLOW);
    drawStatusBar();
  }

  state.shownStatus = effectiveStatus();
}

String buildStateJson() {
  JsonDocument doc;
  doc["display"] = AirConfig::DISPLAY_BLE_NAME;
  doc["project"] = AirConfig::PROJECT_NAME;
  doc["uptime"] = millis() / 1000;
  doc["ble_connected"] = state.bleConnected;
  doc["packets"] = state.packets;
  doc["last_packet_age_ms"] = packetAgeMs() == UINT32_MAX ? -1 : static_cast<int32_t>(packetAgeMs());
  doc["status"] = statusToString(effectiveStatus());
  doc["raw"] = state.lastJson;

  JsonObject data = doc["data"].to<JsonObject>();
  data["device"] = state.packet.device;
  data["uptime"] = state.packet.uptime;
  data["temp"] = state.packet.temp;
  data["hum"] = state.packet.hum;
  data["pressure"] = state.packet.pressure;
  data["co2"] = state.packet.co2;
  data["pm1"] = state.packet.pm1;
  data["pm25"] = state.packet.pm25;
  data["pm10"] = state.packet.pm10;
  data["noise"] = state.packet.noise;
  data["co2_warming"] = state.packet.co2Warming;

  JsonObject sensors = data["sensors"].to<JsonObject>();
  sensors["climate"] = state.packet.sensors.climate;
  sensors["co2"] = state.packet.sensors.co2;
  sensors["pm"] = state.packet.sensors.pm;
  sensors["mic"] = state.packet.sensors.mic;

  String out;
  serializeJson(doc, out);
  return out;
}

void setupWeb() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AirConfig::AP_SSID, AirConfig::AP_PASSWORD);
  MDNS.begin(AirConfig::MDNS_HOST);

  webServer.on("/", HTTP_GET, []() {
    webServer.send_P(200, "text/html; charset=utf-8", WEB_UI_HTML);
  });

  webServer.on("/api/state", HTTP_GET, []() {
    webServer.send(200, "application/json", buildStateJson());
  });

  webServer.on("/api/status", HTTP_GET, []() {
    JsonDocument doc;
    doc["status"] = statusToString(effectiveStatus());
    doc["ble_connected"] = state.bleConnected;
    doc["last_packet_age_ms"] = packetAgeMs() == UINT32_MAX ? -1 : static_cast<int32_t>(packetAgeMs());
    String out;
    serializeJson(doc, out);
    webServer.send(200, "application/json", out);
  });

  webServer.onNotFound([]() {
    webServer.send(404, "application/json", "{\"error\":\"not_found\"}");
  });

  webServer.begin();
}

void parseJsonPayload(const String &payload) {
  const AirStatus previousStatus = effectiveStatus();
  AirPacket nextPacket;
  if (!deserializeAirPacket(payload, nextPacket)) {
    state.packet.status = AirStatus::SensorError;
    state.lastJson = payload;
    updateVisibleData();
    return;
  }

  state.packet = nextPacket;
  state.lastJson = payload;
  state.lastPacketMs = millis();
  state.packets++;
  addHistoryPoint(state.packet);

  if (previousStatus == AirStatus::NoConnection || effectiveStatus() == AirStatus::NoConnection) {
    redraw();
  } else {
    updateVisibleData();
  }
}

void notifyCB(NimBLERemoteCharacteristic *remoteCharacteristic, uint8_t *data, size_t length, bool isNotify) {
  (void)remoteCharacteristic;
  (void)isNotify;
  String payload;
  payload.reserve(length + 1);
  for (size_t i = 0; i < length; i++) {
    payload += static_cast<char>(data[i]);
  }
  parseJsonPayload(payload);
}

class ClientCallbacks : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient *client) override {
    (void)client;
    state.bleConnected = true;
    redraw();
  }

  void onConnectFail(NimBLEClient *client, int reason) override {
    (void)client;
    (void)reason;
    state.bleConnected = false;
    redraw();
  }

  void onDisconnect(NimBLEClient *client, int reason) override {
    (void)client;
    (void)reason;
    state.bleConnected = false;
    airCharacteristic = nullptr;
    redraw();
  }
};

ClientCallbacks clientCallbacks;

void startScan();

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *advertisedDevice) override {
    const bool serviceMatches = advertisedDevice->isAdvertisingService(NimBLEUUID(AirConfig::SERVICE_UUID));
    const bool nameMatches = advertisedDevice->haveName() &&
                             advertisedDevice->getName() == std::string(AirConfig::SENSOR_BLE_NAME);

    if (serviceMatches || nameMatches) {
      NimBLEDevice::getScan()->stop();
      advDevice = advertisedDevice;
      doConnect = true;
      state.bleScanning = false;
    }
  }

  void onScanEnd(const NimBLEScanResults &results, int reason) override {
    (void)results;
    (void)reason;
    state.bleScanning = false;
  }
};

ScanCallbacks scanCallbacks;

bool connectToSensor() {
  if (advDevice == nullptr) {
    return false;
  }

  bleClient = NimBLEDevice::getClientByPeerAddress(advDevice->getAddress());
  if (bleClient == nullptr) {
    bleClient = NimBLEDevice::getDisconnectedClient();
  }
  if (bleClient == nullptr) {
    bleClient = NimBLEDevice::createClient();
    bleClient->setClientCallbacks(&clientCallbacks, false);
    bleClient->setConnectionParams(12, 12, 0, 150);
    bleClient->setConnectTimeout(5000);
  }

  if (!bleClient->isConnected() && !bleClient->connect(advDevice)) {
    state.bleConnected = false;
    redraw();
    return false;
  }

  NimBLERemoteService *service = bleClient->getService(AirConfig::SERVICE_UUID);
  if (service == nullptr) {
    bleClient->disconnect();
    return false;
  }

  airCharacteristic = service->getCharacteristic(AirConfig::CHAR_UUID);
  if (airCharacteristic == nullptr) {
    bleClient->disconnect();
    return false;
  }

  if (airCharacteristic->canRead()) {
    auto value = airCharacteristic->readValue();
    if (value.length() > 0) {
      parseJsonPayload(String(value.c_str()));
    }
  }

  if (airCharacteristic->canNotify() && !airCharacteristic->subscribe(true, notifyCB)) {
    bleClient->disconnect();
    return false;
  }

  state.bleConnected = true;
  redraw();
  return true;
}

void startScan() {
  if (state.bleConnected || state.bleScanning || doConnect) {
    return;
  }

  NimBLEScan *scan = NimBLEDevice::getScan();
  state.bleScanning = true;
  lastScanStartedMs = millis();
  scan->start(BLE_SCAN_MS, false, true);
  redraw();
}

void setupBle() {
  NimBLEDevice::init(AirConfig::DISPLAY_BLE_NAME);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);

  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCallbacks, false);
  scan->setInterval(100);
  scan->setWindow(100);
  scan->setActiveScan(true);
  startScan();
}

void serviceBle() {
  if (doConnect) {
    doConnect = false;
    if (!connectToSensor()) {
      startScan();
    }
  }

  if (!state.bleConnected && !state.bleScanning && millis() - lastScanStartedMs > BLE_RESCAN_GAP_MS) {
    startScan();
  }
}

void handleTouch() {
  const bool touched = digitalRead(AirConfig::TOUCH_PIN) == HIGH;
  const uint32_t now = millis();

  if (touched && !lastTouchLevel) {
    touchStartedAt = now;
  }

  if (!touched && lastTouchLevel) {
    const uint32_t duration = now - touchStartedAt;
    if (duration >= SHORT_TOUCH_MS) {
      state.screen = (state.screen + 1) % 8;
      redraw();
    }
  }

  lastTouchLevel = touched;
}

void serviceQrCarousel() {
  if (state.screen != 6 && state.screen != 7) {
    qrZoomMode = false;
    qrCarouselScreen = 255;
    return;
  }

  if (qrCarouselScreen != state.screen) {
    qrZoomMode = false;
    qrCarouselScreen = state.screen;
    qrCarouselMs = millis();
    return;
  }

  if (millis() - qrCarouselMs < QR_CAROUSEL_MS) {
    return;
  }

  qrCarouselMs = millis();
  qrZoomMode = !qrZoomMode;
  if (qrZoomMode) {
    drawQrZoomScreen();
  } else {
    redraw();
  }
}

void updateUptime() {
  const uint32_t currentSecond = millis() / 1000;
  if (currentSecond != lastUptimeSecond) {
    lastUptimeSecond = currentSecond;
    drawUptime();
  }
}

void updateConnectionAge() {
  const AirStatus current = effectiveStatus();
  if (current != state.shownStatus) {
    if (current == AirStatus::NoConnection || state.shownStatus == AirStatus::NoConnection) {
      redraw();
    } else {
      updateVisibleData();
    }
  }
}

void setup() {
  pinMode(AirConfig::TFT_BL, OUTPUT);
  pinMode(AirConfig::TOUCH_PIN, INPUT);
  digitalWrite(AirConfig::TFT_BL, HIGH);

  SPI.begin(AirConfig::TFT_SCK, -1, AirConfig::TFT_MOSI, AirConfig::TFT_CS);
  tft.init(TFT_WIDTH, TFT_HEIGHT);
  tft.setRotation(1);
  tft.setTextWrap(false);

  drawBootScreen();
  redraw();

  setupWeb();
  setupBle();
  redraw();
}

void loop() {
  webServer.handleClient();
  serviceBle();
  handleTouch();
  serviceQrCarousel();
  updateUptime();
  updateConnectionAge();
  delay(2);
}
