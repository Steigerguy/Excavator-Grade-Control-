// u-blox F9P on a UART: auto-baud, optional auto-configuration, NAV-PVT parsing,
// and RTCM corrections written back to the receiver.
#pragma once
#include <Arduino.h>
#include <Gnss.h>

#ifndef GNSS_RX_PIN
#define GNSS_RX_PIN 16   // ESP32 RX  <- F9P TX
#endif
#ifndef GNSS_TX_PIN
#define GNSS_TX_PIN 17   // ESP32 TX  -> F9P RX
#endif

class GnssLink {
 public:
  void begin(uint32_t fixedBaud, bool autoConfig);
  void loop();
  size_t write(const uint8_t* d, size_t n);

  bool newPvt = false;          // set when a fresh NAV-PVT arrived (caller clears)
  grade::NavPvt pvt;
  uint32_t pvtMs = 0;           // millis() of last NAV-PVT
  uint32_t baud = 0;
  bool locked = false;
  const char* state = "off";
  uint32_t corrBytes = 0;

 private:
  void tryBaud(uint32_t b);
  void sendConfig();
  grade::UbxParser ubx_;
  grade::NmeaSniffer nmea_;
  uint32_t fixedBaud_ = 0, windowStart_ = 0, lastRxMs_ = 0, lockMs_ = 0;
  uint32_t goodAtStart_ = 0;
  int baudIdx_ = 0, cfgTries_ = 0;
  bool autoConfig_ = true, started_ = false;
};
