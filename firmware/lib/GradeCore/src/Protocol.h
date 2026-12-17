// Wire formats between sensor nodes and the cab controller:
//   CAN bus (default, wired) and ESP-NOW (optional wireless node).
// Nodes send their RAW sensor-frame "up" vector; all mounting/axis
// corrections happen on the controller so you can fix them from the tablet.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <math.h>

namespace grade {

enum Role : uint8_t {
  ROLE_NONE = 0,
  ROLE_CAB = 1,     // upper structure: machine pitch/roll
  ROLE_BOOM = 2,
  ROLE_STICK = 3,
  ROLE_BUCKET = 4,  // on bucket/coupler (direct mode) OR on guide link (linkage mode)
  ROLE_TILT = 5,    // on the tilting (wrist) part of a tilt bucket / tilt coupler
  ROLE_SWING = 6,   // boom swing angle sensor (analog, on the swing-bracket kingpin)
  ROLE_COUNT = 7
};

inline const char* roleName(uint8_t r) {
  switch (r) {
    case ROLE_CAB: return "cab";
    case ROLE_BOOM: return "boom";
    case ROLE_STICK: return "stick";
    case ROLE_BUCKET: return "bucket";
    case ROLE_TILT: return "tilt";
    case ROLE_SWING: return "swing";
    default: return "none";
  }
}

// (SENSOR_TYPE_*: plain SENSOR_BNO085 / SENSOR_SCL3300 are build-flag macros)
enum SensorType : uint8_t { SENSOR_TYPE_NONE = 0, SENSOR_TYPE_BNO085 = 1, SENSOR_TYPE_SCL3300 = 2, SENSOR_TYPE_ANALOG = 3 };

enum PacketFlags : uint16_t {
  PF_SENSOR_OK = 1 << 0,
  PF_HAS_GYRO = 1 << 1,
  PF_STILL = 1 << 2,      // node thinks it is not moving (gyro below threshold)
  PF_SENSOR_FAULT = 1 << 3,
};

constexpr uint16_t kPacketMagic = 0x4547;  // "EG"
constexpr uint8_t kPacketVersion = 1;

#pragma pack(push, 1)
struct SensorPacket {
  uint16_t magic;
  uint8_t version;
  uint8_t netId;       // machine id, so two machines on the same site don't mix
  uint8_t role;
  uint8_t sensorType;
  uint16_t flags;
  uint32_t seq;
  float up[3];         // filtered specific force, normalised; points UP at rest (sensor frame)
                       // ROLE_SWING: up[0] = sensor output in volts, up[1] = up[2] = 0
  float gyro[3];       // rad/s, sensor frame (0 if no gyro)
  float tempC;
  float batteryV;      // 0 if not measured
  uint16_t crc;        // CRC16-CCITT over all bytes before this field
};
#pragma pack(pop)

inline uint16_t crc16(const uint8_t* data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= (uint16_t)data[i] << 8;
    for (int b = 0; b < 8; b++) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
  }
  return crc;
}

inline void sealPacket(SensorPacket& p) {
  p.magic = kPacketMagic;
  p.version = kPacketVersion;
  p.crc = crc16(reinterpret_cast<const uint8_t*>(&p), offsetof(SensorPacket, crc));
}

inline bool packetValid(const SensorPacket& p) {
  return p.magic == kPacketMagic && p.version == kPacketVersion && p.role > ROLE_NONE &&
         p.role < ROLE_COUNT &&
         p.crc == crc16(reinterpret_cast<const uint8_t*>(&p), offsetof(SensorPacket, crc));
}

// ---------------------------------------------------------------------------
// CAN bus format (wired nodes, the default). 11-bit ids, 250 kbit/s, 8 bytes.
//   id = 0x300 + role*8 + msg
//   CAN_GRAVITY: int16 up[3] (1.0 = 32000), uint8 flags, uint8 seq      25 Hz
//   CAN_GYRO:    int16 gyro[3] (0.001 rad/s), uint16 reserved           25 Hz (if the sensor has a gyro)
//                (ROLE_SWING: int16 sensor volts (1 mV), 4 bytes 0, uint8 flags, uint8 seq)
//   CAN_STATUS:  int16 temp (0.1 C), uint16 battery (mV), uint8 sensorType,
//                uint8 firmware version, uint16 error count                1 Hz
// ---------------------------------------------------------------------------
constexpr uint32_t kCanBaseId = 0x300;
constexpr uint32_t kCanBitrate = 250000;
#define GRADE_FW_VERSION 4  // also in the node build tag (FwUpdate.h)
constexpr uint8_t kFirmwareVersion = GRADE_FW_VERSION;
enum CanMsg : uint8_t { CAN_GRAVITY = 0, CAN_GYRO = 1, CAN_STATUS = 2 };  // 5..7: firmware update, FwUpdate.h

