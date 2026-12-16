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
struct StrField {
  const char* key;
  char* ptr;
  size_t size;
  bool restart;
};

// Pointer tables for one config instance.
struct Tables {
  Field<float> f[64];
  int nf = 0;
  Field<int8_t> i[24];
  int ni = 0;
  Field<bool> b[12];
  int nb = 0;
  StrField s[12];
  int ns = 0;

  explicit Tables(AppConfig& c) {
    Geometry& g = c.geo;
    Settings3D& t = c.s3;
    // (not "F": that is Arduino's flash-string macro)
    auto FL = [&](const char* k, float* p) { f[nf++] = {k, p}; };
    auto I = [&](const char* k, int8_t* p) { i[ni++] = {k, p}; };
    auto B = [&](const char* k, bool* p) { b[nb++] = {k, p}; };
    auto S = [&](const char* k, char* p, size_t n, bool r) { s[ns++] = {k, p, n, r}; };

    FL("footFwd", &g.footFwd);
    FL("footUp", &g.footUp);
    B("cabEnabled", &g.cabEnabled);
    B("swingEnabled", &g.swingEnabled);
    FL("swingPivotFwd", &g.swingPivotFwd);
    FL("swingPivotLeft", &g.swingPivotLeft);
    FL("swingZeroV", &g.swingZeroV);
    FL("swingDegPerV", &g.swingDegPerV);
    I("cab.along", &g.cabMount.along);
    I("cab.up", &g.cabMount.up);
    FL("cabRef.x", &g.cabLevelRef.x);
    FL("cabRef.y", &g.cabLevelRef.y);
    FL("cabRef.z", &g.cabLevelRef.z);

    FL("boomLen", &g.boomLen);
    I("boom.along", &g.boomMount.along);
    I("boom.up", &g.boomMount.up);
    FL("boom.offset", &g.boomMount.offsetDeg);

    FL("stickLen", &g.stickLen);
    I("stick.along", &g.stickMount.along);
    I("stick.up", &g.stickMount.up);
    FL("stick.offset", &g.stickMount.offsetDeg);

    I("bucketMode", &g.bucketMode);
    FL("bucketTipLen", &g.bucketTipLen);
    FL("bucketWidth", &g.bucketWidth);
    I("bucket.along", &g.bucketMount.along);
    I("bucket.up", &g.bucketMount.up);
    FL("bucket.offset", &g.bucketMount.offsetDeg);
    FL("linkBx", &g.linkBx);
    FL("linkBy", &g.linkBy);
    FL("guideLen", &g.guideLen);
    FL("hLinkLen", &g.hLinkLen);
    FL("adLen", &g.adLen);
    FL("tipFromAD", &g.tipFromADDeg);
    I("linkBranch", &g.linkBranch);

    B("tiltEnabled", &g.tiltEnabled);
    I("tilt.along", &g.tiltMount.along);
    I("tilt.up", &g.tiltMount.up);
    FL("tiltZero", &g.tiltZeroDeg);
    FL("tiltAxisDeg", &g.tiltAxisDeg);
    FL("tiltPivotAlong", &g.tiltPivotAlong);
    FL("tiltPivotPerp", &g.tiltPivotPerp);

    FL("depth", &c.grade.depth);
    FL("slopePct", &c.grade.slopePct);
    FL("tolerance", &c.grade.tolerance);
    I("refPoint", &c.grade.refPoint);

    // 3D
    I("mode", &t.mode);
    B("allowFloat", &t.allowFloat);
    I("heightRef", &t.heightRef);
    FL("antFwd", &t.antFwd);
    FL("antLeft", &t.antLeft);
    FL("antUp", &t.antUp);
    FL("elevTrim", &t.elevTrim);
    FL("azDeg", &t.azDeg);
    FL("crossPct", &t.crossPct);
    B("gnssEnabled", &c.gnss.enabled);
    B("gnssAutoCfg", &c.gnss.autoConfig);

    // NTRIP
    B("ntripEnabled", &c.ntrip.enabled);
    B("ntripGga", &c.ntrip.sendGga);
    S("ntripHost", c.ntrip.host, sizeof(c.ntrip.host), false);
    S("ntripMount", c.ntrip.mount, sizeof(c.ntrip.mount), false);
    S("ntripUser", c.ntrip.user, sizeof(c.ntrip.user), false);
    S("ntripPass", c.ntrip.pass, sizeof(c.ntrip.pass), false);

    // Network
    S("ssid", c.net.ssid, sizeof(c.net.ssid), true);
    S("pass", c.net.pass, sizeof(c.net.pass), true);
    S("staSsid", c.net.staSsid, sizeof(c.net.staSsid), true);
    S("staPass", c.net.staPass, sizeof(c.net.staPass), true);
  }
};

}  // namespace

