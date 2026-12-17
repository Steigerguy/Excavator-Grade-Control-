// Sensor node: one ESP32 reading 1-3 tilt sensors and sending them to the cab
// controller over CAN (default, wired) or ESP-NOW radio (optional).
//
// One box per link works, but to keep the boxes on the guide link and tilt
// bucket tiny, the STICK box can carry the ESP32 and read small remote SCL3300
// boards over short shielded cables (slot 2 = guide link, slot 3 = tilt):
//
//   stick box: ESP32 + CAN transceiver + SCL3300 (slot 1)
//      |-- cable --> SCL3300 on the guide link  (slot 2, CS = SCL_CS2)
//      `-- cable --> SCL3300 on the tilt bucket (slot 3, CS = SCL_CS3)
//
// Serial console (115200 baud), type:
//   show              print settings and live readings
//   role <name>       role of slot 1: cab | boom | stick | bucket | tilt
//   role2 <name>      role of slot 2 (or "none")   - SCL3300 only
//   role3 <name>      role of slot 3 (or "none")   - SCL3300 only
//   link <mode>       can | radio | both
//   ctrl <mac>        controller MAC for radio (shown on the tablet Setup page);
//                     with it set the node finds the controller's WiFi channel itself
//   net <0-255>       machine id for radio (must match the controller)
//   tau <seconds>     filter time constant when still (default 0.20)
//   swing on|off      read the boom swing angle sensor on the ANGLE input and send
//                     it as the "swing" role (only nodes built with SWING_ADC_PIN;
//                     normally the sensor goes straight to the controller)
//   stream            toggle live printout
//
// Firmware updates: after the first USB flash, new node firmware can be sent
// from the tablet over the CAN bus (Setup > Node firmware). The node answers on
// its slot-1 role (or "swing" if it only reads the swing sensor).
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include <Protocol.h>
#include <TiltSensor.h>
#include <CanLink.h>
#include <FwUpdate.h>
#include <Update.h>
#include <esp_ota_ops.h>

using namespace grade;

#ifndef LED_PIN
#define LED_PIN 2
#endif
#ifndef BATTERY_ADC_PIN
#define BATTERY_ADC_PIN -1      // e.g. 34 with a divider to measure a battery
#endif
#ifndef BATTERY_DIVIDER
#define BATTERY_DIVIDER 2.0f    // Vbat = Vadc * divider
#endif
#ifndef SWING_ADC_PIN
#define SWING_ADC_PIN -1        // optional analog angle sensor input on a hand-wired node
#endif
#ifndef SWING_DIVIDER
#define SWING_DIVIDER 2.0f      // sensor volts = pin volts * divider (10k/10k)
#endif
#ifndef SEND_HZ
#define SEND_HZ 25
#endif

enum LinkMode : uint8_t { LINK_CAN = 1, LINK_RADIO = 2, LINK_BOTH = 3 };
static constexpr int kMaxSlots = 3;

struct Slot {
  TiltSensor* sensor = nullptr;
  uint8_t role = ROLE_NONE;
  bool ok = false, have = false, still = false;
  float filt[3] = {0, 0, 1};
  TiltSample raw;
  uint32_t lastUs = 0, lastStatusMs = 0, retryMs = 0, lastGoodMs = 0;
  uint8_t seq = 0;
  uint32_t radioSeq = 0;
  uint16_t errors = 0;
};

static Preferences prefs;
static CanLink can;
static Slot slots[kMaxSlots];
static int numSlots = 1;
static uint8_t netId = 1, channel = 6, linkMode = LINK_CAN;
static uint8_t ctrlMac[6] = {0};
static bool haveCtrl = false, radioUp = false, streaming = false;
static float tauStill = 0.20f, tauMove = 0.05f;
static const uint8_t kBroadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint32_t lastSendMs = 0, lastShowMs = 0, sendCount = 0;
static volatile int radioFails = 0;
static volatile bool radioAcked = false;

static const char* kRoleKeys[kMaxSlots] = {"role", "role2", "role3"};

