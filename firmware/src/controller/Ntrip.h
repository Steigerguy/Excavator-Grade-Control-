// NTRIP v1 client running in its own FreeRTOS task (so a slow caster never
// stalls the CAN bus or the tablet). Corrections are handed to the main loop
// through a stream buffer and written to the F9P there.
#pragma once
#include <Arduino.h>

struct NtripSettings {
  bool enabled = false;
  char host[64] = "";
  uint16_t port = 2101;
  char mount[48] = "";
  char user[48] = "";
  char pass[48] = "";
  bool sendGga = true;
};

namespace ntrip {
void start();                              // create the task (once)
void configure(const NtripSettings& s);    // apply new settings (reconnects)
void setGga(const char* sentence);         // latest GGA from the receiver
size_t readCorrections(uint8_t* buf, size_t cap);  // non-blocking, main loop
const char* state();
uint32_t bytes();
uint32_t msSinceData();
}  // namespace ntrip
