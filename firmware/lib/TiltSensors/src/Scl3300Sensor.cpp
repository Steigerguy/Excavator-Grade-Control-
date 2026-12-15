// Murata SCL3300 3-axis inclinometer over SPI (own driver, per datasheet).
//
// Mode 4 = inclination mode, low noise, 10 Hz internal low-pass, 12000 LSB/g.
// Off-frame protocol: the answer to a command arrives in the NEXT frame.
#ifdef SENSOR_SCL3300
#include "TiltSensor.h"
#include <SPI.h>
#include <Protocol.h>
#ifdef GYRO_ICM42688_CS
#include "Icm42688Gyro.h"   // optional on-board gyro (GradeNode PCB, cab node)
#endif

#ifndef SCL_CS
#define SCL_CS 5
#endif
#ifndef SCL_SCK
#define SCL_SCK 18
#endif
#ifndef SCL_MISO
#define SCL_MISO 19
#endif
#ifndef SCL_MOSI
#define SCL_MOSI 23
#endif
#ifndef SCL_CS2
#define SCL_CS2 4      // second sensor (e.g. guide link), remote on a short shielded cable; -1 = none
#endif
#ifndef SCL_CS3
#define SCL_CS3 32     // third sensor (e.g. tilt bucket); -1 = none
#endif
#ifndef SCL_MODE
#define SCL_MODE 4
#endif
// 1 MHz is plenty (5 frames x 100 Hz) and is robust over 1-2 m of shielded cable
// to a remote sensor board. Raise it only for sensors on the same PCB.
#ifndef SCL_SPI_HZ
#define SCL_SPI_HZ 1000000
#endif

namespace {
constexpr uint32_t CMD_READ_ACC_X = 0x040000F7;
constexpr uint32_t CMD_READ_ACC_Y = 0x080000FD;
constexpr uint32_t CMD_READ_ACC_Z = 0x0C0000FB;
constexpr uint32_t CMD_READ_TEMP = 0x140000EF;
constexpr uint32_t CMD_READ_STATUS = 0x180000E5;
constexpr uint32_t CMD_READ_WHOAMI = 0x40000091;
constexpr uint32_t CMD_SW_RESET = 0xB4002098;
constexpr uint32_t CMD_WAKEUP = 0xB400001F;  // also "mode 1"
constexpr uint32_t CMD_MODE[5] = {0, 0xB400001F, 0xB4000102, 0xB4000225, 0xB4000338};
constexpr uint32_t CMD_ENABLE_ANGLES = 0xB0001F6F;
constexpr float LSB_PER_G[5] = {0, 6000.0f, 3000.0f, 12000.0f, 12000.0f};

uint8_t crc8Bit(uint8_t bit, uint8_t crc) {
  uint8_t temp = crc & 0x80;
  if (bit) temp ^= 0x80;
  crc <<= 1;
  if (temp) crc ^= 0x1D;
  return crc;
}

uint8_t frameCrc(uint32_t frame) {
  uint8_t crc = 0xFF;
  for (int i = 31; i > 7; i--) crc = crc8Bit((frame >> i) & 1, crc);
  return (uint8_t)~crc;
}
}  // namespace

class Scl3300Sensor : public TiltSensor {
 public:
  explicit Scl3300Sensor(int cs) : cs_(cs) {}

