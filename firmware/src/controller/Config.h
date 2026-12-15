// Controller settings: machine geometry, grade, GNSS/3D, network. Stored in NVS as JSON.
#pragma once
#include <ArduinoJson.h>
#include <Kinematics.h>
#include <Grade.h>
#include <Grade3D.h>
#include <Bucket.h>
#include "Ntrip.h"

struct NetConfig {
  char ssid[33] = "GradeControl";  // the controller's own WiFi (tablet joins this)
  char pass[65] = "excavate1";     // 8+ chars for WPA2; empty = open network
  uint8_t channel = 6;             // used when not connected to a hotspot
  uint8_t netId = 1;               // radio nodes must use the same id
  char staSsid[33] = "";           // phone hotspot / cab router for NTRIP internet
  char staPass[65] = "";
};

struct GnssConfig {
  bool enabled = true;
  uint32_t baud = 0;               // 0 = auto-detect
  bool autoConfig = true;          // send NAV-PVT/RTCM settings to the F9P at start
};

struct AppConfig {
  grade::Geometry geo;
  grade::GradeSettings grade;
  grade::Settings3D s3;
  GnssConfig gnss;
  NtripSettings ntrip;
  NetConfig net;
};

// Flat key/value JSON, e.g. {"boomLen":2.0,"boom.along":1,...}
void configToJson(const AppConfig& c, JsonObject out);
// Applies only keys present in `in`. Returns true if settings that need a restart changed.
bool configFromJson(AppConfig& c, JsonObjectConst in);

void loadConfig(AppConfig& c);
void saveConfig(const AppConfig& c);

void loadGradeState(grade::GradeState& st);
void saveGradeState(const grade::GradeState& st);
// Bucket profiles. First boot (or after a firmware change of the profile layout)
// creates one profile from the current geometry. Loads the active profile into geo.
void loadBuckets(grade::BucketSet& b, grade::Geometry& geo);
void saveBuckets(const grade::BucketSet& b);
void loadDesign(grade::Design3D& d);
void saveDesign(const grade::Design3D& d);
