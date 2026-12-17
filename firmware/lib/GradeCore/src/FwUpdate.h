// Node firmware update over the CAN bus.
//
// The controller holds a node .bin (uploaded from the tablet) and sends it to
// one node at a time; the node writes it into its spare OTA slot and restarts.
// Plain C++ (no Arduino) so both ends run in the native unit test.
//
// Ids (per target node, by the node's slot-1 role):
//   canId(role, CAN_FW_CMD)   controller -> node   [op, ...]
//   canId(role, CAN_FW_DATA)  controller -> node   [frame#, 7 data bytes]
//   canId(role, CAN_FW_REPLY) node -> controller   [0x80|op, err, ...]
//
// Commands (byte 0 = op):
//   PING                     -> [0x81, 0, chip u16, fwVersion, state]
//   BEGIN chip u16, size u32 -> [0x82, err]          (node opens its OTA slot)
//   BLOCK idx u16, len u16, crc16 u16, followed by ceil(len/7) DATA frames
//                            -> [0x83, err, idx u16] once all frames are in
//   CHECK idx u16            -> [0x83, err, idx u16]  sent after the last DATA frame:
//                               OK if the block is in, E_MISSING if frames were lost
//   END crc32 u32            -> [0x84, err]          (node restarts ~1 s later)
//   ABORT                    -> [0x85, 0]
//
// Stop-and-wait per block (448 bytes). A block that is sent again (lost ACK)
// is ACKed again without writing it twice. The node gives up after 10 s of
// silence. The image must carry the node's build tag ("GRADE_NODE_FW/<variant>/")
// so a controller image, or a node image for other hardware, is refused.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "Protocol.h"