void configToJson(const AppConfig& cIn, JsonObject out) {
  AppConfig& c = const_cast<AppConfig&>(cIn);
  Tables t(c);
  for (int k = 0; k < t.nf; k++) out[t.f[k].key] = *t.f[k].ptr;
  for (int k = 0; k < t.ni; k++) out[t.i[k].key] = *t.i[k].ptr;
  for (int k = 0; k < t.nb; k++) out[t.b[k].key] = *t.b[k].ptr;
  for (int k = 0; k < t.ns; k++) out[t.s[k].key] = (const char*)t.s[k].ptr;
  out["channel"] = c.net.channel;
  out["netId"] = c.net.netId;
  out["gnssBaud"] = c.gnss.baud;
  out["ntripPort"] = c.ntrip.port;
}

bool configFromJson(AppConfig& c, JsonObjectConst in) {
  Tables t(c);
  bool restart = false;
  for (int k = 0; k < t.nf; k++)
    if (in[t.f[k].key].is<float>()) *t.f[k].ptr = in[t.f[k].key].as<float>();
  for (int k = 0; k < t.ni; k++)
    if (in[t.i[k].key].is<int>()) *t.i[k].ptr = (int8_t)in[t.i[k].key].as<int>();
  for (int k = 0; k < t.nb; k++)
    if (in[t.b[k].key].is<bool>()) *t.b[k].ptr = in[t.b[k].key].as<bool>();
  for (int k = 0; k < t.ns; k++) {
    if (!in[t.s[k].key].is<const char*>()) continue;
    const char* v = in[t.s[k].key].as<const char*>();
    if (strcmp(v, t.s[k].ptr)) {
      if (t.s[k].restart) restart = true;
      strlcpy(t.s[k].ptr, v, t.s[k].size);
    }
  }
  if (in["channel"].is<int>()) {
    uint8_t ch = constrain(in["channel"].as<int>(), 1, 13);
    if (ch != c.net.channel) restart = true;
    c.net.channel = ch;
  }
  if (in["netId"].is<int>()) c.net.netId = (uint8_t)in["netId"].as<int>();
  if (in["gnssBaud"].is<int>()) {
    uint32_t b = in["gnssBaud"].as<uint32_t>();
    if (b != c.gnss.baud) restart = true;
    c.gnss.baud = b;
  }
  if (in["ntripPort"].is<int>()) c.ntrip.port = (uint16_t)in["ntripPort"].as<int>();
  return restart;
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

template <typename T>
static void loadBlob(const char* key, T& v) {
  Preferences p;
  p.begin("grade", true);
  if (p.getBytesLength(key) == sizeof(T)) p.getBytes(key, &v, sizeof(T));
  p.end();
}

template <typename T>
static void saveBlob(const char* key, const T& v) {
  Preferences p;
  p.begin("grade", false);
  p.putBytes(key, &v, sizeof(T));
  p.end();
}

void loadGradeState(GradeState& st) { loadBlob("bench", st); }
void saveGradeState(const GradeState& st) { saveBlob("bench", st); }
void loadDesign(Design3D& d) { loadBlob("design", d); }
void saveDesign(const Design3D& d) { saveBlob("design", d); }

void loadBuckets(BucketSet& b, Geometry& geo) {
  b = BucketSet();
  loadBlob("buckets", b);
  bool ok = b.count >= 1 && b.count <= BucketSet::kMax && b.active < b.count;
  for (int i = 0; ok && i < b.count; i++) b.p[i].name[sizeof(b.p[i].name) - 1] = 0;
  if (!ok) {
    b = BucketSet();
    captureBucket(geo, b.p[0]);
    strcpy(b.p[0].name, geo.tiltEnabled ? "Tilt bucket" : "Bucket 1");
  }
  b.select(b.active, geo);
}
void saveBuckets(const BucketSet& b) { saveBlob("buckets", b); }
