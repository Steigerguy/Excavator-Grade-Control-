// Cab controller.
//  - Sensor nodes on the CAN bus (wired, default) and/or ESP-NOW (optional wireless node).
//  - u-blox F9P on UART2 (single antenna on the house) + NTRIP client over a phone hotspot.
//  - Solves arm kinematics at 20 Hz; 3D elevation when RTK fixed, 2D benchmark otherwise.
//  - Own WiFi access point "GradeControl": open http://192.168.4.1 on the tablet.
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>
#include <Kinematics.h>
#include <Grade.h>
#include <Grade3D.h>
#include <Heading.h>
#include <Protocol.h>
#include <CanLink.h>
#include "Config.h"
#include "GnssLink.h"
#include "Ntrip.h"
#include "WebUi.h"
#ifdef CONTROLLER_LOCAL_CAB
#include <TiltSensor.h>
#endif

using namespace grade;

static constexpr uint32_t kStaleMs = 600;       // sensor considered lost after this
static constexpr uint32_t kFixStaleMs = 1500;   // GNSS fix considered lost after this

static AppConfig cfg;
static BucketSet buckets;         // bucket profiles; the active one is loaded in cfg.geo
static BucketAuto bucketAuto;     // tilt sensor on the bus -> tilt profile, and back
static uint8_t bucketEvent = BucketAuto::NONE;  // set in compute(), handled in loop()
static bool bucketPrompt = false; // tablet asks "which bucket is on?"
static GradeState gstate;          // 2D benchmark (user)
static Design3D design;            // 3D grade point (user)
static GradeSettings shadowSet;    // 2D "hold" used when RTK drops out in auto mode
static GradeState shadowState;
static bool shadowValid = false;
static WebServer http(80);
static WebSocketsServer ws(81);
static CanLink can;
static GnssLink gnss;
static LocalFrame frame;
static SwingHeading hdg;

// ---- Latest data per node (written from the CAN poll and the WiFi task) ----
struct NodeInfo {
  SensorPacket pkt;       // reused as storage for both CAN and radio nodes
  uint32_t rxMs = 0;
  uint32_t count = 0;     // gravity updates in current 1 s window
  float hz = 0;
  uint32_t lost = 0;      // missing sequence numbers
  uint32_t gyroMs = 0;    // last yaw-rate sample used (any source)
  uint32_t nodeGyroMs = 0;  // last gyro sample from the node itself (CAN / radio)
  uint8_t link = 0;       // 1 = CAN, 2 = radio, 3 = local
  uint8_t fwVer = 0;      // node firmware version (CAN status)
};
static NodeInfo nodes[ROLE_COUNT];
static portMUX_TYPE nodesMux = portMUX_INITIALIZER_UNLOCKED;
static float pendingYaw = 0;  // cab gyro yaw accumulated since last use (rad)
static uint8_t gyroSrc = 0;   // 0 none, 1 cab node, 2 controller IMU

static void noteSeq(NodeInfo& n, uint32_t seq, uint32_t mod) {
  if (n.rxMs) {
    uint32_t gap = mod == 256 ? (uint8_t)(seq - n.pkt.seq) : seq - n.pkt.seq;
    if (gap > 1 && gap < mod / 2) n.lost += gap - 1;
  }
  n.pkt.seq = seq;
}

static void integrateCabYaw(NodeInfo& n, uint32_t now) {
  // yaw rate about "up" (CCW +) = gyro . up, both in the sensor frame
  float rate = n.pkt.gyro[0] * n.pkt.up[0] + n.pkt.gyro[1] * n.pkt.up[1] + n.pkt.gyro[2] * n.pkt.up[2];
  if (n.gyroMs) {
    float dt = (now - n.gyroMs) * 0.001f;
    if (dt > 0 && dt < 0.25f) pendingYaw += rate * dt;
  }
  n.gyroMs = now;
}

// Remote cab node gyro (CAN or radio): always preferred over the controller's own IMU.
static void integrateNodeYaw(NodeInfo& n, uint32_t now) {
  if (!(n.nodeGyroMs && now - n.nodeGyroMs < 250)) n.gyroMs = 0;  // source change: restart dt
  integrateCabYaw(n, now);
  n.nodeGyroMs = now;
  gyroSrc = 1;
}

static void onEspNowRecv(const uint8_t*, const uint8_t* data, int len) {
  if (len != (int)sizeof(SensorPacket)) return;
  SensorPacket p;
  memcpy(&p, data, sizeof(p));
  if (!packetValid(p) || p.netId != cfg.net.netId) return;
  uint32_t now = millis();
  portENTER_CRITICAL(&nodesMux);
  NodeInfo& n = nodes[p.role];
  noteSeq(n, p.seq, 0xFFFFFFFFu);
  n.pkt = p;
  n.rxMs = now;
  n.count++;
  n.link = 2;
  if (p.role == ROLE_CAB && (p.flags & PF_HAS_GYRO)) integrateNodeYaw(n, now);
  portEXIT_CRITICAL(&nodesMux);
}

#include "NodeFw.h"