// ---- Firmware update over CAN (FwUpdate.h) -----------------------------------
// Build tag: the controller and the node both check an image carries the tag of
// this hardware variant, so a controller .bin or a BNO085 build can't land on an
// SCL3300 GradeNode.
#if defined(SENSOR_BNO085)
#define FW_SENSOR "bno085"
#else
#define FW_SENSOR "scl3300"
#endif
#if CONFIG_IDF_TARGET_ESP32C3
#define FW_CHIP_SUFFIX "-c3"
static constexpr uint16_t kFwChip = fw::CHIP_ESP32C3;
#elif CONFIG_IDF_TARGET_ESP32S3
#define FW_CHIP_SUFFIX "-s3"
static constexpr uint16_t kFwChip = fw::CHIP_ESP32S3;
#else
#define FW_CHIP_SUFFIX ""
static constexpr uint16_t kFwChip = fw::CHIP_ESP32;
#endif
#define FW_STR2(x) #x
#define FW_STR(x) FW_STR2(x)
#define FW_MATCH "GRADE_NODE_FW/" FW_SENSOR FW_CHIP_SUFFIX "/"
static const char kFwTag[] = FW_MATCH FW_STR(GRADE_FW_VERSION);

struct OtaSink : fw::FlashSink {
  bool begin(uint32_t size) override { return Update.begin(size, U_FLASH); }
  bool write(const uint8_t* d, size_t len) override { return Update.write(const_cast<uint8_t*>(d), len) == len; }
  bool end() override { return Update.end(true); }
  void abort() override { Update.abort(); }
};
static OtaSink otaSink;
static fw::Receiver* fwRx = nullptr;
static uint8_t fwRoleNow = ROLE_NONE;
static uint8_t fwRole();

// ---- Boom swing angle sensor (analog) ----------------------------------------
// Sent as its own role so it can live on any node (normally the boom node: the
// swing kingpin is right under the boom foot).
struct Swing {
  bool on = false, ok = false;
  float volts = 0;
  uint8_t seq = 0;
  uint32_t radioSeq = 0, lastStatusMs = 0;
  uint16_t errors = 0;
} swing;

static void readSwing() {
#if SWING_ADC_PIN >= 0
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(SWING_ADC_PIN);
  float v = mv / 16.0f * 0.001f * SWING_DIVIDER;
  // Unplugged reads 0 V (divider pull-down); a dead short to the supply reads full scale.
  bool ok = v > 0.08f && v < 3.25f * SWING_DIVIDER;
  if (!ok && swing.ok) swing.errors++;
  if (ok) swing.volts = swing.ok ? swing.volts + 0.5f * (v - swing.volts) : v;  // light smoothing
  else swing.volts = v;
  swing.ok = ok;
#endif
}

static uint8_t parseRole(const String& s) {
  for (uint8_t r = ROLE_CAB; r < ROLE_SWING; r++)  // swing is not a tilt-sensor role ("swing on")
    if (s.equalsIgnoreCase(roleName(r))) return r;
  return ROLE_NONE;
}

static bool parseMac(const String& s, uint8_t out[6]) {
  int v[6];
  if (sscanf(s.c_str(), "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return false;
  for (int i = 0; i < 6; i++) out[i] = (uint8_t)v[i];
  return true;
}

// ---- Radio (ESP-NOW) ---------------------------------------------------------
static void onSent(const uint8_t*, esp_now_send_status_t st) {
  if (st == ESP_NOW_SEND_SUCCESS) {
    radioFails = 0;
    radioAcked = true;
  } else {
    radioFails = radioFails + 1;
  }
}

static void setRadioChannel(uint8_t ch) {
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, haveCtrl ? ctrlMac : kBroadcast, 6);
  peer.channel = 0;  // 0 = current channel
  peer.ifidx = WIFI_IF_STA;
  if (esp_now_is_peer_exist(peer.peer_addr)) esp_now_mod_peer(&peer);
  else esp_now_add_peer(&peer);
}

static void startRadio() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_register_send_cb(onSent);
  setRadioChannel(channel);
  radioUp = true;
}

// With a known controller MAC we get link-level acks, so we can hunt for the
// channel the controller is on (it follows the phone hotspot's channel).
static void radioChannelHunt() {
  if (!radioUp || !haveCtrl || radioFails < 8) return;
  radioFails = 0;
  channel = channel % 13 + 1;
  setRadioChannel(channel);
}

static void radioSend(const SensorPacket& p) {
  if (!radioUp) return;
  esp_now_send(haveCtrl ? ctrlMac : kBroadcast, reinterpret_cast<const uint8_t*>(&p), sizeof(p));
  if (radioAcked) {
    radioAcked = false;
    static uint8_t saved = 0;
    if (saved != channel) {
      saved = channel;
      prefs.putUChar("chan", channel);
    }
  }
}

