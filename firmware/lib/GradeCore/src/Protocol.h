// Wire format between sensor nodes and the cab controller (ESP-NOW).
// Nodes send their RAW sensor-frame "up" vector; all mounting/axis
// corrections happen on the controller so you can fix them from the tablet.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace grade {

enum Role : uint8_t {
  ROLE_NONE = 0,
  ROLE_CAB = 1,     // upper structure: machine pitch/roll
  ROLE_BOOM = 2,
  ROLE_STICK = 3,
  ROLE_BUCKET = 4,  // on bucket/coupler (direct mode) OR on guide link (linkage mode)
  ROLE_TILT = 5,    // on the tilting (wrist) part of a tilt bucket / tilt coupler
  ROLE_COUNT = 6
};

inline const char* roleName(uint8_t r) {
  switch (r) {
    case ROLE_CAB: return "cab";
    case ROLE_BOOM: return "boom";
    case ROLE_STICK: return "stick";
    case ROLE_BUCKET: return "bucket";
    case ROLE_TILT: return "tilt";
    default: return "none";
  }
}

enum SensorType : uint8_t { SENSOR_NONE = 0, SENSOR_BNO085 = 1, SENSOR_SCL3300 = 2 };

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

}  // namespace grade