static void pollCan() {
  uint32_t id;
  uint8_t d[8], len;
  int budget = 64;
  while (budget-- && can.receive(id, d, len)) {
    if (nodefw::isReply(id)) {
      nodefw::onReply(id, d, len);
      continue;
    }
    uint8_t role, msg;
    if (len != 8 || !canDecodeId(id, role, msg)) continue;
    uint32_t now = millis();
    portENTER_CRITICAL(&nodesMux);
    NodeInfo& n = nodes[role];
    // (decode into locals: SensorPacket is packed, so no references to its fields)
    if (msg == CAN_GRAVITY) {
      uint8_t fl, sq;
      float up[3] = {0, 0, 0};
      if (role == ROLE_SWING) canDecodeAnalog(d, up[0], fl, sq);
      else canDecodeGravity(d, up, fl, sq);
      for (int i = 0; i < 3; i++) n.pkt.up[i] = up[i];
      noteSeq(n, sq, 256);
      n.pkt.flags = fl;
      n.pkt.role = role;
      n.rxMs = now;
      n.count++;
      n.link = 1;
    } else if (msg == CAN_GYRO) {
      float g[3];
      canDecodeGyro(d, g);
      for (int i = 0; i < 3; i++) n.pkt.gyro[i] = g[i];
      n.pkt.flags |= PF_HAS_GYRO;
      if (role == ROLE_CAB) integrateNodeYaw(n, now);
    } else {
      uint8_t ver, type;
      uint16_t errs;
      float t, b;
      canDecodeStatus(d, t, b, type, ver, errs);
      n.pkt.tempC = t;
      n.pkt.batteryV = b;
      n.pkt.sensorType = type;
      n.fwVer = ver;
    }
    portEXIT_CRITICAL(&nodesMux);
  }
}

#ifdef CONTROLLER_LOCAL_CAB
// IMU (BNO085 / BNO055) on the controller board, inside the cab box.
//  - No cab node on the bus: it is the cab sensor (tilt + gyro).
//  - A cab node (GradeNode SCL3300) is on the bus: the node gives the tilt (far more
//    accurate) and this IMU only supplies the yaw rate for heading, unless the node has
//    its own gyro. The yaw rate is gyro . up in the IMU's own frame, so the IMU can be
//    mounted at any angle - it only has to turn with the house.
static TiltSensor* localSensor = nullptr;
static float localFilt[3] = {0, 0, 1};
static void pollLocalSensor() {
  TiltSample s;
  if (!localSensor || !localSensor->poll(s)) return;
  for (int i = 0; i < 3; i++) localFilt[i] += 0.05f * (s.up[i] - localFilt[i]);  // ~0.2 s at 100 Hz
  float nrm = sqrtf(localFilt[0] * localFilt[0] + localFilt[1] * localFilt[1] + localFilt[2] * localFilt[2]);
  if (nrm < 0.1f) return;
  float up[3] = {localFilt[0] / nrm, localFilt[1] / nrm, localFilt[2] / nrm};
  static uint32_t lastPubMs = 0, lastYawMs = 0, seq = 0;
  uint32_t now = millis();

  portENTER_CRITICAL(&nodesMux);
  NodeInfo& n = nodes[ROLE_CAB];
  bool nodeCab = n.link != 3 && n.rxMs && now - n.rxMs < kStaleMs;
  bool nodeGyro = n.nodeGyroMs && now - n.nodeGyroMs < kStaleMs;
  // yaw from every IMU sample (~100 Hz) unless the cab node has its own gyro
  if (s.hasGyro && !nodeGyro) {
    float rate = s.gyro[0] * up[0] + s.gyro[1] * up[1] + s.gyro[2] * up[2];
    if (lastYawMs && n.gyroMs == lastYawMs) {
      float dt = (now - lastYawMs) * 0.001f;
      if (dt > 0 && dt < 0.25f) pendingYaw += rate * dt;
    }
    n.gyroMs = lastYawMs = now;
    gyroSrc = 2;
  }
  // tilt: only when no cab node is on the bus
  if (!nodeCab && now - lastPubMs >= 40) {
    lastPubMs = now;
    for (int i = 0; i < 3; i++) {
      n.pkt.up[i] = up[i];
      n.pkt.gyro[i] = s.gyro[i];
    }
    n.pkt.flags = PF_SENSOR_OK | (s.hasGyro ? PF_HAS_GYRO : 0);
    n.pkt.sensorType = localSensor->type();
    n.pkt.tempC = s.tempC;
    n.pkt.seq = seq++;
    n.rxMs = now;
    n.count++;
    n.link = 3;
  }
  portEXIT_CRITICAL(&nodesMux);
}
#endif

