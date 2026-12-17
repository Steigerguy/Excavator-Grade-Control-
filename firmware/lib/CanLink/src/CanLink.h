// Thin wrapper around the ESP32's built-in CAN controller (TWAI).
// Needs an external 3.3 V transceiver, e.g. SN65HVD230 (TX/RX pins below).
#pragma once
#include <Arduino.h>

#ifndef CAN_TX_PIN
#define CAN_TX_PIN 26
#endif
#ifndef CAN_RX_PIN
#define CAN_RX_PIN 27
#endif

class CanLink {
 public:
  bool begin(int txPin = CAN_TX_PIN, int rxPin = CAN_RX_PIN, uint32_t bitrate = 250000);
  // Non-blocking. Returns false if the TX queue is full or the bus is down.
  bool send(uint32_t id, const uint8_t* data, uint8_t len);
  // Same, but a full queue is not counted as a failure (bulk sends that retry).
  bool trySend(uint32_t id, const uint8_t* data, uint8_t len);
  // Non-blocking. Returns true if a standard data frame was read.
  bool receive(uint32_t& id, uint8_t* data, uint8_t& len);
  // Call often: recovers from bus-off (e.g. after unplugging a cable).
  void service();
  const char* stateName() const;
  bool running() const { return started_; }

  uint32_t txFail = 0, rxCount = 0, busOffCount = 0;

 private:
  bool started_ = false;
  uint8_t state_ = 0;  // 0 stopped, 1 running, 2 bus-off, 3 recovering
  uint32_t lastCheckMs_ = 0;
};
