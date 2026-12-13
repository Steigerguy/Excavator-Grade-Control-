#include "GnssLink.h"

using namespace grade;

static const uint32_t kBauds[] = {460800, 115200, 38400, 230400, 921600, 57600, 9600};
static const int kNumBauds = sizeof(kBauds) / sizeof(kBauds[0]);

void GnssLink::begin(uint32_t fixedBaud, bool autoConfig) {
  fixedBaud_ = fixedBaud;
  autoConfig_ = autoConfig;
  Serial2.setRxBufferSize(4096);
  started_ = true;
  baudIdx_ = 0;
  tryBaud(fixedBaud_ ? fixedBaud_ : kBauds[0]);
}

void GnssLink::tryBaud(uint32_t b) {
  Serial2.end();
  Serial2.begin(b, SERIAL_8N1, GNSS_RX_PIN, GNSS_TX_PIN);
  baud = b;
  locked = false;
  windowStart_ = millis();
  goodAtStart_ = ubx_.goodFrames + nmea_.good;
  state = "searching baud";
}

void GnssLink::sendConfig() {
  ValItem items[16];
  int n = f9pConfigItems(items, 16);
  uint8_t buf[200];
  size_t len = buildValset(items, n, 0x03 /* RAM + BBR */, buf, sizeof(buf));
  if (len) Serial2.write(buf, len);
}

size_t GnssLink::write(const uint8_t* d, size_t n) {
  if (!started_) return 0;
  corrBytes += n;
  return Serial2.write(d, n);
}

void GnssLink::loop() {
  if (!started_) return;
  uint32_t now = millis();
  int budget = 2048;
  while (Serial2.available() && budget--) {
    uint8_t b = Serial2.read();
    lastRxMs_ = now;
    nmea_.feed(b);
    if (ubx_.feed(b) && ubx_.cls() == 0x01 && ubx_.id() == 0x07) {
      if (decodeNavPvt(ubx_.payload(), ubx_.length(), pvt)) {
        pvtMs = now;
        newPvt = true;
      }
    }
  }

  if (!locked) {
    if (ubx_.goodFrames + nmea_.good >= goodAtStart_ + 2) {
      locked = true;
      lockMs_ = now;
      cfgTries_ = 0;
      state = "connected";
      if (autoConfig_) sendConfig();
    } else if (now - windowStart_ > 1500) {
      if (fixedBaud_) tryBaud(fixedBaud_);
      else tryBaud(kBauds[baudIdx_ = (baudIdx_ + 1) % kNumBauds]);
    }
    return;
  }

  if (now - lastRxMs_ > 3000) {  // receiver went quiet: unplugged or re-configured
    state = "no data";
    if (fixedBaud_) tryBaud(fixedBaud_);
    else tryBaud(kBauds[baudIdx_]);
    return;
  }
  if (now - pvtMs > 3000) {
    state = "no NAV-PVT (enable UBX NAV-PVT on this port)";
    if (autoConfig_ && cfgTries_ < 3 && now - lockMs_ > 3000 * (cfgTries_ + 1)) {
      cfgTries_++;
      sendConfig();
    }
  } else {
    state = "ok";
  }
}
