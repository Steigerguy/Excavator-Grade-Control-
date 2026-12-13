// Controller settings: machine geometry, grade settings, network. Stored in NVS as JSON.
#pragma once
#include <ArduinoJson.h>
#include <Kinematics.h>
#include <Grade.h>

struct NetConfig {
  char ssid[33] = "GradeControl";
  char pass[65] = "excavate1";  // 8+ chars for WPA2; empty = open network
  uint8_t channel = 6;          // nodes must use the same channel
  uint8_t netId = 1;            // nodes must use the same id
};

struct AppConfig {
  grade::Geometry geo;
  grade::GradeSettings grade;
  NetConfig net;
};

// Flat key/value JSON, e.g. {"boomLen":2.0,"boom.along":1,...}
void configToJson(const AppConfig& c, JsonObject out);
// Applies only keys present in `in`. Returns true if network settings changed.
bool configFromJson(AppConfig& c, JsonObjectConst in);

void loadConfig(AppConfig& c);
void saveConfig(const AppConfig& c);

void loadGradeState(grade::GradeState& st);
void saveGradeState(const grade::GradeState& st);
