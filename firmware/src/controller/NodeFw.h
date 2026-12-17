// Node firmware update over CAN, controller side (protocol: lib/GradeCore/src/FwUpdate.h).
//
//   1. Tablet uploads a node .bin (POST /fwnode). It is checked (ESP image,
//      chip, GRADE_NODE_FW build tag) and stored in the controller's spare OTA
//      slot (the controller's own firmware is not touched).
//   2. "Update" on a node (or "Update all"): the image goes out over CAN, one
//      node at a time. Each node checks it again, writes it and restarts.
//
// Included once from main.cpp, after `can` and `http` are defined.
#pragma once
#include <FwUpdate.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

namespace nodefw {

static const esp_partition_t* part = nullptr;
static uint32_t imgSize = 0, imgCrc = 0, erasedTo = 0;
static uint16_t imgChip = fw::CHIP_UNKNOWN;
static bool imgReady = false, uploading = false;
static char imgTag[24] = "";
static String uploadErr;
static fw::TagScanner tag;
static fw::Sender sender;
static uint8_t queue[ROLE_COUNT];
static uint8_t qLen = 0, qPos = 0;
static bool allMode = false;
static String result[ROLE_COUNT];  // last outcome per role, shown on the tablet

static bool txFrame(void*, uint32_t id, const uint8_t* d, uint8_t len) { return can.trySend(id, d, len); }
static bool readImg(void*, uint32_t off, uint8_t* d, uint32_t len) {
  return part && esp_partition_read(part, off, d, len) == ESP_OK;
}

// ---- upload ------------------------------------------------------------------
static void uploadFail(const char* why) {
  uploading = false;
  imgReady = false;
  uploadErr = why;
}

static void onUploadChunk() {
  HTTPUpload& u = http.upload();
  if (u.status == UPLOAD_FILE_START) {
    imgReady = false;
    uploadErr = "";
    imgSize = imgCrc = erasedTo = 0;
    imgTag[0] = 0;
    tag.reset();
    if (sender.active()) return uploadFail("an update is running");
    part = esp_ota_get_next_update_partition(nullptr);
    if (!part) return uploadFail("no spare flash slot on the controller");
    uploading = true;
  } else if (u.status == UPLOAD_FILE_WRITE && uploading) {
    if (imgSize == 0) {
      imgChip = fw::imageChip(u.buf, u.currentSize);
      if (imgChip == fw::CHIP_UNKNOWN) return uploadFail("not an ESP32 firmware .bin (use firmware.bin, not the merged/factory file)");
    }
    if (imgSize + u.currentSize > part->size) return uploadFail("file too big");
    while (erasedTo < imgSize + u.currentSize) {
      if (esp_partition_erase_range(part, erasedTo, 4096) != ESP_OK) return uploadFail("flash erase failed");
      erasedTo += 4096;
    }
    if (esp_partition_write(part, imgSize, u.buf, u.currentSize) != ESP_OK) return uploadFail("flash write failed");
    tag.feed(u.buf, u.currentSize);
    imgCrc = fw::crc32Update(imgCrc, u.buf, u.currentSize);
    imgSize += u.currentSize;
  } else if (u.status == UPLOAD_FILE_END && uploading) {
    uploading = false;
    if (!tag.found()) return uploadFail("not a node firmware (no GRADE_NODE_FW tag): pick the node .bin, not the controller's");
    strlcpy(imgTag, tag.text(), sizeof(imgTag));
    imgReady = true;
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    uploadFail("upload interrupted");
  }
}

static void onUploadDone() {
  JsonDocument d;
  d["ok"] = imgReady;
  d["msg"] = imgReady ? String("Node firmware loaded: ") + imgTag + ", " + fw::chipName(imgChip) + ", " +
                            String(imgSize / 1024) + " kB"
                      : uploadErr;
  String s;
  serializeJson(d, s);
  http.send(200, "application/json", s);
}

// ---- sending -------------------------------------------------------------------
static void startNext(uint32_t now) {
  while (qPos < qLen) {
    uint8_t r = queue[qPos++];
    if (sender.start(r, imgChip, imgSize, imgCrc, now)) {
      result[r] = "updating";
      return;
    }
  }
  allMode = false;
}

// role = ROLE_NONE: every node heard on CAN in the last few seconds.
static const char* start(uint8_t role, const NodeInfo* nodesCopy, uint32_t now) {
  if (!imgReady) return "Load a node firmware file first";
  if (sender.active()) return "An update is already running";
  if (!can.running()) return "CAN bus not running";
  qLen = qPos = 0;
  allMode = role == ROLE_NONE;
  for (int r = ROLE_CAB; r < ROLE_COUNT; r++) {
    if (role != ROLE_NONE && r != role) continue;
    if (allMode && !(nodesCopy[r].link == 1 && nodesCopy[r].rxMs && now - nodesCopy[r].rxMs < 3000)) continue;
    queue[qLen++] = (uint8_t)r;
    result[r] = allMode ? "waiting" : "";
  }
  if (!qLen) return "No CAN nodes on the bus";
  startNext(now);
  return nullptr;
}

static void abortAll(uint32_t now) {
  sender.abort(now);
  for (int i = qPos; i < qLen; i++) result[queue[i]] = "not started";
  qPos = qLen;
  allMode = false;
}

static void begin() {
  sender.sendFrame = txFrame;
  sender.readImage = readImg;
  http.on("/fwnode", HTTP_POST, onUploadDone, onUploadChunk);
}

// pollCan(): every frame on a FW_REPLY id comes here.
static bool isReply(uint32_t id) { return id >= kCanBaseId && ((id - kCanBaseId) & 7) == fw::CAN_FW_REPLY; }
static void onReply(uint32_t id, const uint8_t* d, uint8_t len) {
  uint8_t role = (uint8_t)((id - kCanBaseId) >> 3);
  if (sender.active() && role == sender.role()) sender.onReply(d, len, millis());
}

static void poll() {
  if (!sender.active() && sender.state() == fw::Sender::IDLE) return;
  uint32_t now = millis();
  bool was = sender.active();
  sender.poll(now);
  if (was && !sender.active()) {  // finished, one way or the other
    uint8_t r = sender.role();
    if (sender.state() == fw::Sender::DONE) {
      result[r] = "updated";
    } else {
      result[r] = String("failed: ") + sender.message();
      if (allMode && sender.nodeVersion() == 0 && sender.percent() == 0 && !strncmp(sender.message(), "no answer", 9))
        result[r] = "no answer (normal if this sensor is the 2nd/3rd sensor of another node's box)";
    }
    startNext(now);
  }
}

static void toJson(JsonObject o) {
  if (imgReady) {
    o["img"] = String(imgTag) + ", " + fw::chipName(imgChip) + ", " + String(imgSize / 1024) + " kB";
  }
  if (uploading) o["upl"] = true;
  if (sender.active()) {
    o["role"] = roleName(sender.role());
    o["pct"] = sender.percent();
    o["msg"] = sender.message();
    o["n"] = qLen > 1 ? String(qPos) + "/" + String(qLen) : String("");
  }
  JsonObject res = o["res"].to<JsonObject>();
  for (int r = ROLE_CAB; r < ROLE_COUNT; r++)
    if (result[r].length()) res[roleName(r)] = result[r];
}

}  // namespace nodefw
