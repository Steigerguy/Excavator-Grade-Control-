// Sensor node: one ESP32 + one tilt sensor per link (cab, boom, stick, bucket, tilt).
// Reads the sensor, filters the gravity vector and broadcasts it to the cab
// controller over ESP-NOW. No cables down the arm except power (or a battery
// on the bucket node).
//
// Serial console (115200 baud), type:
//   show              print role/settings and live readings
//   role <name>       cab | boom | stick | bucket | tilt
//   net <0-255>       machine id (must match the controller)
//   chan <1-13>       WiFi channel (must match the controller)
//   tau <seconds>     filter time constant when still (default 0.20)
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include <Protocol.h>
#include <TiltSensor.h>

using namespace grade;

#ifndef LED_PIN
#define LED_PIN 2
#endif
#ifndef BATTERY_ADC_PIN
#define BATTERY_ADC_PIN -1      // e.g. 34 with a divider to measure the bucket node battery
#endif
#ifndef BATTERY_DIVIDER
#define BATTERY_DIVIDER 2.0f    // Vbat = Vadc * divider
#endif
#ifndef SEND_HZ
#define SEND_HZ 25
#endif

static Preferences prefs;
static TiltSensor* sensor = nullptr;
static uint8_t role = ROLE_NONE, netId = 1, channel = 6;
static float tauStill = 0.20f, tauMove = 0.05f;
static const uint8_t kBroadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static float filt[3] = {0, 0, 1};
static TiltSample lastRaw;
static bool haveSample = false, still = false, sensorOk = false;
static uint32_t seq = 0, lastSampleUs = 0, lastSendMs = 0, lastShowMs = 0;
static bool streaming = false;

static uint8_t parseRole(const String& s) {
  for (uint8_t r = ROLE_CAB; r < ROLE_COUNT; r++)
    if (s.equalsIgnoreCase(roleName(r))) return r;
  return ROLE_NONE;
}

static void startRadio() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, kBroadcast, 6);
  peer.channel = channel;
  peer.encrypt = false;
  peer.ifidx = WIFI_IF_STA;
  esp_now_add_peer(&peer);
}

static void printStatus() {
  Serial.printf("role=%s net=%u chan=%u sensor=%s ok=%d tau=%.2f\n", roleName(role), netId, channel,
                sensor ? sensor->name() : "none", sensorOk, tauStill);
  Serial.printf("up(g) x=%+.4f y=%+.4f z=%+.4f  |g|=%.4f  still=%d  temp=%.1fC\n", filt[0], filt[1], filt[2],
                sqrtf(lastRaw.up[0] * lastRaw.up[0] + lastRaw.up[1] * lastRaw.up[1] + lastRaw.up[2] * lastRaw.up[2]),
                still, lastRaw.tempC);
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
    if (cmd == "role") {
      uint8_t r = parseRole(arg);
      if (r == ROLE_NONE) Serial.println("roles: cab boom stick bucket tilt");
      else { role = r; prefs.putUChar("role", role); Serial.printf("role set: %s\n", roleName(role)); }
    } else if (cmd == "net") {
      netId = (uint8_t)arg.toInt(); prefs.putUChar("net", netId); Serial.printf("net id: %u\n", netId);
    } else if (cmd == "chan") {
      int ch = arg.toInt();
      if (ch >= 1 && ch <= 13) {
        channel = ch; prefs.putUChar("chan", channel);
        Serial.println("channel saved, restarting"); delay(100); ESP.restart();
      }
    } else if (cmd == "tau") {
      float t = arg.toFloat();
      if (t > 0.01f && t < 5) { tauStill = t; prefs.putFloat("tau", t); }
    } else if (cmd == "stream") {
      streaming = !streaming;
    } else {
      printStatus();
    }
    line = "";
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  prefs.begin("node", false);
  role = prefs.getUChar("role", ROLE_NONE);
#ifdef NODE_ROLE
  if (role == ROLE_NONE) role = NODE_ROLE;
#endif
  netId = prefs.getUChar("net", 1);
  channel = prefs.getUChar("chan", 6);
  tauStill = prefs.getFloat("tau", 0.20f);

  sensor = createTiltSensor();
  for (int i = 0; i < 5 && !(sensorOk = sensor->begin()); i++) delay(200);
  Serial.printf("\nExcavator grade node - %s %s\n", sensor->name(), sensorOk ? "OK" : "NOT FOUND");
  if (role == ROLE_NONE) Serial.println("Role not set! Type e.g.:  role boom");
  startRadio();
  printStatus();
}

void loop() {
  handleSerial();

  TiltSample s;
  if (sensorOk && sensor->poll(s)) {
    uint32_t now = micros();
    float dt = haveSample ? (now - lastSampleUs) * 1e-6f : 1.0f;
    lastSampleUs = now;
    float gyroMag = sqrtf(s.gyro[0] * s.gyro[0] + s.gyro[1] * s.gyro[1] + s.gyro[2] * s.gyro[2]);
    still = s.hasGyro ? gyroMag < 0.03f : true;
    // Heavier smoothing when still (readings you grade from), lighter while moving.
    float tau = (s.hasGyro && !still) ? tauMove : tauStill;
    float a = haveSample ? dt / (tau + dt) : 1.0f;
    for (int i = 0; i < 3; i++) filt[i] += a * (s.up[i] - filt[i]);
    lastRaw = s;
    haveSample = true;
  }

  uint32_t ms = millis();
  if (haveSample && role != ROLE_NONE && ms - lastSendMs >= 1000 / SEND_HZ) {
    lastSendMs = ms;
    SensorPacket p = {};
    p.netId = netId;
    p.role = role;
    p.sensorType = sensor->type();
    p.flags = (sensorOk ? PF_SENSOR_OK : PF_SENSOR_FAULT) | (lastRaw.hasGyro ? PF_HAS_GYRO : 0) | (still ? PF_STILL : 0);
    p.seq = seq++;
    float n = sqrtf(filt[0] * filt[0] + filt[1] * filt[1] + filt[2] * filt[2]);
    for (int i = 0; i < 3; i++) {
      p.up[i] = n > 0.1f ? filt[i] / n : 0;
      p.gyro[i] = lastRaw.gyro[i];
    }
    p.tempC = lastRaw.tempC;
#if BATTERY_ADC_PIN >= 0
    p.batteryV = analogReadMilliVolts(BATTERY_ADC_PIN) * 0.001f * BATTERY_DIVIDER;
#endif
    sealPacket(p);
    esp_now_send(kBroadcast, reinterpret_cast<uint8_t*>(&p), sizeof(p));
    digitalWrite(LED_PIN, (seq & 0x0F) == 0);  // short blink ~1.5 Hz = sending
  }

  if (streaming && ms - lastShowMs > 250) {
    lastShowMs = ms;
    printStatus();
  }
  static uint32_t lastRetryMs = 0;
  if (!sensorOk && ms - lastRetryMs > 2000) {  // retry a missing / unplugged sensor
    lastRetryMs = ms;
    sensorOk = sensor->begin();
  }
}