// ---- Boom swing angle sensor wired straight to the controller ----------------
// Sensor signal (0-5 V) -> 10k -> GPIO34, 10k GPIO34 -> GND, 100 nF GPIO34 -> GND.
// Used when "Boom swing angle sensor fitted" is on. A swing sensor on a CAN or
// radio node (role "swing") takes priority if one is heard.
#ifndef SWING_ADC_PIN
#define SWING_ADC_PIN 34        // ADC1 (ADC2 can't be read while WiFi is on); -1 = none
#endif
#ifndef SWING_DIVIDER
#define SWING_DIVIDER 2.0f      // sensor volts = pin volts * divider
#endif
static void pollLocalSwing() {
#if SWING_ADC_PIN >= 0
  static uint32_t lastMs = 0, seq = 0;
  static float filt = 0;
  static bool wasOk = false;
  uint32_t now = millis();
  if (!cfg.geo.swingEnabled || now - lastMs < 40) return;
  lastMs = now;
  portENTER_CRITICAL(&nodesMux);
  bool remote = nodes[ROLE_SWING].link != 3 && nodes[ROLE_SWING].rxMs && now - nodes[ROLE_SWING].rxMs < 1000;
  portEXIT_CRITICAL(&nodesMux);
  if (remote) return;
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(SWING_ADC_PIN);
  float v = mv / 16.0f * 0.001f * SWING_DIVIDER;
  bool ok = v > 0.08f;  // unplugged reads 0 V through the divider
  filt = (ok && wasOk) ? filt + 0.5f * (v - filt) : v;
  wasOk = ok;
  portENTER_CRITICAL(&nodesMux);
  NodeInfo& n = nodes[ROLE_SWING];
  n.pkt.up[0] = filt;
  n.pkt.up[1] = n.pkt.up[2] = 0;
  n.pkt.flags = ok ? PF_SENSOR_OK : PF_SENSOR_FAULT;
  n.pkt.sensorType = SENSOR_TYPE_ANALOG;
  n.pkt.tempC = NAN;
  n.pkt.seq = seq++;
  n.rxMs = now;
  n.count++;
  n.link = 3;
  portEXIT_CRITICAL(&nodesMux);
#endif
}

// ---- Solving ----------------------------------------------------------------
enum ActiveMode : uint8_t { AM_NONE = 0, AM_2D = 1, AM_3D = 2, AM_2D_HOLD = 3 };
static Solution sol;
static GradeReadout readout;
static Pose3D pose;
static SensorSet sensors;
static float prevTilt = 0;
static ActiveMode activeMode = AM_NONE;
static AntennaFix antFix;
static bool cabGyro = false;
static uint32_t lastFixMs = 0;

static void snapshotSensors(SensorSet& s, float& yaw, bool& gyroOk) {
  uint32_t now = millis();
  portENTER_CRITICAL(&nodesMux);
  for (int r = ROLE_CAB; r < ROLE_COUNT; r++) {
    const NodeInfo& n = nodes[r];
    s.have[r] = n.rxMs && (now - n.rxMs) < kStaleMs && (n.pkt.flags & PF_SENSOR_OK);
    s.up[r] = Vec3(n.pkt.up[0], n.pkt.up[1], n.pkt.up[2]);
  }
  yaw = pendingYaw;
  pendingYaw = 0;
  gyroOk = nodes[ROLE_CAB].gyroMs && now - nodes[ROLE_CAB].gyroMs < kStaleMs;
  portEXIT_CRITICAL(&nodesMux);
}

static void handleGnss() {
  gnss.loop();
  // RTCM from the NTRIP task -> receiver
  uint8_t buf[512];
  size_t n;
  while ((n = ntrip::readCorrections(buf, sizeof(buf))) > 0) gnss.write(buf, n);

  if (!gnss.newPvt) return;
  gnss.newPvt = false;
  const NavPvt& p = gnss.pvt;
  uint32_t now = millis();
  float dt = lastFixMs ? (now - lastFixMs) * 0.001f : 0.1f;
  lastFixMs = now;

  if (p.gnssFixOk && p.fixType >= 3) {
    char gga[128];
    if (buildGga(p, gga, sizeof(gga))) ntrip::setGga(gga);
    if (!frame.set) frame.setOrigin(p.lat, p.lon);
  }
  bool rtk = p.gnssFixOk && (p.carrSoln == 2 || (cfg.s3.allowFloat && p.carrSoln == 1));
  antFix.ok = rtk && frame.set;
  if (antFix.ok) {
    frame.toEN(p.lat, p.lon, antFix.e, antFix.n);
    antFix.elev = cfg.s3.heightRef == 1 ? p.heightEll : p.heightMsl;
  }
  // Heading learning only on a true RTK fix and a valid arm/cab solution.
  if (antFix.ok && p.carrSoln == 2 && sol.valid) {
    Vec3 up = sol.cabValid ? sol.cabUp : Vec3(0, 1, 0);
    Vec3 a = bodyToLevel(up, cfg.s3.antFwd, cfg.s3.antLeft, cfg.s3.antUp);
    hdg.fix(antFix.e, antFix.n, a.x, a.y, dt, cabGyro);
  }
}

