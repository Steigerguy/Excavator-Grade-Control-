#include "Gnss.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace grade {

// ---------------------------------------------------------------- UBX parser
bool UbxParser::feed(uint8_t b) {
  switch (state_) {
    case 0:
      if (b == 0xB5) state_ = 1;
      return false;
    case 1:
      state_ = (b == 0x62) ? 2 : (b == 0xB5 ? 1 : 0);
      return false;
    case 2:
      cls_ = b;
      ckA_ = b;
      ckB_ = ckA_;
      state_ = 3;
      return false;
    case 3:
      id_ = b;
      ckA_ += b;
      ckB_ += ckA_;
      state_ = 4;
      return false;
    case 4:
      len_ = b;
      ckA_ += b;
      ckB_ += ckA_;
      state_ = 5;
      return false;
    case 5:
      len_ |= (uint16_t)b << 8;
      ckA_ += b;
      ckB_ += ckA_;
      idx_ = 0;
      if (len_ > kMax) {
        badFrames++;
        state_ = 0;
      } else {
        state_ = len_ ? 6 : 7;
      }
      return false;
    case 6:
      buf_[idx_++] = b;
      ckA_ += b;
      ckB_ += ckA_;
      if (idx_ >= len_) state_ = 7;
      return false;
    case 7:
      rxA_ = b;
      state_ = 8;
      return false;
    case 8:
      state_ = 0;
      if (rxA_ == ckA_ && b == ckB_) {
        goodFrames++;
        return true;
      }
      badFrames++;
      return false;
  }
  state_ = 0;
  return false;
}

// -------------------------------------------------------------- NMEA sniffer
static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

bool NmeaSniffer::feed(uint8_t b) {
  if (b == '$') {
    in_ = true;
    n_ = 0;
    return false;
  }
  if (!in_) return false;
  if (b == '\r' || b == '\n') {
    in_ = false;
    // expect "...*HH"
    if (n_ < 4 || line_[n_ - 3] != '*') return false;
    uint8_t cs = 0;
    for (int i = 0; i < n_ - 3; i++) cs ^= (uint8_t)line_[i];
    int h = hexVal(line_[n_ - 2]), l = hexVal(line_[n_ - 1]);
    if (h < 0 || l < 0 || cs != (uint8_t)(h * 16 + l)) return false;
    good++;
    return true;
  }
  if (b < 0x20 || b > 0x7E || n_ >= sizeof(line_)) {
    in_ = false;
    return false;
  }
  line_[n_++] = (char)b;
  return false;
}