// ---- Console -----------------------------------------------------------------
static void printStatus() {
  const char* lm = linkMode == LINK_CAN ? "can" : (linkMode == LINK_RADIO ? "radio" : "both");
  Serial.printf("link=%s tau=%.2f\n", lm, tauStill);
  if (linkMode & LINK_CAN)
    Serial.printf("  CAN %s  tx-fail=%lu bus-off=%lu  (firmware updates answer as \"%s\")\n", can.stateName(),
                  (unsigned long)can.txFail, (unsigned long)can.busOffCount, roleName(fwRole()));
  if (linkMode & LINK_RADIO)
    Serial.printf("  radio net=%u chan=%u ctrl=%s\n", netId, channel,
                  haveCtrl ? "set (channel auto)" : "broadcast (fixed channel)");
  for (int i = 0; i < numSlots; i++) {
    const Slot& s = slots[i];
    if (i > 0 && s.role == ROLE_NONE) continue;
    float g = sqrtf(s.raw.up[0] * s.raw.up[0] + s.raw.up[1] * s.raw.up[1] + s.raw.up[2] * s.raw.up[2]);
    Serial.printf("  slot %d role=%-6s %s %s  up x=%+.4f y=%+.4f z=%+.4f |g|=%.4f still=%d temp=%.1fC\n", i + 1,
                  roleName(s.role), s.sensor ? s.sensor->name() : "-", s.ok ? "OK" : "NOT FOUND", s.filt[0],
                  s.filt[1], s.filt[2], g, s.still, s.raw.tempC);
  }
  if (swing.on) Serial.printf("  swing sensor %s  %.3f V\n", swing.ok ? "OK" : "NOT CONNECTED", swing.volts);
  Serial.println("(board lying flat, chip side up, should read z about +1)");
}

static void handleSerial() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { line += c; continue; }
    line.trim();
    if (!line.length()) continue;
    int sp = line.indexOf(' ');
    String cmd = sp < 0 ? line : line.substring(0, sp);
    String arg = sp < 0 ? "" : line.substring(sp + 1);
    arg.trim();
    bool restart = false;
    int slot = cmd == "role" ? 0 : cmd == "role2" ? 1 : cmd == "role3" ? 2 : -1;
    if (slot >= 0) {
      uint8_t r = parseRole(arg);
      if (slot >= tiltSensorSlots()) Serial.println("this sensor type supports one sensor per node");
      else if (r == ROLE_NONE && !(slot > 0 && arg == "none")) Serial.println("roles: cab boom stick bucket tilt (role2/role3 also: none)");
      else { prefs.putUChar(kRoleKeys[slot], r); restart = true; }
    } else if (cmd == "link") {
      uint8_t m = arg == "can" ? LINK_CAN : arg == "radio" ? LINK_RADIO : arg == "both" ? LINK_BOTH : 0;
      if (m) { prefs.putUChar("link", m); restart = true; }
      else Serial.println("link can | radio | both");
    } else if (cmd == "ctrl") {
      uint8_t mac[6];
      if (parseMac(arg, mac)) { prefs.putBytes("ctrl", mac, 6); restart = true; }
      else if (arg == "none") { prefs.remove("ctrl"); restart = true; }
      else Serial.println("ctrl AA:BB:CC:DD:EE:FF  (or: ctrl none)");
    } else if (cmd == "net") {
      netId = (uint8_t)arg.toInt(); prefs.putUChar("net", netId); Serial.printf("net id: %u\n", netId);
    } else if (cmd == "chan") {
      int ch = arg.toInt();
      if (ch >= 1 && ch <= 13) { prefs.putUChar("chan", (uint8_t)ch); restart = true; }
    } else if (cmd == "tau") {
      float t = arg.toFloat();
      if (t > 0.01f && t < 5) { tauStill = t; prefs.putFloat("tau", t); }
    } else if (cmd == "swing") {
#if SWING_ADC_PIN >= 0
      if (arg == "on" || arg == "off") { prefs.putBool("swing", arg == "on"); restart = true; }
      else Serial.println("swing on | off");
#else
      Serial.println("this board has no angle input (SWING_ADC_PIN)");
#endif
    } else if (cmd == "stream") {
      streaming = !streaming;
    } else {
      printStatus();
    }
    line = "";
    if (restart) { Serial.println("saved, restarting"); delay(100); ESP.restart(); }
  }
}

// ---- Main --------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  prefs.begin("node", false);
  linkMode = prefs.getUChar("link", LINK_CAN);
  netId = prefs.getUChar("net", 1);
  channel = prefs.getUChar("chan", 6);
  tauStill = prefs.getFloat("tau", 0.20f);
#if SWING_ADC_PIN >= 0
  swing.on = prefs.getBool("swing", false);
  if (swing.on) analogSetPinAttenuation(SWING_ADC_PIN, ADC_11db);