inline uint32_t canId(uint8_t role, uint8_t msg) { return kCanBaseId + ((uint32_t)role << 3) + msg; }

inline bool canDecodeId(uint32_t id, uint8_t& role, uint8_t& msg) {
  if (id < kCanBaseId + (1u << 3) || id >= kCanBaseId + ((uint32_t)ROLE_COUNT << 3)) return false;
  role = (uint8_t)((id - kCanBaseId) >> 3);
  msg = (uint8_t)((id - kCanBaseId) & 7);
  return msg <= CAN_STATUS;
}

inline void putI16(uint8_t* d, int32_t v) {
  if (v > 32767) v = 32767;
  if (v < -32768) v = -32768;
  d[0] = (uint8_t)(v & 0xFF);
  d[1] = (uint8_t)((v >> 8) & 0xFF);
}
inline int16_t getI16(const uint8_t* d) { return (int16_t)(d[0] | (d[1] << 8)); }
inline void putU16(uint8_t* d, uint32_t v) {
  if (v > 65535) v = 65535;
  d[0] = (uint8_t)(v & 0xFF);
  d[1] = (uint8_t)(v >> 8);
}
inline uint16_t getU16(const uint8_t* d) { return (uint16_t)(d[0] | (d[1] << 8)); }
inline int32_t roundToInt(float v) { return (int32_t)(v < 0 ? v - 0.5f : v + 0.5f); }

inline void canEncodeGravity(const float up[3], uint8_t flags, uint8_t seq, uint8_t out[8]) {
  for (int i = 0; i < 3; i++) putI16(out + 2 * i, roundToInt(up[i] * 32000.0f));
  out[6] = flags;
  out[7] = seq;
}
inline void canDecodeGravity(const uint8_t d[8], float up[3], uint8_t& flags, uint8_t& seq) {
  for (int i = 0; i < 3; i++) up[i] = getI16(d + 2 * i) / 32000.0f;
  flags = d[6];
  seq = d[7];
}
// Analog angle sensor (ROLE_SWING), volts at the sensor output.
inline void canEncodeAnalog(float volts, uint8_t flags, uint8_t seq, uint8_t out[8]) {
  putI16(out, roundToInt(volts * 1000.0f));
  out[2] = out[3] = out[4] = out[5] = 0;
  out[6] = flags;
  out[7] = seq;
}
inline void canDecodeAnalog(const uint8_t d[8], float& volts, uint8_t& flags, uint8_t& seq) {
  volts = getI16(d) / 1000.0f;
  flags = d[6];
  seq = d[7];
}
inline void canEncodeGyro(const float g[3], uint8_t out[8]) {
  for (int i = 0; i < 3; i++) putI16(out + 2 * i, roundToInt(g[i] * 1000.0f));
  out[6] = out[7] = 0;
}
inline void canDecodeGyro(const uint8_t d[8], float g[3]) {
  for (int i = 0; i < 3; i++) g[i] = getI16(d + 2 * i) / 1000.0f;
}
inline void canEncodeStatus(float tempC, float battV, uint8_t type, uint16_t errors, uint8_t out[8]) {
  putI16(out, tempC == tempC ? roundToInt(tempC * 10.0f) : -32768);  // NaN -> -32768
  putU16(out + 2, battV > 0 ? (uint32_t)roundToInt(battV * 1000.0f) : 0);
  out[4] = type;
  out[5] = kFirmwareVersion;
  putU16(out + 6, errors);
}
inline void canDecodeStatus(const uint8_t d[8], float& tempC, float& battV, uint8_t& type, uint8_t& ver, uint16_t& errors) {
  int16_t t = getI16(d);
  tempC = t == -32768 ? NAN : t / 10.0f;
  battV = getU16(d + 2) / 1000.0f;
  type = d[4];
  ver = d[5];
  errors = getU16(d + 6);
}

}  // namespace grade