// ------------------------------------------------------------------ NAV-PVT
static uint32_t u4(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static int32_t i4(const uint8_t* p) { return (int32_t)u4(p); }
static uint16_t u2(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

bool decodeNavPvt(const uint8_t* p, uint16_t len, NavPvt& o) {
  if (len < 92) return false;
  o.iTOW = u4(p + 0);
  o.year = u2(p + 4);
  o.month = p[6];
  o.day = p[7];
  o.hour = p[8];
  o.min = p[9];
  o.sec = p[10];
  o.validDate = p[11] & 0x01;
  o.validTime = p[11] & 0x02;
  o.nano = i4(p + 16);
  o.fixType = p[20];
  o.gnssFixOk = p[21] & 0x01;
  o.diffSoln = p[21] & 0x02;
  o.carrSoln = (p[21] >> 6) & 0x03;
  o.numSV = p[23];
  o.lon = i4(p + 24) * 1e-7;
  o.lat = i4(p + 28) * 1e-7;
  o.heightEll = i4(p + 32) * 1e-3f;
  o.heightMsl = i4(p + 36) * 1e-3f;
  o.hAcc = u4(p + 40) * 1e-3f;
  o.vAcc = u4(p + 44) * 1e-3f;
  o.gSpeed = i4(p + 60) * 1e-3f;
  o.headMotDeg = i4(p + 64) * 1e-5f;
  o.pDop = u2(p + 76) * 0.01f;
  return true;
}

// ---------------------------------------------------------------- UBX build
size_t ubxFrame(uint8_t cls, uint8_t id, const uint8_t* payload, uint16_t len, uint8_t* out, size_t cap) {
  if (cap < (size_t)len + 8) return 0;
  out[0] = 0xB5;
  out[1] = 0x62;
  out[2] = cls;
  out[3] = id;
  out[4] = len & 0xFF;
  out[5] = len >> 8;
  if (len) memcpy(out + 6, payload, len);
  uint8_t a = 0, b = 0;
  for (size_t i = 2; i < (size_t)len + 6; i++) {
    a += out[i];
    b += a;
  }
  out[len + 6] = a;
  out[len + 7] = b;
  return len + 8;
}

static int valueSize(uint32_t key) {
  switch ((key >> 28) & 0x7) {
    case 1:  // single bit, stored in one byte
    case 2: return 1;
    case 3: return 2;
    case 4: return 4;
    default: return 0;  // 8-byte values not used here
  }
}

size_t buildValset(const ValItem* items, int n, uint8_t layers, uint8_t* out, size_t cap) {
  uint8_t payload[256];
  size_t k = 0;
  payload[k++] = 0;  // version
  payload[k++] = layers;
  payload[k++] = 0;
  payload[k++] = 0;
  for (int i = 0; i < n; i++) {
    int sz = valueSize(items[i].key);
    if (!sz || k + 4 + sz > sizeof(payload)) return 0;
    for (int j = 0; j < 4; j++) payload[k++] = (items[i].key >> (8 * j)) & 0xFF;
    for (int j = 0; j < sz; j++) payload[k++] = (items[i].value >> (8 * j)) & 0xFF;
  }
  return ubxFrame(0x06, 0x8A, payload, (uint16_t)k, out, cap);
}

int f9pConfigItems(ValItem* it, int cap) {
  const ValItem list[] = {
      {0x30210001, 100},  // CFG-RATE-MEAS = 100 ms (10 Hz)
      {0x30210002, 1},    // CFG-RATE-NAV = 1
      {0x20910007, 1},    // CFG-MSGOUT-UBX_NAV_PVT_UART1
      {0x20910008, 1},    // CFG-MSGOUT-UBX_NAV_PVT_UART2
      {0x10740001, 1},    // CFG-UART1OUTPROT-UBX
      {0x10760001, 1},    // CFG-UART2OUTPROT-UBX
      {0x10730004, 1},    // CFG-UART1INPROT-RTCM3X
      {0x10750004, 1},    // CFG-UART2INPROT-RTCM3X
  };
  int n = (int)(sizeof(list) / sizeof(list[0]));
  if (n > cap) n = cap;
  for (int i = 0; i < n; i++) it[i] = list[i];
  return n;
}

// ---------------------------------------------------------------------- GGA
size_t buildGga(const NavPvt& p, char* out, size_t cap) {
  int q = 0;
  if (p.gnssFixOk && p.fixType >= 2) q = p.carrSoln == 2 ? 4 : (p.carrSoln == 1 ? 5 : (p.diffSoln ? 2 : 1));
  double alat = fabs(p.lat), alon = fabs(p.lon);
  int latD = (int)alat, lonD = (int)alon;
  double latM = (alat - latD) * 60.0, lonM = (alon - lonD) * 60.0;
  int cs100 = p.nano > 0 ? (int)(p.nano / 10000000L) : 0;
  char body[120];
  int n = snprintf(body, sizeof(body), "GPGGA,%02u%02u%02u.%02d,%02d%010.7f,%c,%03d%010.7f,%c,%d,%02u,%.1f,%.3f,M,%.3f,M,,",
                   p.hour, p.min, p.sec, cs100, latD, latM, p.lat >= 0 ? 'N' : 'S', lonD, lonM,
                   p.lon >= 0 ? 'E' : 'W', q, p.numSV, p.pDop > 0 ? p.pDop : 1.0f, p.heightMsl,
                   p.heightEll - p.heightMsl);
  if (n <= 0 || n >= (int)sizeof(body)) return 0;
  uint8_t c = 0;
  for (int i = 0; i < n; i++) c ^= (uint8_t)body[i];
  int m = snprintf(out, cap, "$%s*%02X\r\n", body, c);
  return (m > 0 && m < (int)cap) ? (size_t)m : 0;
}

// -------------------------------------------------------------- local frame
void LocalFrame::setOrigin(double lat, double lon) {
  const double d2r = 3.14159265358979 / 180.0;
  double p = lat * d2r;
  lat0 = lat;
  lon0 = lon;
  mLat = 111132.92 - 559.82 * cos(2 * p) + 1.175 * cos(4 * p) - 0.0023 * cos(6 * p);
  mLon = 111412.84 * cos(p) - 93.5 * cos(3 * p) + 0.118 * cos(5 * p);
  set = true;
}

void LocalFrame::toEN(double lat, double lon, float& e, float& n) const {
  e = (float)((lon - lon0) * mLon);
  n = (float)((lat - lat0) * mLat);
}

void LocalFrame::toLatLon(float e, float n, double& lat, double& lon) const {
  lat = lat0 + n / mLat;
  lon = lon0 + e / mLon;
}

}  // namespace grade