#endif
  haveCtrl = prefs.getBytesLength("ctrl") == 6 && prefs.getBytes("ctrl", ctrlMac, 6) == 6;

  numSlots = 0;
  for (int i = 0; i < kMaxSlots && i < tiltSensorSlots(); i++) {
    uint8_t r = prefs.getUChar(kRoleKeys[i], ROLE_NONE);
#ifdef NODE_ROLE
    if (i == 0 && r == ROLE_NONE) r = NODE_ROLE;
#endif
    if (i > 0 && r == ROLE_NONE) continue;  // extra slots only when given a role
    Slot& s = slots[numSlots++];
    s.role = r;
    s.sensor = createTiltSensor(i);
    for (int k = 0; k < 5 && !(s.ok = s.sensor->begin()); k++) delay(100);
    s.lastGoodMs = millis();
  }

  Serial.printf("\nExcavator grade node, %d sensor(s), firmware %s\n", numSlots, kFwTag);
  const esp_partition_t* ota = esp_ota_get_next_update_partition(nullptr);
  static fw::Receiver rx(otaSink, kFwChip, kFirmwareVersion, FW_MATCH, ota ? ota->size : 0);
  fwRx = &rx;
  fwRx->sendReply = [](void*, const uint8_t* d, uint8_t len) { can.send(canId(fwRoleNow, fw::CAN_FW_REPLY), d, len); };
  if (slots[0].role == ROLE_NONE) Serial.println("Role not set! Type e.g.:  role boom");

  if (linkMode & LINK_CAN) {
    if (!can.begin(CAN_TX_PIN, CAN_RX_PIN, kCanBitrate)) Serial.println("CAN start failed");
  }
  if (linkMode & LINK_RADIO) startRadio();
  else WiFi.mode(WIFI_OFF);
  printStatus();
}

// Role the controller addresses this node by for firmware updates.
static uint8_t fwRole() {
  if (slots[0].role != ROLE_NONE) return slots[0].role;
  return swing.on ? ROLE_SWING : ROLE_NONE;
}

// Reads the CAN bus (also drains other nodes' traffic) and runs the update.
static void pollCanFw() {
  if (!(linkMode & LINK_CAN) || !fwRx) return;
  uint8_t role = fwRole();
  if (!fwRx->busy()) fwRoleNow = role;  // keep the role fixed during a transfer
  uint32_t id;
  uint8_t d[8], len;
  for (int n = 0; n < 80 && can.receive(id, d, len); n++) {
    if (fwRoleNow == ROLE_NONE) continue;
    if (id == canId(fwRoleNow, fw::CAN_FW_CMD)) {
      bool was = fwRx->busy();
      fwRx->onCmd(d, len, millis());
      if (!was && fwRx->busy()) Serial.println("firmware update over CAN started");
    } else if (id == canId(fwRoleNow, fw::CAN_FW_DATA)) {
      fwRx->onData(d, len, millis());
    }
  }
  uint32_t ms = millis();
  bool was = fwRx->busy();
  fwRx->poll(ms);
  if (was && !fwRx->busy()) Serial.println("firmware update stopped");
  if (fwRx->restartDue(ms)) {
    Serial.println("new firmware written, restarting");
    delay(50);
    ESP.restart();
  }
}

static void readSlot(Slot& s) {
  TiltSample t;
  if (!s.ok || !s.sensor->poll(t)) return;
  uint32_t now = micros();
  float dt = s.have ? (now - s.lastUs) * 1e-6f : 1.0f;
  s.lastUs = now;
  float gyroMag = sqrtf(t.gyro[0] * t.gyro[0] + t.gyro[1] * t.gyro[1] + t.gyro[2] * t.gyro[2]);
  s.still = t.hasGyro ? gyroMag < 0.03f : true;
  // Heavier smoothing when still (readings you grade from), lighter while moving.
  float tau = (t.hasGyro && !s.still) ? tauMove : tauStill;
  float a = s.have ? dt / (tau + dt) : 1.0f;
  for (int i = 0; i < 3; i++) s.filt[i] += a * (t.up[i] - s.filt[i]);
  s.raw = t;
  s.have = true;
  s.lastGoodMs = millis();
}

