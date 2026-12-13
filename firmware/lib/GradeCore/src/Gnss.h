// GNSS helpers: UBX parser (u-blox F9P), NAV-PVT decode, UBX config builder,
// NMEA sniffer (for auto-baud), GGA builder (for NTRIP), local site frame.
// Pure C++, unit tested.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace grade {

struct NavPvt {
  uint32_t iTOW = 0;
  uint16_t year = 0;
  uint8_t month = 0, day = 0, hour = 0, min = 0, sec = 0;
  int32_t nano = 0;
  bool validDate = false, validTime = false;
  uint8_t fixType = 0;     // 0 none, 2 2D, 3 3D, 4 GNSS+DR
  bool gnssFixOk = false;
  uint8_t carrSoln = 0;    // 0 none, 1 RTK float, 2 RTK fixed
  bool diffSoln = false;
  uint8_t numSV = 0;
  double lat = 0, lon = 0; // degrees
  float heightEll = 0;     // m above ellipsoid
  float heightMsl = 0;     // m above mean sea level (receiver geoid model)
  float hAcc = 0, vAcc = 0;// m
  float pDop = 0;
  float headMotDeg = 0, gSpeed = 0;
};

class UbxParser {
 public:
  // Feed one byte; returns true when a complete frame with a good checksum is ready.
  bool feed(uint8_t b);
  uint8_t cls() const { return cls_; }
  uint8_t id() const { return id_; }
  uint16_t length() const { return len_; }
  const uint8_t* payload() const { return buf_; }
  uint32_t goodFrames = 0, badFrames = 0;

 private:
  static constexpr uint16_t kMax = 1024;
  uint8_t state_ = 0, cls_ = 0, id_ = 0, ckA_ = 0, ckB_ = 0, rxA_ = 0;
  uint16_t len_ = 0, idx_ = 0;
  uint8_t buf_[kMax];
};

// Counts NMEA sentences with a valid checksum (used to detect the baud rate).
class NmeaSniffer {
 public:
  bool feed(uint8_t b);  // true when a valid sentence just ended
  uint32_t good = 0;

 private:
  char line_[100];
  uint8_t n_ = 0;
  bool in_ = false;
};

bool decodeNavPvt(const uint8_t* p, uint16_t len, NavPvt& out);

// Wraps a payload in a UBX frame. Returns total bytes written (len + 8), 0 if it doesn't fit.
size_t ubxFrame(uint8_t cls, uint8_t id, const uint8_t* payload, uint16_t len, uint8_t* out, size_t cap);

struct ValItem {
  uint32_t key;
  uint32_t value;
};
// UBX-CFG-VALSET (layers: 1 = RAM, 2 = BBR, 4 = flash). Value size comes from the key id.
size_t buildValset(const ValItem* items, int n, uint8_t layers, uint8_t* out, size_t cap);

// The F9P settings this system needs, for whichever F9P UART we are wired to:
// NAV-PVT output at 10 Hz on UART1 + UART2, UBX output and RTCM3 input enabled.
int f9pConfigItems(ValItem* items, int cap);

// $GPGGA sentence for the NTRIP caster (needed for VRS / nearest-base mountpoints).
size_t buildGga(const NavPvt& p, char* out, size_t cap);

// Flat local East/North frame around an origin (fine for a job site, < ~20 km).
struct LocalFrame {
  bool set = false;
  double lat0 = 0, lon0 = 0, mLat = 0, mLon = 0;
  void setOrigin(double lat, double lon);
  void toEN(double lat, double lon, float& e, float& n) const;
  void toLatLon(float e, float n, double& lat, double& lon) const;
};

}  // namespace grade