static void compute() {
  float yaw, dt = 0.05f;
  static uint32_t lastMs = 0;
  uint32_t now = millis();
  if (lastMs) dt = (now - lastMs) * 0.001f;
  lastMs = now;

  snapshotSensors(sensors, yaw, cabGyro);
  if (cabGyro) hdg.gyro(yaw, dt);
  {
    uint8_t ev = bucketAuto.update(buckets, cfg.geo, sensors.have[ROLE_TILT], now);
    if (ev != BucketAuto::NONE) bucketEvent = ev;
  }
  sol = solve(cfg.geo, sensors, prevTilt);
  if (sol.valid && sol.tiltValid) prevTilt = sol.tiltDeg;

  bool fixFresh = antFix.ok && now - gnss.pvtMs < kFixStaleMs;
  bool want3D = cfg.gnss.enabled && cfg.s3.mode != MODE_2D;
  pose = computePose3D(sol, cfg.s3, antFix, hdg.valid(), hdg.heading);

  if (want3D && fixFresh && pose.ok) {
    activeMode = AM_3D;
    readout = computeGrade3D(pose, design, frame, cfg.s3, cfg.grade);
    if (readout.valid) {
      // Keep a 2D benchmark in step so an RTK dropout doesn't stop work.
      shadowSet = cfg.grade;
      shadowSet.depth = 0;
      shadowSet.slopePct = readout.slopeArmPct;
      shadowState = GradeState();
      shadowState.benchSet = true;
      shadowState.benchH = refHeight(sol, cfg.grade.refPoint) - readout.delta;
      shadowState.benchReach = sol.reach;
      shadowValid = true;
    }
    return;
  }
  if (want3D && shadowValid && sol.valid) {
    activeMode = AM_2D_HOLD;
    readout = computeGrade(sol, shadowSet, shadowState);
    return;
  }
  if (cfg.s3.mode == MODE_3D && cfg.gnss.enabled) {
    activeMode = AM_NONE;  // locked to 3D, no fix
    readout = GradeReadout();
    readout.refH = sol.valid ? refHeight(sol, cfg.grade.refPoint) : 0;
    return;
  }
  activeMode = AM_2D;
  readout = computeGrade(sol, cfg.grade, gstate);
}

// ---- Messages to the tablet -------------------------------------------------
static float r4(float v) { return roundf(v * 10000.0f) / 10000.0f; }
static float r3(float v) { return roundf(v * 1000.0f) / 1000.0f; }

static const char* modeName() {
  switch (activeMode) {
    case AM_3D: return "3D";
    case AM_2D: return "2D";
    case AM_2D_HOLD: return "2D HOLD";
    default: return "NO FIX";
  }
}

static int ggaQuality(const NavPvt& p) {
  if (!p.gnssFixOk || p.fixType < 2) return 0;
  return p.carrSoln == 2 ? 4 : (p.carrSoln == 1 ? 5 : (p.diffSoln ? 2 : 1));
}

