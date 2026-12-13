#include "Ntrip.h"
#include <WiFi.h>
#include <base64.h>
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"

namespace ntrip {

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static NtripSettings cfg;
static uint32_t cfgGen = 0;
static char gga[128] = "";
static StreamBufferHandle_t sb = nullptr;
static volatile const char* st = "off";
static volatile uint32_t total = 0, lastData = 0;

void configure(const NtripSettings& s) {
  portENTER_CRITICAL(&mux);
  cfg = s;
  cfgGen++;
  portEXIT_CRITICAL(&mux);
}

void setGga(const char* s) {
  portENTER_CRITICAL(&mux);
  strlcpy(gga, s, sizeof(gga));
  portEXIT_CRITICAL(&mux);
}

size_t readCorrections(uint8_t* buf, size_t cap) { return sb ? xStreamBufferReceive(sb, buf, cap, 0) : 0; }
const char* state() { return (const char*)st; }
uint32_t bytes() { return total; }
uint32_t msSinceData() { return lastData ? millis() - lastData : 0xFFFFFFFF; }

static bool readLine(WiFiClient& c, String& line, uint32_t timeoutMs) {
  line = "";
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    while (c.available()) {
      char ch = c.read();
      if (ch == '\n') return true;
      if (ch != '\r' && line.length() < 200) line += ch;
    }
    if (!c.connected()) return line.length() > 0;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  return false;
}

static void task(void*) {
  WiFiClient client;
  uint32_t myGen = 0, nextTry = 0, lastGga = 0, backoff = 2000;
  bool streaming = false;
  NtripSettings s;
  uint8_t buf[512];

  for (;;) {
    portENTER_CRITICAL(&mux);
    bool changed = myGen != cfgGen;
    if (changed) {
      s = cfg;
      myGen = cfgGen;
    }
    portEXIT_CRITICAL(&mux);
    if (changed) {
      client.stop();
      streaming = false;
      nextTry = 0;
      backoff = 2000;
    }

    if (!s.enabled || !s.host[0] || !s.mount[0]) {
      st = "off";
      if (client.connected()) client.stop();
      vTaskDelay(pdMS_TO_TICKS(300));
      continue;
    }
    if (WiFi.status() != WL_CONNECTED) {
      st = "waiting for hotspot WiFi";
      streaming = false;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    if (!streaming) {
      if (millis() < nextTry) {
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
      st = "connecting";
      client.stop();
      if (!client.connect(s.host, s.port, 5000)) {
        st = "caster unreachable";
      } else {
        String req = String("GET /") + s.mount + " HTTP/1.0\r\n" + "User-Agent: NTRIP ExcavatorGrade/1.0\r\n" +
                     "Accept: */*\r\n";
        if (s.user[0]) req += "Authorization: Basic " + base64::encode(String(s.user) + ":" + s.pass) + "\r\n";
        req += "Connection: close\r\n\r\n";
        client.print(req);
        String line;
        if (!readLine(client, line, 6000)) {
          st = "no reply from caster";
        } else if (line.indexOf(" 200") >= 0) {
          if (line.startsWith("HTTP")) {  // skip HTTP headers
            String h;
            while (readLine(client, h, 2000) && h.length()) {
            }
          }
          streaming = true;
          lastData = millis();
          lastGga = 0;
          backoff = 2000;
          st = "connected";
        } else if (line.indexOf("401") >= 0) {
          st = "bad user/password";
        } else if (line.indexOf("SOURCETABLE") >= 0) {
          st = "mountpoint not found";
        } else {
          st = "caster refused";
        }
      }
      if (!streaming) {
        client.stop();
        nextTry = millis() + backoff;
        if (backoff < 30000) backoff *= 2;
      }
      continue;
    }

    // Streaming
    if (!client.connected()) {
      streaming = false;
      st = "disconnected";
      nextTry = millis() + 2000;
      continue;
    }
    int n = client.available();
    if (n > 0) {
      n = client.read(buf, n > (int)sizeof(buf) ? sizeof(buf) : n);
      if (n > 0) {
        xStreamBufferSend(sb, buf, n, 0);
        total += n;
        lastData = millis();
        st = "receiving";
      }
    } else if (millis() - lastData > 15000) {
      st = "no data from caster";
      streaming = false;
      client.stop();
      nextTry = millis() + 2000;
      continue;
    }
    if (s.sendGga && (lastGga == 0 || millis() - lastGga > 10000)) {
      char g[128];
      portENTER_CRITICAL(&mux);
      strlcpy(g, gga, sizeof(g));
      portEXIT_CRITICAL(&mux);
      if (g[0]) {
        client.print(g);
        lastGga = millis();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(n > 0 ? 1 : 10));
  }
}

void start() {
  if (sb) return;
  sb = xStreamBufferCreate(8192, 1);
  xTaskCreatePinnedToCore(task, "ntrip", 8192, nullptr, 1, nullptr, 0);
}

}  // namespace ntrip
