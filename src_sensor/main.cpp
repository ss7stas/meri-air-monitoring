#include <Arduino.h>
#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <Wire.h>
#include <Adafruit_BME280.h>

#include "../include/air_packet.h"
#include "../include/shared_config.h"

NimBLECharacteristic *dataCharacteristic = nullptr;
bool bleConnected = false;
uint32_t lastSendMs = 0;

HardwareSerial mhzSerial(2);
HardwareSerial pmsSerial(1);

Adafruit_BME280 bme;
bool bmeOk = false;

struct Avg5 {
  float values[5] = {0, 0, 0, 0, 0};
  uint8_t count = 0;
  uint8_t index = 0;

  float add(float value) {
    if (value < 0) {
      return value;
    }
    values[index] = value;
    index = (index + 1) % 5;
    if (count < 5) {
      count++;
    }
    float sum = 0;
    for (uint8_t i = 0; i < count; i++) {
      sum += values[i];
    }
    return count == 0 ? value : sum / count;
  }
};

Avg5 avgTemp;
Avg5 avgHum;
Avg5 avgCo2;
Avg5 avgPm25;
Avg5 avgPm10;

bool micPinSupportsAnalog() {
  return AirConfig::MIC_PIN == 34 || AirConfig::MIC_PIN == 35 || AirConfig::MIC_PIN == 36 ||
         AirConfig::MIC_PIN == 39;
}

class ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *server, NimBLEConnInfo &connInfo) override {
    (void)server;
    (void)connInfo;
    bleConnected = true;
  }

  void onDisconnect(NimBLEServer *server, NimBLEConnInfo &connInfo, int reason) override {
    (void)server;
    (void)connInfo;
    (void)reason;
    bleConnected = false;
    NimBLEDevice::startAdvertising();
  }
};

void setupClimateSensors() {
  bmeOk = bme.begin(0x76) || bme.begin(0x77);
}

bool readClimate(AirPacket &packet) {
  if (bmeOk) {
    packet.temp = avgTemp.add(bme.readTemperature());
    packet.hum = avgHum.add(bme.readHumidity());
    packet.pressure = bme.readPressure() / 133.322f;
    packet.sensors.climate = true;
    return true;
  }

  packet.sensors.climate = false;
  packet.temp = -1;
  packet.hum = -1;
  packet.pressure = -1;
  return false;
}

bool readMhz19(AirPacket &packet) {
  static const uint8_t request[9] = {0xFF, 0x01, 0x86, 0, 0, 0, 0, 0, 0x79};
  uint8_t response[9];

  while (mhzSerial.available()) {
    mhzSerial.read();
  }
  mhzSerial.write(request, sizeof(request));
  mhzSerial.flush();

  const uint32_t start = millis();
  uint8_t index = 0;
  while (millis() - start < 80 && index < sizeof(response)) {
    if (mhzSerial.available()) {
      response[index++] = mhzSerial.read();
    }
    yield();
  }

  if (index == 9 && response[0] == 0xFF && response[1] == 0x86) {
    uint8_t checksum = 0;
    for (uint8_t i = 1; i < 8; i++) {
      checksum += response[i];
    }
    checksum = 0xFF - checksum + 1;
    if (checksum == response[8]) {
      packet.co2 = static_cast<int>(avgCo2.add(response[2] * 256 + response[3]));
      packet.sensors.co2 = true;
      return true;
    }
  }

  packet.co2 = -1;
  packet.sensors.co2 = false;
  return false;
}

