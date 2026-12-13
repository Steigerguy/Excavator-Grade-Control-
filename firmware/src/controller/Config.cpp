#include "Config.h"
#include <Preferences.h>
#include <string.h>

using namespace grade;

namespace {


template <typename T>
struct Field {
  const char* key;
  T* ptr;
};

// Build pointer tables for one config instance.
struct Tables {
  Field<float> f[40];
  int nf = 0;
  Field<int8_t> i[20];
  int ni = 0;
  Field<bool> b[4];
  int nb = 0;

  explicit Tables(AppConfig& c) {
    Geometry& g = c.geo;
    auto F = [&](const char* k, float* p) { f[nf++] = {k, p}; };
    auto I = [&](const char* k, int8_t* p) { i[ni++] = {k, p}; };
    auto B = [&](const char* k, bool* p) { b[nb++] = {k, p}; };

    F("footFwd", &g.footFwd);
    F("footUp", &g.footUp);
    B("cabEnabled", &g.cabEnabled);
    I("cab.along", &g.cabMount.along);
    I("cab.up", &g.cabMount.up);
    F("cabRef.x", &g.cabLevelRef.x);
    F("cabRef.y", &g.cabLevelRef.y);
    F("cabRef.z", &g.cabLevelRef.z);

    F("boomLen", &g.boomLen);
    I("boom.along", &g.boomMount.along);
    I("boom.up", &g.boomMount.up);
    F("boom.offset", &g.boomMount.offsetDeg);

    F("stickLen", &g.stickLen);
    I("stick.along", &g.stickMount.along);
    I("stick.up", &g.stickMount.up);
    F("stick.offset", &g.stickMount.offsetDeg);

    I("bucketMode", &g.bucketMode);
    F("bucketTipLen", &g.bucketTipLen);
    F("bucketWidth", &g.bucketWidth);
    I("bucket.along", &g.bucketMount.along);
    I("bucket.up", &g.bucketMount.up);
    F("bucket.offset", &g.bucketMount.offsetDeg);
    F("linkBx", &g.linkBx);
    F("linkBy", &g.linkBy);
    F("guideLen", &g.guideLen);
    F("hLinkLen", &g.hLinkLen);
    F("adLen", &g.adLen);
    F("tipFromAD", &g.tipFromADDeg);
    I("linkBranch", &g.linkBranch);

    B("tiltEnabled", &g.tiltEnabled);
    I("tilt.along", &g.tiltMount.along);
    I("tilt.up", &g.tiltMount.up);
    F("tiltZero", &g.tiltZeroDeg);
    F("tiltAxisDeg", &g.tiltAxisDeg);
    F("tiltPivotAlong", &g.tiltPivotAlong);
    F("tiltPivotPerp", &g.tiltPivotPerp);

    F("depth", &c.grade.depth);
    F("slopePct", &c.grade.slopePct);
    F("tolerance", &c.grade.tolerance);
    I("refPoint", &c.grade.refPoint);
  }
};

}  // namespace

void configToJson(const AppConfig& cIn, JsonObject out) {
  AppConfig& c = const_cast<AppConfig&>(cIn);
  Tables t(c);
  for (int k = 0; k < t.nf; k++) out[t.f[k].key] = *t.f[k].ptr;
  for (int k = 0; k < t.ni; k++) out[t.i[k].key] = *t.i[k].ptr;
  for (int k = 0; k < t.nb; k++) out[t.b[k].key] = *t.b[k].ptr;
  out["ssid"] = c.net.ssid;
  out["pass"] = c.net.pass;
  out["channel"] = c.net.channel;
  out["netId"] = c.net.netId;
}

bool configFromJson(AppConfig& c, JsonObjectConst in) {
  Tables t(c);
  for (int k = 0; k < t.nf; k++)
    if (in[t.f[k].key].is<float>()) *t.f[k].ptr = in[t.f[k].key].as<float>();
  for (int k = 0; k < t.ni; k++)
    if (in[t.i[k].key].is<int>()) *t.i[k].ptr = (int8_t)in[t.i[k].key].as<int>();
  for (int k = 0; k < t.nb; k++)
    if (in[t.b[k].key].is<bool>()) *t.b[k].ptr = in[t.b[k].key].as<bool>();

  NetConfig before = c.net;
  if (in["ssid"].is<const char*>()) strlcpy(c.net.ssid, in["ssid"].as<const char*>(), sizeof(c.net.ssid));
  if (in["pass"].is<const char*>()) strlcpy(c.net.pass, in["pass"].as<const char*>(), sizeof(c.net.pass));
  if (in["channel"].is<int>()) c.net.channel = constrain(in["channel"].as<int>(), 1, 13);
  if (in["netId"].is<int>()) c.net.netId = (uint8_t)in["netId"].as<int>();
  return strcmp(before.ssid, c.net.ssid) || strcmp(before.pass, c.net.pass) ||
         before.channel != c.net.channel || before.netId != c.net.netId;
}

void loadConfig(AppConfig& c) {
  Preferences p;
  p.begin("grade", true);
  String s = p.getString("cfg", "");
  p.end();
  if (!s.length()) return;  // first boot: defaults
  JsonDocument doc;
  if (deserializeJson(doc, s) == DeserializationError::Ok) configFromJson(c, doc.as<JsonObjectConst>());
}

void saveConfig(const AppConfig& c) {
  JsonDocument doc;
  configToJson(c, doc.to<JsonObject>());
  String s;
  serializeJson(doc, s);
  Preferences p;
  p.begin("grade", false);
  p.putString("cfg", s);
  p.end();
}

void loadGradeState(GradeState& st) {
  Preferences p;
  p.begin("grade", true);
  if (p.getBytesLength("bench") == sizeof(GradeState)) p.getBytes("bench", &st, sizeof(GradeState));
  p.end();
}

void saveGradeState(const GradeState& st) {
  Preferences p;
  p.begin("grade", false);
  p.putBytes("bench", &st, sizeof(GradeState));
  p.end();
}