static String liveJson() {
  JsonDocument d;
  uint32_t now = millis();
  d["type"] = "live";
  d["ok"] = sol.valid;
  d["err"] = sol.error;
  d["mode"] = modeName();
  d["bench"] = activeMode == AM_3D ? design.set : (activeMode == AM_2D_HOLD ? true : gstate.benchSet);
  d["hold"] = gstate.transferHeld;
  d["bkt"] = buckets.p[buckets.active].name;
  d["bktAsk"] = bucketPrompt;
  if (sol.valid) {
    d["h"] = r4(readout.refH);
    d["reach"] = r4(sol.reach);
    d["pitch"] = r4(sol.pitchDeg);
    d["roll"] = r4(sol.rollDeg);
    d["lean"] = r4(sol.leanDeg);
    d["boom"] = r4(sol.boomDeg);
    d["stick"] = r4(sol.stickDeg);
    d["bucket"] = r4(sol.bucketDeg);
    d["guide"] = r4(sol.guideDeg);
    if (cfg.geo.tiltEnabled) {
      d["tilt"] = r4(sol.tiltDeg);
      d["tiltOk"] = sol.tiltValid;
    }
    d["edge"] = r4(sol.edgeSlopePct);
    if (cfg.geo.swingEnabled) d["swing"] = r4(sol.swingDeg);
    JsonArray pts = d["pts"].to<JsonArray>();  // side view in the arm plane
    for (int i = 0; i < 5; i++) {
      JsonArray a = pts.add<JsonArray>();
      a.add(r4(sol.side[i][0]));
      a.add(r4(sol.side[i][1]));
    }
    if (activeMode == AM_3D && pose.ok) d["elev"] = r3(readout.tipElev);
    if (readout.valid) {
      d["rel"] = r4(readout.rel);
      d["target"] = r4(readout.target);
      d["delta"] = r4(readout.delta);
      d["ld"] = r4(readout.leftDelta);
      d["rd"] = r4(readout.rightDelta);
      d["state"] = readout.state;
      d["tz"] = r4(sol.tip.z - readout.delta);  // target line through the tip, local frame
      d["ts"] = r3(readout.slopeArmPct);
      if (readout.is3D) {
        d["telev"] = r3(readout.targetElev);
        d["approx"] = readout.approx;
      }
    }
  }

  if (cfg.gnss.enabled) {
    JsonObject g = d["gnss"].to<JsonObject>();
    g["st"] = gnss.state;
    g["baud"] = gnss.baud;
    if (gnss.pvtMs) {
      const NavPvt& p = gnss.pvt;
      g["q"] = ggaQuality(p);
      g["sv"] = p.numSV;
      g["hacc"] = r3(p.hAcc);
      g["vacc"] = r3(p.vAcc);
      g["age"] = now - gnss.pvtMs;
    }
    JsonObject n = d["ntrip"].to<JsonObject>();
    n["st"] = ntrip::state();
    n["kb"] = ntrip::bytes() / 1024;
    uint32_t a = ntrip::msSinceData();
    if (a != 0xFFFFFFFF) n["age"] = a;
    JsonObject h = d["hdg"].to<JsonObject>();
    h["st"] = (int)hdg.state;
    h["ok"] = hdg.valid();
    h["az"] = r3(headingToAzDeg(hdg.heading));
    h["arc"] = (int)hdg.arcDeg;
    h["gyro"] = cabGyro;
    if (cabGyro) h["gsrc"] = gyroSrc;
  }
  d["wifi"] = WiFi.status() == WL_CONNECTED;

  JsonObject sens = d["sens"].to<JsonObject>();
  NodeInfo copy[ROLE_COUNT];
  portENTER_CRITICAL(&nodesMux);  // copy only: no allocation inside a critical section
  memcpy(copy, nodes, sizeof(copy));
  portEXIT_CRITICAL(&nodesMux);
  for (int r = ROLE_CAB; r < ROLE_COUNT; r++) {
    const NodeInfo& n = copy[r];
    if (!n.rxMs) continue;
    JsonObject o = sens[roleName(r)].to<JsonObject>();
    o["age"] = now - n.rxMs;
    o["hz"] = n.hz;
    o["lost"] = n.lost;
    o["still"] = (n.pkt.flags & PF_STILL) != 0;
    o["ok"] = (n.pkt.flags & PF_SENSOR_OK) != 0;
    o["type"] = n.pkt.sensorType;
    o["link"] = n.link == 1 ? "CAN" : (n.link == 2 ? "radio" : "local");
    if (n.pkt.batteryV > 0) o["batt"] = roundf(n.pkt.batteryV * 100) / 100;
    if (!isnan(n.pkt.tempC)) o["temp"] = roundf(n.pkt.tempC * 10) / 10;
    if (n.fwVer) o["fw"] = n.fwVer;
    JsonArray up = o["up"].to<JsonArray>();
    for (int i = 0; i < 3; i++) up.add(r4(n.pkt.up[i]));
  }
  nodefw::toJson(d["fw"].to<JsonObject>());
  JsonObject cb = d["can"].to<JsonObject>();
  cb["st"] = can.stateName();
  cb["rx"] = can.rxCount;
  cb["boff"] = can.busOffCount;
  String s;
  serializeJson(d, s);
  return s;
}

static void sendConfig(int client) {
  JsonDocument d;
  d["type"] = "config";
  configToJson(cfg, d["cfg"].to<JsonObject>());
  JsonObject info = d["info"].to<JsonObject>();
  info["mac"] = WiFi.macAddress();  // STA MAC: radio nodes use this ("ctrl" command)
  info["ip"] = WiFi.localIP().toString();
  info["design"] = design.set;
  info["ptA"] = design.ptASet;
  JsonObject bk = d["buckets"].to<JsonObject>();
  bk["active"] = buckets.active;
  JsonArray bl = bk["list"].to<JsonArray>();
  for (int i = 0; i < buckets.count; i++) {
    JsonObject o = bl.add<JsonObject>();
    o["name"] = buckets.p[i].name;
    o["tilt"] = buckets.p[i].tilt;
  }
  String s;
  serializeJson(d, s);
  if (client < 0) ws.broadcastTXT(s);
  else ws.sendTXT((uint8_t)client, s);
}

static void sendMsg(uint8_t client, bool ok, const char* text) {
  JsonDocument d;
  d["type"] = "msg";
  d["ok"] = ok;
  d["text"] = text;
  String s;
  serializeJson(d, s);
  ws.sendTXT(client, s);
}

static void broadcastMsg(bool ok, const char* text) {
  JsonDocument d;
  d["type"] = "msg";
  d["ok"] = ok;
  d["text"] = text;
  String s;
  serializeJson(d, s);
  ws.broadcastTXT(s);
}

// Working geometry changed (Setup save / calibration): keep the active bucket in step.
static void storeActiveBucket() {
  captureBucket(cfg.geo, buckets.p[buckets.active]);
  saveBuckets(buckets);
}

static void bucketsChanged() {
  saveConfig(cfg);
  saveBuckets(buckets);
  sendConfig(-1);
}