  bool begin() override {
    static bool spiStarted = false;
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    if (!spiStarted) {
      // Park every chip-select high first so sensors don't talk over each other.
      for (int p : {SCL_CS, SCL_CS2, SCL_CS3}) {
        if (p < 0) continue;
        pinMode(p, OUTPUT);
        digitalWrite(p, HIGH);
      }
#ifdef GYRO_ICM42688_CS
      pinMode(GYRO_ICM42688_CS, OUTPUT);
      digitalWrite(GYRO_ICM42688_CS, HIGH);
#endif
      SPI.begin(SCL_SCK, SCL_MISO, SCL_MOSI, -1);
      spiStarted = true;
    }
#ifdef GYRO_ICM42688_CS
    // The gyro belongs to the sensor on this board (slot 1). It is only fitted on
    // the cab node; elsewhere it simply isn't found and the node runs without it.
    if (cs_ == SCL_CS && !gyro_.present()) gyro_.begin(GYRO_ICM42688_CS, SCL_SPI_HZ);
#endif
    delay(2);
    xfer(CMD_WAKEUP);
    delay(1);
    xfer(CMD_SW_RESET);
    delay(2);
    xfer(CMD_MODE[SCL_MODE]);
    xfer(CMD_ENABLE_ANGLES);
    delay(SCL_MODE >= 3 ? 110 : 30);
    // Clear the status summary (first reads after start-up report errors)
    for (int i = 0; i < 3; i++) xfer(CMD_READ_STATUS);
    xfer(CMD_READ_WHOAMI);
    uint32_t who = xfer(CMD_READ_STATUS);
    // Status can still flag start-up for a moment; poll() validates every frame.
    return ((who >> 8) & 0xFF) == 0xC1;
  }

  bool poll(TiltSample& out) override {
    uint32_t now = micros();
    if (now - lastUs_ < 10000) return false;  // ~100 Hz
    lastUs_ = now;

    xfer(CMD_READ_ACC_X);
    uint32_t rx = xfer(CMD_READ_ACC_Y);
    uint32_t ry = xfer(CMD_READ_ACC_Z);
    uint32_t rz = xfer(CMD_READ_TEMP);
    uint32_t rt = xfer(CMD_READ_STATUS);
    if (!valid(rx) || !valid(ry) || !valid(rz)) return false;

    const float k = 1.0f / LSB_PER_G[SCL_MODE];
    // At rest the SCL3300 reads +1 g on the axis pointing UP (its "Z+ up" when flat).
    out.up[0] = data(rx) * k;
    out.up[1] = data(ry) * k;
    out.up[2] = data(rz) * k;
    out.gyro[0] = out.gyro[1] = out.gyro[2] = 0;
    out.hasGyro = false;
#ifdef GYRO_ICM42688_CS
    if (gyro_.present()) out.hasGyro = gyro_.read(out.gyro);
#endif
    if (valid(rt)) out.tempC = -273.0f + (uint16_t)((rt >> 8) & 0xFFFF) / 18.9f;
    return true;
  }

  const char* name() const override { return "SCL3300"; }
  uint8_t type() const override { return grade::SENSOR_TYPE_SCL3300; }

 private:
  uint32_t xfer(uint32_t cmd) {
    SPI.beginTransaction(SPISettings(SCL_SPI_HZ, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
    uint32_t r = 0;
    for (int i = 3; i >= 0; i--) r = (r << 8) | SPI.transfer((cmd >> (i * 8)) & 0xFF);
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
    delayMicroseconds(12);  // >10 us between frames
    return r;
  }
  static bool rsOk(uint32_t r) { return ((r >> 24) & 0x03) == 0x01; }
  static bool valid(uint32_t r) { return rsOk(r) && frameCrc(r) == (r & 0xFF); }
  static int16_t data(uint32_t r) { return (int16_t)((r >> 8) & 0xFFFF); }

  int cs_;
  uint32_t lastUs_ = 0;
#ifdef GYRO_ICM42688_CS
  Icm42688Gyro gyro_;
#endif
};

TiltSensor* createTiltSensor(int slot) {
  static const int cs[3] = {SCL_CS, SCL_CS2, SCL_CS3};
  return new Scl3300Sensor(cs[slot < 0 || slot >= tiltSensorSlots() ? 0 : slot]);
}
// Slots in use = chip-selects defined (a single-sensor board sets SCL_CS2/3 = -1).
int tiltSensorSlots() { return SCL_CS2 < 0 ? 1 : SCL_CS3 < 0 ? 2 : 3; }

#endif  // SENSOR_SCL3300