namespace grade {
namespace fw {

enum : uint8_t { CAN_FW_CMD = 5, CAN_FW_DATA = 6, CAN_FW_REPLY = 7 };
enum Op : uint8_t { OP_PING = 1, OP_BEGIN = 2, OP_BLOCK = 3, OP_END = 4, OP_ABORT = 5, OP_CHECK = 6 };
enum Err : uint8_t {
  E_OK = 0,
  E_STATE = 1,    // command not expected now (e.g. BLOCK without BEGIN)
  E_SIZE = 2,     // image too big / wrong length
  E_CHIP = 3,     // image is for another chip (ESP32 vs ESP32-C3)
  E_FLASH = 4,    // OTA slot could not be opened / written / finished
  E_CRC = 5,      // block or image checksum wrong
  E_ORDER = 6,    // block out of order
  E_IMAGE = 7,    // not an image for this node (build tag missing or other variant)
  E_MISSING = 8,  // CHECK: block not complete (frames lost), send it again
};
inline const char* errName(uint8_t e) {
  switch (e) {
    case E_OK: return "ok";
    case E_STATE: return "unexpected command";
    case E_SIZE: return "image size";
    case E_CHIP: return "image is for another chip";
    case E_FLASH: return "flash write failed";
    case E_CRC: return "checksum error";
    case E_ORDER: return "block out of order";
    case E_IMAGE: return "not a firmware for this node";
    case E_MISSING: return "frames lost";
    default: return "error";
  }
}

constexpr uint16_t kFramesPerBlock = 64;
constexpr uint16_t kBlockBytes = kFramesPerBlock * 7;  // 448
constexpr uint32_t kNodeIdleAbortMs = 10000;
constexpr char kTagPrefix[] = "GRADE_NODE_FW/";

// Chip ids in the ESP image header (byte 12, u16).
enum : uint16_t { CHIP_ESP32 = 0, CHIP_ESP32S2 = 2, CHIP_ESP32C3 = 5, CHIP_ESP32S3 = 9, CHIP_UNKNOWN = 0xFFFF };
inline const char* chipName(uint16_t c) {
  switch (c) {
    case CHIP_ESP32: return "ESP32";
    case CHIP_ESP32S2: return "ESP32-S2";
    case CHIP_ESP32C3: return "ESP32-C3";
    case CHIP_ESP32S3: return "ESP32-S3";
    default: return "?";
  }
}
// First bytes of an image: magic 0xE9, chip id at 12.
inline uint16_t imageChip(const uint8_t* hdr, size_t len) {
  if (len < 14 || hdr[0] != 0xE9) return CHIP_UNKNOWN;
  return (uint16_t)(hdr[12] | (hdr[13] << 8));
}

inline uint32_t crc32Update(uint32_t crc, const uint8_t* d, size_t n) {
  crc = ~crc;
  for (size_t i = 0; i < n; i++) {
    crc ^= d[i];
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

inline void putU32(uint8_t* d, uint32_t v) {
  for (int i = 0; i < 4; i++) d[i] = (uint8_t)(v >> (8 * i));
}
inline uint32_t getU32(const uint8_t* d) {
  return (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
}

// Finds "<prefix>" in a byte stream fed in pieces, then captures the text after
// it up to a NUL (at most 23 chars). A bare "<prefix>" (nothing after it) is
// skipped: every image that includes this header holds kTagPrefix on its own. The prefix must not overlap itself
// (true for "GRADE_NODE_FW/...").
class TagScanner {
 public:
  explicit TagScanner(const char* prefix = kTagPrefix) { reset(prefix); }
  void reset(const char* prefix) {
    prefix_ = prefix;
    plen_ = strlen(prefix);
    reset();
  }
  void reset() {
    m_ = 0;
    found_ = capturing_ = false;
    n_ = 0;
    text_[0] = 0;
  }
  void feed(const uint8_t* d, size_t len) {
    for (size_t i = 0; i < len && !found_; i++) {
      char c = (char)d[i];
      if (capturing_) {
        if (c == 0 || n_ >= sizeof(text_) - 1 || (uint8_t)c < 0x20 || (uint8_t)c > 0x7E) {
          text_[n_] = 0;
          // Skip the bare prefix, and "variant/" with no version (the match string a
          // node build holds besides its full tag): keep looking.
          if (n_ > 0 && text_[n_ - 1] != '/') found_ = true;
          else capturing_ = false, m_ = 0, n_ = 0;
        } else {
          text_[n_++] = c;
        }
        continue;
      }
      if (c == prefix_[m_]) {
        if (++m_ == plen_) capturing_ = true;
      } else {
        m_ = (c == prefix_[0]) ? 1 : 0;
      }
    }
  }
  bool found() const { return found_; }
  bool matchedPrefix() const { return capturing_ || found_; }
  const char* text() const { return text_; }  // what followed the prefix

 private:
  const char* prefix_;
  size_t plen_, m_ = 0, n_ = 0;
  bool found_ = false, capturing_ = false;
  char text_[24];
};

// ---------------------------------------------------------------------------
// Node side.
// ---------------------------------------------------------------------------
struct FlashSink {  // the node's OTA slot (Arduino Update library on the ESP32)
  virtual bool begin(uint32_t size) = 0;
  virtual bool write(const uint8_t* d, size_t len) = 0;
  virtual bool end() = 0;  // finish + validate + make it the boot image
  virtual void abort() = 0;
  virtual ~FlashSink() {}
};

class Receiver {
 public:
  enum State : uint8_t { IDLE = 0, RECEIVING = 1, DONE = 2 };

  // tag: the node's own build tag WITHOUT the version, e.g. "GRADE_NODE_FW/scl3300-c3/"
  Receiver(FlashSink& sink, uint16_t chip, uint8_t fwVersion, const char* tag, uint32_t maxSize)
      : sink_(sink), chip_(chip), ver_(fwVersion), maxSize_(maxSize), tag_(tag) {}

  // Reply frames go out through this (set by the owner).
  void (*sendReply)(void* ctx, const uint8_t* d, uint8_t len) = nullptr;
  void* ctx = nullptr;

  State state() const { return state_; }
  bool busy() const { return state_ != IDLE; }
  uint32_t received() const { return written_; }
  uint32_t size() const { return size_; }
  // Set when the new image is in and verified: restart at this millis().
  bool restartDue(uint32_t now) const { return state_ == DONE && (int32_t)(now - restartAt_) >= 0; }

  void onCmd(const uint8_t* d, uint8_t len, uint32_t now) {
    if (len < 1) return;
    lastMs_ = now;
    switch (d[0]) {
      case OP_PING: {
        uint8_t r[6] = {0x80 | OP_PING, E_OK, 0, 0, ver_, state_};
        putU16(r + 2, chip_);
        reply(r, 6);
        break;
      }
      case OP_BEGIN: {
        if (len < 7) return reply2(OP_BEGIN, E_STATE);
        uint16_t chip = getU16(d + 1);
        uint32_t size = getU32(d + 3);
        if (state_ == DONE) return reply2(OP_BEGIN, E_STATE);
        // Same BEGIN again (lost ACK) before any data: just ACK.
        if (state_ == RECEIVING && size == size_ && nextBlock_ == 0) return reply2(OP_BEGIN, E_OK);
        if (state_ == RECEIVING) sink_.abort();
        state_ = IDLE;
        if (chip != chip_) return reply2(OP_BEGIN, E_CHIP);
        if (size < 1024 || size > maxSize_) return reply2(OP_BEGIN, E_SIZE);
        if (!sink_.begin(size)) return reply2(OP_BEGIN, E_FLASH);
        state_ = RECEIVING;
        size_ = size;
        written_ = 0;
        nextBlock_ = 0;
        crc_ = 0;
        tag_.reset();
        blockIdx_ = 0xFFFF;
        reply2(OP_BEGIN, E_OK);
        break;
      }
      case OP_BLOCK: {
        if (len < 7) return;
        if (state_ != RECEIVING) return replyBlock(E_STATE, getU16(d + 1));
        blockIdx_ = getU16(d + 1);
        blockLen_ = getU16(d + 3);
        blockCrc_ = getU16(d + 5);
        if (blockLen_ == 0 || blockLen_ > kBlockBytes) {
          blockIdx_ = 0xFFFF;
          return replyBlock(E_SIZE, getU16(d + 1));
        }
        blockFrames_ = (uint8_t)((blockLen_ + 6) / 7);
        have_ = 0;
        break;
      }
      case OP_CHECK: {
        if (len < 3) return;
        uint16_t idx = getU16(d + 1);
        if (state_ != RECEIVING) return replyBlock(E_STATE, idx);
        if (idx + 1 == nextBlock_) return replyBlock(E_OK, idx);  // in (its ACK may have been lost)
        return replyBlock(E_MISSING, idx);
      }
      case OP_END: {
        if (state_ == DONE) return reply2(OP_END, E_OK);  // lost ACK: say it again
        if (state_ != RECEIVING || len < 5) return reply2(OP_END, E_STATE);
        uint8_t e = E_OK;
        if (written_ != size_) e = E_SIZE;
        else if (getU32(d + 1) != crc_) e = E_CRC;
        else if (!tag_.matchedPrefix()) e = E_IMAGE;
        if (e != E_OK) {
          sink_.abort();
          state_ = IDLE;
          return reply2(OP_END, e);
        }
        if (!sink_.end()) {
          state_ = IDLE;
          return reply2(OP_END, E_FLASH);
        }
        state_ = DONE;
        restartAt_ = now + 1000;  // time to repeat the ACK if it gets lost
        reply2(OP_END, E_OK);
        break;
      }
      case OP_ABORT:
        if (state_ == RECEIVING) sink_.abort();
        if (state_ != DONE) state_ = IDLE;
        reply2(OP_ABORT, E_OK);
        break;
    }
  }

  void onData(const uint8_t* d, uint8_t len, uint32_t now) {
    if (state_ != RECEIVING || blockIdx_ == 0xFFFF || len < 2) return;
    lastMs_ = now;
    uint8_t f = d[0];
    if (f >= blockFrames_) return;
    uint16_t off = (uint16_t)f * 7;
    uint16_t n = (uint16_t)(len - 1);
    if (n > 7) n = 7;
    if (off + n > blockLen_) n = (uint16_t)(blockLen_ - off);
    memcpy(buf_ + off, d + 1, n);
    have_ |= (uint64_t)1 << f;
    uint64_t all = blockFrames_ >= 64 ? ~(uint64_t)0 : (((uint64_t)1 << blockFrames_) - 1);
    if (have_ != all) return;

    uint16_t idx = blockIdx_;
    blockIdx_ = 0xFFFF;  // block consumed; further frames ignored until the next BLOCK
    if (crc16(buf_, blockLen_) != blockCrc_) return replyBlock(E_CRC, idx);
    if (idx + 1 == nextBlock_) return replyBlock(E_OK, idx);  // repeat of the last block
    if (idx != nextBlock_) return replyBlock(E_ORDER, idx);
    if (written_ + blockLen_ > size_) return replyBlock(E_SIZE, idx);
    if (idx == 0) {
      uint16_t c = imageChip(buf_, blockLen_);
      if (c != chip_) {
        sink_.abort();
        state_ = IDLE;
        return replyBlock(c == CHIP_UNKNOWN ? E_IMAGE : E_CHIP, idx);
      }
    }
    if (!sink_.write(buf_, blockLen_)) {
      sink_.abort();
      state_ = IDLE;
      return replyBlock(E_FLASH, idx);
    }
    tag_.feed(buf_, blockLen_);
    crc_ = crc32Update(crc_, buf_, blockLen_);
    written_ += blockLen_;
    nextBlock_++;
    replyBlock(E_OK, idx);
  }

  void poll(uint32_t now) {
    if (state_ == RECEIVING && now - lastMs_ > kNodeIdleAbortMs) {
      sink_.abort();
      state_ = IDLE;
    }
  }

 private:
  void reply(const uint8_t* d, uint8_t n) {
    if (sendReply) sendReply(ctx, d, n);
  }
  void reply2(uint8_t op, uint8_t err) {
    uint8_t r[2] = {(uint8_t)(0x80 | op), err};
    reply(r, 2);
  }
  void replyBlock(uint8_t err, uint16_t idx) {
    uint8_t r[4] = {0x80 | OP_BLOCK, err, 0, 0};
    putU16(r + 2, idx);
    reply(r, 4);
  }

  FlashSink& sink_;
  uint16_t chip_;
  uint8_t ver_;
  uint32_t maxSize_;
  TagScanner tag_;
  State state_ = IDLE;
  uint32_t size_ = 0, written_ = 0, crc_ = 0, lastMs_ = 0, restartAt_ = 0;
  uint16_t nextBlock_ = 0, blockIdx_ = 0xFFFF, blockLen_ = 0, blockCrc_ = 0;
  uint8_t blockFrames_ = 0;
  uint64_t have_ = 0;
  uint8_t buf_[kBlockBytes];
};

// ---------------------------------------------------------------------------
// Controller side: sends one image to one node. Call poll() every loop and
// onReply() for every frame on canId(role, CAN_FW_REPLY).
// ---------------------------------------------------------------------------
class Sender {
 public:
  enum State : uint8_t { IDLE = 0, PING, BEGIN, BLOCK, END, DONE, FAILED };

  // Hooks supplied by the owner.
  bool (*sendFrame)(void* ctx, uint32_t id, const uint8_t* d, uint8_t len) = nullptr;  // false = TX queue full
  bool (*readImage)(void* ctx, uint32_t offset, uint8_t* d, uint32_t len) = nullptr;
  void* ctx = nullptr;

  uint32_t blockTimeoutMs = 700, beginTimeoutMs = 3000, endTimeoutMs = 5000, pingTimeoutMs = 600;
  uint8_t maxRetries = 12;

  bool start(uint8_t role, uint16_t chip, uint32_t size, uint32_t crc, uint32_t now) {
    if (active() || size == 0) return false;
    role_ = role;
    chip_ = chip;
    size_ = size;
    crc_ = crc;
    blocks_ = (uint16_t)((size + kBlockBytes - 1) / kBlockBytes);
    block_ = 0;
    retries_ = 0;
    nodeVer_ = 0;
    err_ = E_OK;
    resends_ = 0;
    msg_ = "asking node";
    enter(PING, now);
    return true;
  }
  void abort(uint32_t now) {
    if (!active()) return;
    uint8_t c[1] = {OP_ABORT};
    tx(CAN_FW_CMD, c, 1);
    fail("stopped", E_OK, now);
  }

  bool active() const { return state_ != IDLE && state_ != DONE && state_ != FAILED; }
  State state() const { return state_; }
  uint8_t role() const { return role_; }
  uint8_t error() const { return err_; }
  uint8_t nodeVersion() const { return nodeVer_; }  // from the PING reply (old firmware)
  uint32_t resends() const { return resends_; }
  const char* message() const { return msg_; }
  // 0..100
  int percent() const {
    if (state_ == DONE) return 100;
    if (blocks_ == 0) return 0;
    return (int)((uint32_t)block_ * 100 / blocks_);
  }

  void poll(uint32_t now) {
    if (!active()) return;
    // Frames that did not fit in the TX queue last time.
    if (pending_) {
      while (nextFrame_ < frames_) {
        uint8_t d[8];
        d[0] = (uint8_t)nextFrame_;
        uint16_t off = (uint16_t)nextFrame_ * 7;
        uint8_t n = (uint8_t)((blockLen_ - off) > 7 ? 7 : (blockLen_ - off));
        memcpy(d + 1, buf_ + off, n);
        if (!tx(CAN_FW_DATA, d, (uint8_t)(n + 1))) return;  // queue full: carry on next poll
        nextFrame_++;
      }
      uint8_t c[3] = {OP_CHECK};
      putU16(c + 1, block_);
      if (!tx(CAN_FW_CMD, c, 3)) return;
      pending_ = false;
      sentAt_ = now;  // time out from the last frame queued
    }
    if (now - sentAt_ < timeout()) return;
    if (++retries_ > (state_ == PING ? 3 : maxRetries)) {
      if (state_ == PING) return fail("no answer: node not on the bus, or its firmware is older than v4 (flash it once over USB)", E_OK, now);
      return fail("no answer from node", E_OK, now);
    }
    resends_++;
    resend(now);
  }

  void onReply(const uint8_t* d, uint8_t len, uint32_t now) {
    if (!active() || len < 2 || !(d[0] & 0x80)) return;
    uint8_t op = d[0] & 0x7F, e = d[1];
    switch (state_) {
      case PING:
        if (op != OP_PING || len < 5) return;
        nodeVer_ = d[4];
        if (getU16(d + 2) != chip_) return fail("image is for another chip than this node", E_CHIP, now);
        msg_ = "starting";
        enter(BEGIN, now);
        break;
      case BEGIN:
        if (op != OP_BEGIN) return;
        if (e != E_OK) return fail(errName(e), e, now);
        msg_ = "sending";
        enter(BLOCK, now);
        break;
      case BLOCK: {
        if (op != OP_BLOCK || len < 4 || getU16(d + 2) != block_) return;
        if (e == E_MISSING && pending_) return;  // answer to an older CHECK
        if (e == E_CRC || e == E_MISSING) {  // lost / garbled on the wire: send it again now
          resends_++;
          if (++retries_ > maxRetries) return fail(errName(e), e, now);
          return resend(now);
        }
        if (e != E_OK) return fail(errName(e), e, now);
        block_++;
        if (block_ >= blocks_) {
          msg_ = "checking image";
          enter(END, now);
        } else {
          enter(BLOCK, now);
        }
        break;
      }
      case END:
        if (op != OP_END) return;
        if (e != E_OK) return fail(errName(e), e, now);
        state_ = DONE;
        msg_ = "done, node restarting";
        break;
      default:
        break;
    }
  }

 private:
  uint32_t timeout() const {
    switch (state_) {
      case PING: return pingTimeoutMs;
      case BEGIN: return beginTimeoutMs;
      case END: return endTimeoutMs;
      default: return blockTimeoutMs;
    }
  }
  bool tx(uint8_t msg, const uint8_t* d, uint8_t len) {
    return sendFrame && sendFrame(ctx, canId(role_, msg), d, len);
  }
  void enter(State s, uint32_t now) {
    state_ = s;
    retries_ = 0;
    resend(now);
  }
  void resend(uint32_t now) {
    sentAt_ = now;
    pending_ = false;
    uint8_t c[8] = {0};
    switch (state_) {
      case PING:
        c[0] = OP_PING;
        tx(CAN_FW_CMD, c, 1);
        break;
      case BEGIN:
        c[0] = OP_BEGIN;
        putU16(c + 1, chip_);
        putU32(c + 3, size_);
        tx(CAN_FW_CMD, c, 7);
        break;
      case BLOCK: {
        uint32_t off = (uint32_t)block_ * kBlockBytes;
        blockLen_ = (uint16_t)((size_ - off) > kBlockBytes ? kBlockBytes : (size_ - off));
        if (!readImage || !readImage(ctx, off, buf_, blockLen_)) return fail("can't read the stored image", E_OK, now);
        c[0] = OP_BLOCK;
        putU16(c + 1, block_);
        putU16(c + 3, blockLen_);
        putU16(c + 5, crc16(buf_, blockLen_));
        if (!tx(CAN_FW_CMD, c, 7)) return;  // queue full: the timeout resends it
        frames_ = (uint16_t)((blockLen_ + 6) / 7);
        nextFrame_ = 0;
        pending_ = true;
        poll(now);
        break;
      }
      case END:
        c[0] = OP_END;
        putU32(c + 1, crc_);
        tx(CAN_FW_CMD, c, 5);
        break;
      default:
        break;
    }
  }
  void fail(const char* m, uint8_t e, uint32_t) {
    state_ = FAILED;
    err_ = e;
    msg_ = m;
    pending_ = false;
  }

  State state_ = IDLE;
  uint8_t role_ = 0, retries_ = 0, nodeVer_ = 0, err_ = 0;
  uint16_t chip_ = 0, blocks_ = 0, block_ = 0, blockLen_ = 0, frames_ = 0, nextFrame_ = 0;
  uint32_t size_ = 0, crc_ = 0, sentAt_ = 0, resends_ = 0;
  bool pending_ = false;
  const char* msg_ = "";
  uint8_t buf_[kBlockBytes];
};

}  // namespace fw
}  // namespace grade