static void sendSlot(Slot& s, float batt) {
  // No fresh reading (cable cut, sensor fault): report a fault, never the last good value.
  if (s.ok && millis() - s.lastGoodMs > 300) {
    s.ok = false;
    s.errors++;
  }
  float n = sqrtf(s.filt[0] * s.filt[0] + s.filt[1] * s.filt[1] + s.filt[2] * s.filt[2]);
  float up[3];
  for (int i = 0; i < 3; i++) up[i] = n > 0.1f ? s.filt[i] / n : 0;
  uint16_t flags = (s.ok ? PF_SENSOR_OK : PF_SENSOR_FAULT) | (s.raw.hasGyro ? PF_HAS_GYRO : 0) |
                   (s.still ? PF_STILL : 0);

  if (linkMode & LINK_CAN) {
    uint8_t d[8];
    canEncodeGravity(up, (uint8_t)flags, s.seq, d);
    if (!can.send(canId(s.role, CAN_GRAVITY), d, 8)) s.errors++;
    if (s.raw.hasGyro) {
      canEncodeGyro(s.raw.gyro, d);
      can.send(canId(s.role, CAN_GYRO), d, 8);
    }
    uint32_t ms = millis();
    if (ms - s.lastStatusMs >= 1000) {
      s.lastStatusMs = ms;
      canEncodeStatus(s.raw.tempC, batt, s.sensor->type(), s.errors, d);
      can.send(canId(s.role, CAN_STATUS), d, 8);
    }
  }
  if (linkMode & LINK_RADIO) {
    SensorPacket p = {};
    p.netId = netId;
    p.role = s.role;
    p.sensorType = s.sensor->type();
    p.flags = flags;
    p.seq = s.radioSeq++;
    for (int i = 0; i < 3; i++) {
      p.up[i] = up[i];
      p.gyro[i] = s.raw.gyro[i];
    }
    p.tempC = s.raw.tempC;
    p.batteryV = batt;
    sealPacket(p);
    radioSend(p);
  }
  s.seq++;
}

static void sendSwing() {
  uint16_t flags = swing.ok ? PF_SENSOR_OK : PF_SENSOR_FAULT;
  if (linkMode & LINK_CAN) {
    uint8_t d[8];
    canEncodeAnalog(swing.volts, (uint8_t)flags, swing.seq, d);
    if (!can.send(canId(ROLE_SWING, CAN_GRAVITY), d, 8)) swing.errors++;
    uint32_t ms = millis();
    if (ms - swing.lastStatusMs >= 1000) {
      swing.lastStatusMs = ms;
      canEncodeStatus(NAN, 0, SENSOR_TYPE_ANALOG, swing.errors, d);
      can.send(canId(ROLE_SWING, CAN_STATUS), d, 8);
    }
  }
  if (linkMode & LINK_RADIO) {
    SensorPacket p = {};
    p.netId = netId;
    p.role = ROLE_SWING;
    p.sensorType = SENSOR_TYPE_ANALOG;
    p.flags = flags;
    p.seq = swing.radioSeq++;
    p.up[0] = swing.volts;
    p.tempC = NAN;
    sealPacket(p);
    radioSend(p);
  }
  swing.seq++;
}

void loop() {
  handleSerial();
  can.service();
  pollCanFw();
  if (fwRx && fwRx->busy()) {  // updating: keep the bus free, fast LED blink
    digitalWrite(LED_PIN, (millis() / 100) & 1);
    return;
  }
  radioChannelHunt();

  for (int i = 0; i < numSlots; i++) readSlot(slots[i]);

  uint32_t ms = millis();
  if (ms - lastSendMs >= 1000 / SEND_HZ) {
    lastSendMs = ms;
    float batt = 0;
#if BATTERY_ADC_PIN >= 0
    batt = analogReadMilliVolts(BATTERY_ADC_PIN) * 0.001f * BATTERY_DIVIDER;
#endif
    bool sent = false;
    for (int i = 0; i < numSlots; i++) {
      Slot& s = slots[i];
      if (s.role == ROLE_NONE || !s.have) continue;  // faulted slots still send (flagged) so the tablet shows it
      sendSlot(s, batt);
      sent = true;
    }
    if (swing.on) {
      readSwing();
      sendSwing();
      sent = true;
    }
    if (sent) digitalWrite(LED_PIN, (++sendCount & 0x0F) == 0);  // short blink ~1.5 Hz = sending
  }

  if (streaming && ms - lastShowMs > 250) {
    lastShowMs = ms;
    printStatus();
  }
  for (int i = 0; i < numSlots; i++) {  // retry a missing / unplugged sensor
    Slot& s = slots[i];
    if (!s.ok && ms - s.retryMs > 2000) {
      s.retryMs = ms;
      s.ok = s.sensor->begin();
      if (s.ok) s.lastGoodMs = ms;
    }
  }
}
