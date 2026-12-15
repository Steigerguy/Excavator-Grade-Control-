// BNO085 over I2C using the Adafruit BNO08x library.
//
// Uses the GRAVITY report (accel + gyro fusion, NO magnetometer - the steel
// boom would ruin a magnetometer) plus calibrated gyro for motion detection.
#ifdef SENSOR_BNO085
#include "TiltSensor.h"
#include <Wire.h>
#include <Adafruit_BNO08x.h>
#include <Protocol.h>

#ifndef BNO_SDA
#define BNO_SDA 21
#endif
#ifndef BNO_SCL
#define BNO_SCL 22
#endif
#ifndef BNO_REPORT_US
#define BNO_REPORT_US 10000  // 100 Hz
#endif
// The BNO08x gravity report reads +9.8 on the axis pointing up when at rest.
// If your board reads about -1 on Z when lying flat (check with the "show"
// serial command), build with -DBNO_GRAVITY_SIGN=-1.
#ifndef BNO_GRAVITY_SIGN
#define BNO_GRAVITY_SIGN 1
#endif
// I2C is only good for ~30 cm of cable. For a remote BNO085 use a differential
// I2C extender (PCA9615) at each end and build with -DBNO_I2C_HZ=100000.
// Note: the Adafruit library keeps its state in globals, so ONE BNO085 per ESP32.
// For a stick box that also reads remote sensors, use SCL3300s.
#ifndef BNO_I2C_HZ
#define BNO_I2C_HZ 400000
#endif

class Bno085Sensor : public TiltSensor {
 public:
  bool begin() override {
    static bool wireStarted = false;
    if (!wireStarted) {
      Wire.begin(BNO_SDA, BNO_SCL);
      Wire.setClock(BNO_I2C_HZ);
      wireStarted = true;
    }
    if (!bno_.begin_I2C(0x4A, &Wire) && !bno_.begin_I2C(0x4B, &Wire)) return false;
    return enableReports();
  }

  bool poll(TiltSample& out) override {
    if (bno_.wasReset()) enableReports();
    bool gotGravity = false;
    sh2_SensorValue_t v;
    while (bno_.getSensorEvent(&v)) {
      switch (v.sensorId) {
        case SH2_GRAVITY: {
          const float k = BNO_GRAVITY_SIGN / 9.80665f;
          last_.up[0] = v.un.gravity.x * k;
          last_.up[1] = v.un.gravity.y * k;
          last_.up[2] = v.un.gravity.z * k;
          gotGravity = true;
          break;
        }
        case SH2_GYROSCOPE_CALIBRATED:
          last_.gyro[0] = v.un.gyroscope.x;
          last_.gyro[1] = v.un.gyroscope.y;
          last_.gyro[2] = v.un.gyroscope.z;
          break;
        default:
          break;
      }
    }
    if (!gotGravity) return false;
    last_.hasGyro = true;
    out = last_;
    return true;
  }

  const char* name() const override { return "BNO085"; }
  uint8_t type() const override { return grade::SENSOR_TYPE_BNO085; }

 private:
  bool enableReports() {
    bool ok = bno_.enableReport(SH2_GRAVITY, BNO_REPORT_US);
    ok &= bno_.enableReport(SH2_GYROSCOPE_CALIBRATED, BNO_REPORT_US);
    return ok;
  }
  Adafruit_BNO08x bno_{-1};
  TiltSample last_;
};

TiltSensor* createTiltSensor(int) { return new Bno085Sensor(); }
int tiltSensorSlots() { return 1; }

#endif  // SENSOR_BNO085