static void handleBucketEvent(uint8_t ev) {
  char t[96];
  const char* name = buckets.p[buckets.active].name;
  switch (ev) {
    case BucketAuto::TILT_ON:
      bucketPrompt = false;
      bucketsChanged();
      snprintf(t, sizeof(t), "Tilt sensor found - using %s", name);
      return broadcastMsg(true, t);
    case BucketAuto::TILT_ON_NONE:
      return broadcastMsg(false, "Tilt sensor found but no tilt bucket saved - Setup > Buckets > New, tick Tilt bucket");
    case BucketAuto::TILT_OFF:
      bucketPrompt = true;  // we guessed the last plain bucket; operator confirms
      bucketsChanged();
      snprintf(t, sizeof(t), "Tilt sensor gone - using %s", name);
      return broadcastMsg(false, t);
    case BucketAuto::TILT_OFF_NONE:
      return broadcastMsg(false, "Tilt sensor gone and no plain bucket saved - check the tilt bucket plug, or add a bucket in Setup > Buckets");
  }
}

// ---- Commands from the tablet -----------------------------------------------
static Role roleFromName(const char* n) {
  if (!n) return ROLE_NONE;
  for (int r = ROLE_CAB; r < ROLE_COUNT; r++)
    if (!strcmp(n, roleName(r))) return (Role)r;
  return ROLE_NONE;
}

// Reference point (per "Measure from") in site coordinates
static void refPoint3D(float& e, float& n, float& elev) {
  e = pose.tipE;
  n = pose.tipN;
  elev = pose.tipElev;
  int8_t r = cfg.grade.refPoint;
  if (r == REF_LEFT || (r == REF_LOWEST && pose.leftElev < elev)) {
    e = pose.leftE; n = pose.leftN; elev = pose.leftElev;
  }
  if (r == REF_RIGHT || (r == REF_LOWEST && pose.rightElev < elev)) {
    e = pose.rightE; n = pose.rightN; elev = pose.rightElev;
  }
}

static void setDesignHere() {
  float e, n, el;
  refPoint3D(e, n, el);
  frame.toLatLon(e, n, design.lat0, design.lon0);
  design.elev0 = el;
  design.set = true;
  saveDesign(design);
}

