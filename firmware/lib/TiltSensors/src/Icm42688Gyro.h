// TDK ICM-42688-P used as a gyro only (GradeNode PCB U5, fitted on the cab node).
//
// The SCL3300 gives the gravity vector; this adds the yaw rate the swing-heading
// estimator needs. It shares the SPI bus with the SCL3300 (own chip-select).
//
// Axes: the controller computes yaw rate as gyro . up, so the gyro must be
// reported in the SCL3300's axes. Both chips sit flat on the same PCB with Z out
// of the top, so Z lines up; set GYRO_AXIS_X/Y/Z (+-1/2/3 = ICM axis feeding the
// SCL3300 X/Y/Z) if the in-plane axes turn out swapped (check with "stream":
// tilt the board nose-up and the sign of the rate must match the change in up[]).
//
// Bias: averaged for 1 s at power-up (the machine is normally parked at key-on),
// then tracked slowly whenever the measured rate stays tiny (< 0.5 deg/s).
#pragma once
#include <Arduino.h>
#include <SPI.h>

#ifndef GYRO_AXIS_X
#define GYRO_AXIS_X 1
#endif
#ifndef GYRO_AXIS_Y
#define GYRO_AXIS_Y 2
#endif
#ifndef GYRO_AXIS_Z
#define GYRO_AXIS_Z 3
#endif

class Icm42688Gyro {
 public:
  bool begin(int cs, uint32_t spiHz) {
    cs_ = cs;
    hz_ = spiHz;
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    writeReg(REG_DEVICE_CONFIG, 0x01);  // soft reset
    delay(2);
    if (readReg(REG_WHO_AM_I) != WHO_AM_I || readReg(REG_WHO_AM_I) != WHO_AM_I) return ok_ = false;
    writeReg(REG_GYRO_CONFIG0, 0x67);   // +-250 dps, 200 Hz ODR
    writeReg(REG_PWR_MGMT0, 0x0C);      // gyro low-noise mode, accel off
    delay(50);                          // gyro start-up time
    // power-up bias
    float sum[3] = {0, 0, 0};
    int n = 0;
    for (int i = 0; i < 100; i++) {
      float g[3];
      if (readRaw(g)) {
        for (int k = 0; k < 3; k++) sum[k] += g[k];
        n++;
      }
      delay(10);
    }
    if (n < 50) return ok_ = false;
    for (int k = 0; k < 3; k++) bias_[k] = sum[k] / n;
    return ok_ = true;
  }

  bool present() const { return ok_; }

  // Bias-corrected rate in rad/s, remapped to the SCL3300 axes.
  bool read(float out[3]) {
    float g[3];
    if (!ok_ || !readRaw(g)) return false;
    float c[3], mag2 = 0;
    for (int k = 0; k < 3; k++) {
      c[k] = g[k] - bias_[k];
      mag2 += c[k] * c[k];
    }
    if (mag2 < kStillRad * kStillRad)
      for (int k = 0; k < 3; k++) bias_[k] += kBiasGain * c[k];
    out[0] = pick(c, GYRO_AXIS_X);
    out[1] = pick(c, GYRO_AXIS_Y);
    out[2] = pick(c, GYRO_AXIS_Z);
    return true;
  }

 private:
  static constexpr uint8_t REG_DEVICE_CONFIG = 0x11;
  static constexpr uint8_t REG_GYRO_DATA_X1 = 0x25;
  static constexpr uint8_t REG_PWR_MGMT0 = 0x4E;
  static constexpr uint8_t REG_GYRO_CONFIG0 = 0x4F;
  static constexpr uint8_t REG_WHO_AM_I = 0x75;
  static constexpr uint8_t WHO_AM_I = 0x47;
  static constexpr float kRadPerLsb = (1.0f / 131.0f) * 0.01745329252f;  // +-250 dps range
  static constexpr float kStillRad = 0.5f * 0.01745329252f;
  static constexpr float kBiasGain = 0.002f;

  static float pick(const float v[3], int code) {
    int a = code < 0 ? -code : code;
    float x = (a >= 1 && a <= 3) ? v[a - 1] : 0.0f;
    return code < 0 ? -x : x;
  }

  bool readRaw(float g[3]) {
    uint8_t b[6];
    SPI.beginTransaction(SPISettings(hz_, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
    SPI.transfer(REG_GYRO_DATA_X1 | 0x80);
    for (int i = 0; i < 6; i++) b[i] = SPI.transfer(0);
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
    bool allSame = true;
    for (int i = 0; i < 3; i++) {
      int16_t v = (int16_t)((b[2 * i] << 8) | b[2 * i + 1]);
      if (v != -32768) allSame = false;  // -32768 = "no data yet"
      g[i] = v * kRadPerLsb;
    }
    return !allSame;
  }

  uint8_t readReg(uint8_t reg) {
    SPI.beginTransaction(SPISettings(hz_, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
    SPI.transfer(reg | 0x80);
    uint8_t v = SPI.transfer(0);
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
    return v;
  }

  void writeReg(uint8_t reg, uint8_t v) {
    SPI.beginTransaction(SPISettings(hz_, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
    SPI.transfer(reg & 0x7F);
    SPI.transfer(v);
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
    delayMicroseconds(10);
  }

  int cs_ = -1;
  uint32_t hz_ = 1000000;
  bool ok_ = false;
  float bias_[3] = {0, 0, 0};
};
