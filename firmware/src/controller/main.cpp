// Cab controller.
//  - Runs a WiFi access point (default "GradeControl"); open http://192.168.4.1 on the tablet.
//  - Receives sensor node packets over ESP-NOW.
//  - Solves the arm kinematics at 20 Hz and streams results to the tablet over WebSocket.
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>
#include <Kinematics.h>
#include <Grade.h>
#include <Protocol.h>
#include "Config.h"
#include "WebUi.h"
#ifdef CONTROLLER_LOCAL_CAB
#include <TiltSensor.h>
#endif

using namespace grade;

static constexpr uint32_t kStaleMs = 600;   // sensor considered lost after this

static AppConfig cfg;
static GradeState gstate;
static WebServer http(80);
static WebSocketsServer ws(81);

// ---- Latest packet per role (written from the WiFi task) --------------------
struct NodeInfo {
  SensorPacket pkt;
  uint32_t rxMs = 0;
  uint32_t count = 0;   // packets received in current 1 s window
  float hz = 0;
  uint32_t lost = 0;    // missing sequence numbers
};
static NodeInfo nodes[ROLE_COUNT];
static portMUX_TYPE nodesMux = portMUX_INITIALIZER_UNLOCKED;

static void storePacket(const SensorPacket& p) {
  portENTER_CRITICAL(&nodesMux);
  NodeInfo& n = nodes[p.role];
  if (n.rxMs && p.seq > n.pkt.seq + 1 && p.seq - n.pkt.seq < 1000) n.lost += p.seq - n.pkt.seq - 1;
  n.pkt = p;
  n.rxMs = millis();
  n.count++;
  portEXIT_CRITICAL(&nodesMux);
}

static void onEspNowRecv(const uint8_t* mac, const uint8_t* data, int len) {
  if (len != (int)sizeof(SensorPacket)) return;
  SensorPacket p;
  memcpy(&p, data, sizeof(p));
  if (!packetValid(p) || p.netId != cfg.net.netId) return;
  storePacket(p);
}

#ifdef CONTROLLER_LOCAL_CAB
static TiltSensor* localSensor = nullptr;
static float localFilt[3] = {0, 0, 1};
static uint32_t localSeq = 0;
static void pollLocalSensor() {
  TiltSample s;
  if (!localSensor || !localSensor->poll(s)) return;
  for (int i = 0; i < 3; i++) localFilt[i] += 0.05f * (s.up[i] - localFilt[i]);  // ~0.2 s at 100 Hz
  static uint32_t lastMs = 0;
  if (millis() - lastMs < 40) return;
  lastMs = millis();
  SensorPacket p = {};
  p.netId = cfg.net.netId;
  p.role = ROLE_CAB;
  p.sensorType = localSensor->type();
  p.flags = PF_SENSOR_OK;
  p.seq = localSeq++;
  float n = sqrtf(localFilt[0] * localFilt[0] + localFilt[1] * localFilt[1] + localFilt[2] * localFilt[2]);
  for (int i = 0; i < 3; i++) p.up[i] = n > 0.1f ? localFilt[i] / n : 0;
  p.tempC = s.tempC;
  sealPacket(p);
  storePacket(p);
}
#endif

// ---- Solving ----------------------------------------------------------------
static Solution sol;
static GradeReadout readout;
static SensorSet sensors;
static float prevTilt = 0;

static void snapshotSensors(SensorSet& s) {
  uint32_t now = millis();
  portENTER_CRITICAL(&nodesMux);
  for (int r = ROLE_CAB; r < ROLE_COUNT; r++) {
    const NodeInfo& n = nodes[r];
    s.have[r] = n.rxMs && (now - n.rxMs) < kStaleMs && (n.pkt.flags & PF_SENSOR_OK);
    s.up[r] = Vec3(n.pkt.up[0], n.pkt.up[1], n.pkt.up[2]);
  }
  portEXIT_CRITICAL(&nodesMux);
}

static void compute() {
  snapshotSensors(sensors);
  sol = solve(cfg.geo, sensors, prevTilt);
  if (sol.valid && sol.tiltValid) prevTilt = sol.tiltDeg;
  readout = computeGrade(sol, cfg.grade, gstate);
}

// ---- Messages to the tablet -------------------------------------------------
static float r4(float v) { return roundf(v * 10000.0f) / 10000.0f; }

static void addPoint(JsonArray a, const Vec3& p) {
  JsonArray q = a.add<JsonArray>();
  q.add(r4(p.x));
  q.add(r4(p.z));
}