static void handleCommand(uint8_t client, JsonObjectConst m) {
  const char* cmd = m["cmd"] | "";
  compute();  // act on the freshest data
  bool in3D = activeMode == AM_3D;

  if (!strcmp(cmd, "bench")) {
    if (!sol.valid) return sendMsg(client, false, sol.error);
    if (in3D) {
      setDesignHere();
      sendConfig(-1);
      return sendMsg(client, true,
                     pose.horizOk ? "3D grade point set" : "3D grade point set (no heading yet: fine for flat grade)");
    }
    setBench(gstate, sol, cfg.grade);
    saveGradeState(gstate);
    shadowValid = false;  // a new 2D bench replaces the RTK-dropout hold
    return sendMsg(client, true, "Benchmark set");
  }
  if (!strcmp(cmd, "clearBench")) {
    gstate = GradeState();
    saveGradeState(gstate);
    design = Design3D();
    saveDesign(design);
    shadowValid = false;
    sendConfig(-1);
    return sendMsg(client, true, "Benchmark and 3D grade point cleared");
  }
  if (!strcmp(cmd, "hold")) {
    bool ok = holdTransfer(gstate, sol, cfg.grade);
    saveGradeState(gstate);
    return sendMsg(client, ok, ok ? "Transfer point held - move the machine, then touch the same point and press Resume"
                                  : "Set a benchmark first");
  }
  if (!strcmp(cmd, "resume")) {
    bool ok = resumeTransfer(gstate, sol, cfg.grade);
    saveGradeState(gstate);
    return sendMsg(client, ok, ok ? "Benchmark transferred" : "No transfer point held");
  }
  if (!strcmp(cmd, "targetElev")) {
    // {"cmd":"targetElev","elev":312.45}: grade elevation at the grade point
    if (!in3D) return sendMsg(client, false, "Needs 3D (RTK fix)");
    if (!design.set) setDesignHere();
    cfg.grade.depth = design.elev0 - (float)(m["elev"] | 0.0);
    saveConfig(cfg);
    sendConfig(-1);
    return sendMsg(client, true, "Target elevation set");
  }
  if (!strcmp(cmd, "ptA") || !strcmp(cmd, "ptB")) {
    if (!in3D || !pose.horizOk) return sendMsg(client, false, "Needs 3D with heading (swing the house to learn heading)");
    float e, n, el;
    refPoint3D(e, n, el);
    if (!strcmp(cmd, "ptA")) {
      frame.toLatLon(e, n, design.latA, design.lonA);
      design.elevA = el;
      design.ptASet = true;
      saveDesign(design);
      sendConfig(-1);
      return sendMsg(client, true, "Point A stored - now touch point B");
    }
    if (!design.ptASet) return sendMsg(client, false, "Store point A first");
    float ea, na;
    frame.toEN(design.latA, design.lonA, ea, na);
    float de = e - ea, dn = n - na, dist = hypotf(de, dn);
    if (dist < 1.0f) return sendMsg(client, false, "Points less than 1 m apart");
    cfg.s3.azDeg = fmodf(atan2f(de, dn) * kRad + 360.0f, 360.0f);
    cfg.grade.slopePct = (el - design.elevA) / dist * 100.0f;
    cfg.s3.crossPct = 0;
    design.lat0 = design.latA;
    design.lon0 = design.lonA;
    design.elev0 = design.elevA;
    design.set = true;
    design.ptASet = false;
    saveDesign(design);
    saveConfig(cfg);
    sendConfig(-1);
    return sendMsg(client, true, "Line A-B set: direction and slope from the two points, grade through A at the set depth");
  }
  if (!strcmp(cmd, "dirArm")) {
    if (!hdg.valid()) return sendMsg(client, false, "No heading yet - swing the house ~90 degrees");
    cfg.s3.azDeg = headingToAzDeg(hdg.heading + (sol.valid ? sol.armYaw : 0));  // includes boom swing
    saveConfig(cfg);
    sendConfig(-1);
    return sendMsg(client, true, "Slope direction = where the arm points now");
  }
  if (!strcmp(cmd, "calElev")) {
    // {"cmd":"calElev","elev":312.45}: tip is on a point of known elevation
    if (!in3D) return sendMsg(client, false, "Needs 3D (RTK fix)");
    float e, n, el;
    refPoint3D(e, n, el);
    cfg.s3.elevTrim += (float)(m["elev"] | 0.0) - el;
    saveConfig(cfg);
    sendConfig(-1);
    return sendMsg(client, true, "Elevation calibrated");
  }
  if (!strcmp(cmd, "resetHeading")) {
    hdg.reset();
    return sendMsg(client, true, "Heading reset - swing the house to re-learn");
  }
  if (!strcmp(cmd, "grade") || !strcmp(cmd, "setConfig")) {
    JsonObjectConst c = m["cfg"];
    bool restart = configFromJson(cfg, c);
    saveConfig(cfg);
    storeActiveBucket();
    ntrip::configure(cfg.ntrip);
    sendConfig(-1);
    return sendMsg(client, true, restart ? "Saved. WiFi/GNSS changes apply after restart." : "Saved");
  }
  if (!strcmp(cmd, "getConfig")) return sendConfig(client);
  if (!strcmp(cmd, "cal")) {
    // {"cmd":"cal","what":"boom|stick|bucket|guide|cab|tilt|swing","deg":12.3}
    const char* what = m["what"] | "";
    float deg = m["deg"] | 0.0f;
    bool ok;
    if (!strcmp(what, "cab")) ok = calibrateCabLevel(cfg.geo, sensors);
    else if (!strcmp(what, "tilt")) ok = calibrateTiltZero(cfg.geo, sensors);
    else if (!strcmp(what, "guide")) ok = calibrateGuide(cfg.geo, sensors, deg);
    else if (!strcmp(what, "swing")) ok = calibrateSwing(cfg.geo, sensors, deg);
    else ok = calibrateLink(cfg.geo, sensors, roleFromName(what), deg);
    if (ok) {
      saveConfig(cfg);
      storeActiveBucket();
      sendConfig(-1);
    }
    return sendMsg(client, ok, ok ? "Calibration saved" : "Calibration failed - is that sensor online?");
  }
  // ---- bucket profiles
  if (!strcmp(cmd, "bucketSelect")) {
    int i = m["i"] | -1;
    if (i < 0 || !buckets.select((uint8_t)i, cfg.geo)) return sendMsg(client, false, "No such bucket");
    bucketPrompt = false;
    bucketsChanged();
    char t[64];
    snprintf(t, sizeof(t), "Bucket: %s", buckets.p[i].name);
    return sendMsg(client, true, t);
  }
  if (!strcmp(cmd, "bucketNew")) {
    // Copy of the active bucket; edit its sizes in Setup and calibrate with it on.
    int i = buckets.add(m["name"] | "Bucket", cfg.geo);
    if (i < 0) return sendMsg(client, false, "Bucket list full (8)");
    if (m["tilt"].is<bool>()) {
      cfg.geo.tiltEnabled = m["tilt"];
      storeActiveBucket();
    }
    bucketPrompt = false;
    bucketsChanged();
    return sendMsg(client, true, "Bucket added and selected - set its sizes below and Save");
  }
  if (!strcmp(cmd, "bucketRename")) {
    int i = m["i"] | -1;
    const char* name = m["name"] | "";
    if (i < 0 || i >= buckets.count || !*name) return sendMsg(client, false, "Rename failed");
    strncpy(buckets.p[i].name, name, sizeof(buckets.p[i].name) - 1);
    buckets.p[i].name[sizeof(buckets.p[i].name) - 1] = 0;
    saveBuckets(buckets);
    sendConfig(-1);
    return sendMsg(client, true, "Renamed");
  }
  if (!strcmp(cmd, "bucketDelete")) {
    int i = m["i"] | -1;
    if (i < 0 || !buckets.remove((uint8_t)i, cfg.geo)) return sendMsg(client, false, "Can't delete the only bucket");
    bucketsChanged();
    return sendMsg(client, true, "Bucket deleted");
  }
  if (!strcmp(cmd, "bucketOk")) {  // operator confirmed the bucket after the prompt
    bucketPrompt = false;
    return;
  }
  if (!strcmp(cmd, "fwStart")) {  // {role:"stick"} or {role:"all"}
    const char* r = m["role"] | "";
    uint8_t role = ROLE_NONE;
    for (int i = ROLE_CAB; i < ROLE_COUNT; i++)
      if (!strcmp(r, roleName(i))) role = (uint8_t)i;
    if (role == ROLE_NONE && strcmp(r, "all")) return sendMsg(client, false, "Unknown node");
    static NodeInfo copy[ROLE_COUNT];
    portENTER_CRITICAL(&nodesMux);
    memcpy(copy, nodes, sizeof(copy));
    portEXIT_CRITICAL(&nodesMux);
    const char* e = nodefw::start(role, copy, millis());
    return sendMsg(client, !e, e ? e : "Node firmware update started");
  }
  if (!strcmp(cmd, "fwAbort")) {
    nodefw::abortAll(millis());
    return sendMsg(client, true, "Node firmware update stopped");
  }
  if (!strcmp(cmd, "restart")) {
    sendMsg(client, true, "Restarting");
    delay(200);
    ESP.restart();
  }
  sendMsg(client, false, "Unknown command");
}