bool readPms(AirPacket &packet) {
  static uint8_t frame[32];
  static uint8_t frameIndex = 0;

  while (pmsSerial.available()) {
    const uint8_t byte = pmsSerial.read();

    if (frameIndex == 0) {
      if (byte != 0x42) {
        continue;
      }
      frame[frameIndex++] = byte;
      continue;
    }

    if (frameIndex == 1) {
      if (byte != 0x4D) {
        if (byte == 0x42) {
          frame[0] = 0x42;
          frameIndex = 1;
        } else {
          frameIndex = 0;
        }
        continue;
      }
      frame[frameIndex++] = byte;
      continue;
    }

    frame[frameIndex++] = byte;
    if (frameIndex < sizeof(frame)) {
      continue;
    }

    frameIndex = 0;

    uint16_t sum = 0;
    for (uint8_t i = 0; i < 30; i++) {
      sum += frame[i];
    }
    const uint16_t checksum = (frame[30] << 8) | frame[31];
    if (sum != checksum) {
      continue;
    }

    packet.pm1 = (frame[10] << 8) | frame[11];
    packet.pm25 = static_cast<int>(avgPm25.add((frame[12] << 8) | frame[13]));
    packet.pm10 = static_cast<int>(avgPm10.add((frame[14] << 8) | frame[15]));
    packet.sensors.pm = true;
    return true;
  }

  packet.pm1 = -1;
  packet.pm25 = -1;
  packet.pm10 = -1;
  packet.sensors.pm = false;
  return false;
}

void readMic(AirPacket &packet) {
  if (micPinSupportsAnalog()) {
    uint16_t minRaw = 4095;
    uint16_t maxRaw = 0;
    uint32_t sum = 0;

    for (uint8_t i = 0; i < 64; i++) {
      const uint16_t raw = analogRead(AirConfig::MIC_PIN);
      if (raw < minRaw) minRaw = raw;
      if (raw > maxRaw) maxRaw = raw;
      sum += raw;
      delayMicroseconds(250);
    }

    const uint16_t avgRaw = sum / 64;
    const uint16_t span = maxRaw - minRaw;

    if ((avgRaw <= 5 && maxRaw <= 10) || (avgRaw >= 4085 && minRaw >= 4080)) {
      packet.noise = -1;
      packet.sensors.mic = false;
      return;
    }

    packet.noise = constrain(map(span, 0, 1200, 25, 95), 25, 95);
  } else {
    uint16_t toggles = 0;
    bool lastLevel = digitalRead(AirConfig::MIC_PIN) == HIGH;

    for (uint16_t i = 0; i < 250; i++) {
      const bool level = digitalRead(AirConfig::MIC_PIN) == HIGH;
      if (level != lastLevel) toggles++;
      lastLevel = level;
      delayMicroseconds(400);
    }

    packet.noise = constrain(map(toggles, 0, 80, 25, 95), 25, 95);
  }
  packet.sensors.mic = true;
}

AirPacket makePacket() {
  AirPacket packet;
  packet.uptime = millis() / 1000;
  packet.co2Warming = millis() < 60000;

  readClimate(packet);
  readMhz19(packet);
  readPms(packet);
  readMic(packet);

  packet.status = computeAirStatus(packet);
  return packet;
}

void setupBle() {
  NimBLEDevice::init(AirConfig::SENSOR_BLE_NAME);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);

  NimBLEServer *server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());

  NimBLEService *service = server->createService(AirConfig::SERVICE_UUID);
  dataCharacteristic =
      service->createCharacteristic(AirConfig::CHAR_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  service->start();

  NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
  advertising->addServiceUUID(AirConfig::SERVICE_UUID);
  advertising->setName(AirConfig::SENSOR_BLE_NAME);
  advertising->start();
}

void sendPacket() {
  AirPacket packet = makePacket();
  String json = serializeAirPacket(packet);
  dataCharacteristic->setValue(json.c_str());
  if (bleConnected) {
    dataCharacteristic->notify();
  }
  Serial.println(json);
}

void setup() {
  Serial.begin(115200);
  delay(200);

  Wire.begin(AirConfig::I2C_SDA, AirConfig::I2C_SCL);
  setupClimateSensors();

  mhzSerial.begin(9600, SERIAL_8N1, AirConfig::MHZ_RX, AirConfig::MHZ_TX);
  pmsSerial.begin(9600, SERIAL_8N1, AirConfig::PMS_RX, AirConfig::PMS_TX);
  if (micPinSupportsAnalog()) {
    analogReadResolution(12);
    analogSetPinAttenuation(AirConfig::MIC_PIN, ADC_11db);
  }
  pinMode(AirConfig::MIC_PIN, INPUT);

  setupBle();
  sendPacket();
}

void loop() {
  const uint32_t now = millis();
  if (now - lastSendMs >= AirConfig::UPDATE_PERIOD_MS) {
    lastSendMs = now;
    sendPacket();
  }
  delay(2);
}
