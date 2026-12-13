// Common interface for the gravity sensors used on the nodes.
#pragma once
#include <Arduino.h>

struct TiltSample {
  float up[3] = {0, 0, 1};   // measured specific force, in g; points UP at rest
  float gyro[3] = {0, 0, 0}; // rad/s
  float tempC = NAN;
  bool hasGyro = false;
};

class TiltSensor {
 public:
  virtual ~TiltSensor() = default;
  virtual bool begin() = 0;
  // Returns true when a new sample is available (non-blocking).
  virtual bool poll(TiltSample& out) = 0;
  virtual const char* name() const = 0;
  virtual uint8_t type() const = 0;  // grade::SensorType
};

// Factory for the sensor selected at build time (SENSOR_BNO085 / SENSOR_SCL3300).
TiltSensor* createTiltSensor();