static void onWsEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  if (type == WStype_CONNECTED) {
    sendConfig(num);
  } else if (type == WStype_TEXT) {
    JsonDocument d;
    if (deserializeJson(d, payload, length) == DeserializationError::Ok) handleCommand(num, d.as<JsonObjectConst>());
  }
}

// ---- Setup / loop -----------------------------------------------------------
static void startWifi() {
  WiFi.mode(WIFI_AP_STA);
  const char* pass = strlen(cfg.net.pass) >= 8 ? cfg.net.pass : nullptr;
  // When joined to a hotspot the AP moves to the hotspot's channel (one radio).
  WiFi.softAP(cfg.net.ssid, pass, cfg.net.channel);
  if (cfg.net.staSsid[0]) {
    WiFi.setAutoReconnect(true);
    WiFi.begin(cfg.net.staSsid, cfg.net.staPass);
  }
  esp_wifi_set_ps(WIFI_PS_NONE);
}

void setup() {
  Serial.begin(115200);
  loadConfig(cfg);
  loadBuckets(buckets, cfg.geo);
  loadGradeState(gstate);
  loadDesign(design);
  gstate.transferHeld = gstate.transferHeld && gstate.benchSet;

  startWifi();
  if (esp_now_init() == ESP_OK) esp_now_register_recv_cb(onEspNowRecv);
  else Serial.println("ESP-NOW init failed");
  if (!can.begin(CAN_TX_PIN, CAN_RX_PIN, kCanBitrate)) Serial.println("CAN start failed");
  if (cfg.gnss.enabled) gnss.begin(cfg.gnss.baud, cfg.gnss.autoConfig);
  ntrip::start();
  ntrip::configure(cfg.ntrip);
  hdg.reset();
#if SWING_ADC_PIN >= 0
  analogSetPinAttenuation(SWING_ADC_PIN, ADC_11db);
#endif

#ifdef CONTROLLER_LOCAL_CAB
  localSensor = createTiltSensor();
  if (!localSensor->begin()) Serial.println("Local cab sensor not found");
#endif

  MDNS.begin("grade");
  http.on("/", [] { http.send_P(200, "text/html", INDEX_HTML); });
  nodefw::begin();
  http.onNotFound([] { http.sendHeader("Location", "/"); http.send(302); });
  http.begin();
  ws.begin();
  ws.onEvent(onWsEvent);

  Serial.printf("Grade controller: WiFi \"%s\", open http://%s  (STA MAC %s)\n", cfg.net.ssid,
                WiFi.softAPIP().toString().c_str(), WiFi.macAddress().c_str());
}

void loop() {
  http.handleClient();
  ws.loop();
  pollCan();
  nodefw::poll();
  can.service();
  if (cfg.gnss.enabled) handleGnss();
#ifdef CONTROLLER_LOCAL_CAB
  pollLocalSensor();
#endif
  pollLocalSwing();

  uint32_t now = millis();
  static uint32_t lastSolve = 0, lastSend = 0, lastRate = 0;
  if (now - lastSolve >= 50) {
    lastSolve = now;
    compute();
  }
  if (bucketEvent != BucketAuto::NONE) {
    uint8_t ev = bucketEvent;
    bucketEvent = BucketAuto::NONE;
    handleBucketEvent(ev);
  }
  if (now - lastSend >= 100 && ws.connectedClients() > 0) {
    lastSend = now;
    String s = liveJson();
    ws.broadcastTXT(s);
  }
  if (now - lastRate >= 1000) {
    float dt = (now - lastRate) / 1000.0f;
    lastRate = now;
    portENTER_CRITICAL(&nodesMux);
    for (auto& n : nodes) {
      n.hz = n.count / dt;
      n.count = 0;
    }
    portEXIT_CRITICAL(&nodesMux);
  }
}
