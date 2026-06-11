#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

enum class AirStatus : uint8_t {
  Normal,
  Warning,
  Danger,
  SensorError,
  NoConnection,
};

struct SensorFlags {
  bool climate = false;
  bool co2 = false;
  bool pm = false;
  bool mic = false;
};

struct AirPacket {
  String device = "air_sensor_01";
  uint32_t uptime = 0;
  float temp = -1;
  float hum = -1;
  float pressure = -1;
  int co2 = -1;
  int pm1 = -1;
  int pm25 = -1;
  int pm10 = -1;
  int noise = -1;
  AirStatus status = AirStatus::NoConnection;
  SensorFlags sensors;
  bool co2Warming = false;
};

inline const char *statusToString(AirStatus status) {
  switch (status) {
    case AirStatus::Normal: return "normal";
    case AirStatus::Warning: return "warning";
    case AirStatus::Danger: return "danger";
    case AirStatus::SensorError: return "sensor_error";
    case AirStatus::NoConnection: return "no_connection";
  }
  return "sensor_error";
}

inline AirStatus statusFromString(const char *status) {
  if (!status) return AirStatus::SensorError;
  if (strcmp(status, "normal") == 0) return AirStatus::Normal;
  if (strcmp(status, "warning") == 0) return AirStatus::Warning;
  if (strcmp(status, "danger") == 0) return AirStatus::Danger;
  if (strcmp(status, "no_connection") == 0) return AirStatus::NoConnection;
  return AirStatus::SensorError;
}

inline AirStatus computeAirStatus(const AirPacket &packet) {
  if (!packet.sensors.co2 || !packet.sensors.pm || packet.co2 < 0 || packet.pm25 < 0) {
    return AirStatus::SensorError;
  }
  if (packet.co2 > 1000 || packet.pm25 > 50) {
    return AirStatus::Danger;
  }
  if ((packet.co2 >= 800 && packet.co2 <= 1000) || (packet.pm25 >= 25 && packet.pm25 <= 50)) {
    return AirStatus::Warning;
  }
  return AirStatus::Normal;
}

inline String serializeAirPacket(const AirPacket &packet) {
  JsonDocument doc;
  doc["device"] = packet.device;
  doc["uptime"] = packet.uptime;
  doc["temp"] = packet.temp;
  doc["hum"] = packet.hum;
  doc["pressure"] = packet.pressure;
  doc["co2"] = packet.co2;
  doc["pm1"] = packet.pm1;
  doc["pm25"] = packet.pm25;
  doc["pm10"] = packet.pm10;
  doc["noise"] = packet.noise;
  doc["status"] = statusToString(packet.status);
  JsonObject sensors = doc["sensors"].to<JsonObject>();
  sensors["climate"] = packet.sensors.climate;
  sensors["co2"] = packet.sensors.co2;
  sensors["pm"] = packet.sensors.pm;
  sensors["mic"] = packet.sensors.mic;
  doc["co2_warming"] = packet.co2Warming;

  String out;
  serializeJson(doc, out);
  return out;
}

inline bool deserializeAirPacket(const String &json, AirPacket &packet) {
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, json);
  if (error) {
    return false;
  }

  packet.device = doc["device"] | "air_sensor_01";
  packet.uptime = doc["uptime"] | 0;
  packet.temp = doc["temp"] | -1.0f;
  packet.hum = doc["hum"] | -1.0f;
  packet.pressure = doc["pressure"] | -1.0f;
  packet.co2 = doc["co2"] | -1;
  packet.pm1 = doc["pm1"] | -1;
  packet.pm25 = doc["pm25"] | -1;
  packet.pm10 = doc["pm10"] | -1;
  packet.noise = doc["noise"] | -1;
  packet.status = statusFromString(doc["status"] | "sensor_error");
  packet.sensors.climate = doc["sensors"]["climate"] | false;
  packet.sensors.co2 = doc["sensors"]["co2"] | false;
  packet.sensors.pm = doc["sensors"]["pm"] | false;
  packet.sensors.mic = doc["sensors"]["mic"] | false;
  packet.co2Warming = doc["co2_warming"] | false;
  return true;
}