static String liveJson() {
  JsonDocument d;
  d["type"] = "live";
  d["ok"] = sol.valid;
  d["err"] = sol.error;
  d["bench"] = gstate.benchSet;
  d["hold"] = gstate.transferHeld;
  if (gstate.benchSet) {
    d["bh"] = r4(gstate.benchH);
    d["br"] = r4(gstate.benchReach);
  }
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
    JsonArray pts = d["pts"].to<JsonArray>();
    addPoint(pts, Vec3(0, 0, 0));
    addPoint(pts, sol.foot);
    addPoint(pts, sol.stickPin);
    addPoint(pts, sol.bucketPin);
    addPoint(pts, sol.tip);
    d["hl"] = r4(sol.tipLeft.z);
    d["hr"] = r4(sol.tipRight.z);
    if (readout.valid) {
      d["rel"] = r4(readout.rel);
      d["target"] = r4(readout.target);
      d["delta"] = r4(readout.delta);
      d["ld"] = r4(readout.leftDelta);
      d["rd"] = r4(readout.rightDelta);
      d["state"] = readout.state;
    }
  }
  JsonObject sens = d["sens"].to<JsonObject>();
  uint32_t now = millis();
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
    if (n.pkt.batteryV > 0) o["batt"] = roundf(n.pkt.batteryV * 100) / 100;
    if (!isnan(n.pkt.tempC)) o["temp"] = roundf(n.pkt.tempC * 10) / 10;
    JsonArray up = o["up"].to<JsonArray>();
    for (int i = 0; i < 3; i++) up.add(r4(n.pkt.up[i]));
  }
  String s;
  serializeJson(d, s);
  return s;
}

static void sendConfig(int client) {
  JsonDocument d;
  d["type"] = "config";
  configToJson(cfg, d["cfg"].to<JsonObject>());
  JsonObject gs = d["gstate"].to<JsonObject>();
  gs["benchSet"] = gstate.benchSet;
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

// ---- Commands from the tablet -----------------------------------------------
static Role roleFromName(const char* n) {
  if (!n) return ROLE_NONE;
  for (int r = ROLE_CAB; r < ROLE_COUNT; r++)
    if (!strcmp(n, roleName(r))) return (Role)r;
  return ROLE_NONE;
}

static void handleCommand(uint8_t client, JsonObjectConst m) {
  const char* cmd = m["cmd"] | "";
  compute();  // act on the freshest data

  if (!strcmp(cmd, "bench")) {
    if (!sol.valid) return sendMsg(client, false, sol.error);
    setBench(gstate, sol, cfg.grade);
    saveGradeState(gstate);
    return sendMsg(client, true, "Benchmark set");
  }
  if (!strcmp(cmd, "clearBench")) {
    gstate = GradeState();
    saveGradeState(gstate);
    return sendMsg(client, true, "Benchmark cleared");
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
  if (!strcmp(cmd, "grade") || !strcmp(cmd, "setConfig")) {
    JsonObjectConst c = m["cfg"];
    bool netChanged = configFromJson(cfg, c);
    saveConfig(cfg);
    sendConfig(-1);
    return sendMsg(client, true, netChanged ? "Saved. Network settings apply after restart." : "Saved");
  }
  if (!strcmp(cmd, "getConfig")) return sendConfig(client);
  if (!strcmp(cmd, "cal")) {
    // {"cmd":"cal","what":"boom|stick|bucket|guide|cab|tilt","deg":12.3}
    const char* what = m["what"] | "";
    float deg = m["deg"] | 0.0f;
    bool ok;
    if (!strcmp(what, "cab")) ok = calibrateCabLevel(cfg.geo, sensors);
    else if (!strcmp(what, "tilt")) ok = calibrateTiltZero(cfg.geo, sensors);
    else if (!strcmp(what, "guide")) ok = calibrateGuide(cfg.geo, sensors, deg);
    else ok = calibrateLink(cfg.geo, sensors, roleFromName(what), deg);
    if (ok) {
      saveConfig(cfg);
      sendConfig(-1);
    }
    return sendMsg(client, ok, ok ? "Calibration saved" : "Calibration failed - is that sensor online?");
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
void setup() {
  Serial.begin(115200);
  loadConfig(cfg);
  loadGradeState(gstate);
  gstate.transferHeld = gstate.transferHeld && gstate.benchSet;

  WiFi.mode(WIFI_AP);
  const char* pass = strlen(cfg.net.pass) >= 8 ? cfg.net.pass : nullptr;
  WiFi.softAP(cfg.net.ssid, pass, cfg.net.channel);
  esp_wifi_set_ps(WIFI_PS_NONE);
  if (esp_now_init() == ESP_OK) esp_now_register_recv_cb(onEspNowRecv);
  else Serial.println("ESP-NOW init failed");

#ifdef CONTROLLER_LOCAL_CAB
  localSensor = createTiltSensor();
  if (!localSensor->begin()) Serial.println("Local cab sensor not found");
#endif

  http.on("/", [] { http.send_P(200, "text/html", INDEX_HTML); });
  http.onNotFound([] { http.sendHeader("Location", "/"); http.send(302); });
  http.begin();
  ws.begin();
  ws.onEvent(onWsEvent);

  Serial.printf("Grade controller: WiFi \"%s\" ch %u, net id %u, open http://%s\n", cfg.net.ssid, cfg.net.channel,
                cfg.net.netId, WiFi.softAPIP().toString().c_str());
}

void loop() {
  http.handleClient();
  ws.loop();
#ifdef CONTROLLER_LOCAL_CAB
  pollLocalSensor();
#endif

  uint32_t now = millis();
  static uint32_t lastSolve = 0, lastSend = 0, lastRate = 0;
  if (now - lastSolve >= 50) {
    lastSolve = now;
    compute();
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
