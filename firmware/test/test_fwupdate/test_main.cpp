// Firmware update over CAN: controller Sender <-> node Receiver on a simulated
// bus with lost frames.   pio test -e native
#include <unity.h>
#include <FwUpdate.h>
#include <vector>
#include <deque>
#include <stdlib.h>

using namespace grade;
using namespace grade::fw;

void setUp() {}
void tearDown() {}

static const char* kTag = "GRADE_NODE_FW/scl3300-c3/";

// A fake image: ESP header for the given chip, the bare prefix (as every build
// holds it), the full build tag, random filler.
static std::vector<uint8_t> makeImage(uint32_t size, uint16_t chip, const char* tag, unsigned seed) {
  std::vector<uint8_t> img(size);
  srand(seed);
  for (auto& b : img) b = (uint8_t)rand();
  img[0] = 0xE9;
  img[12] = (uint8_t)chip;
  img[13] = (uint8_t)(chip >> 8);
  const char* bare = kTagPrefix;
  memcpy(img.data() + 100, bare, strlen(bare) + 1);
  if (tag) memcpy(img.data() + size / 2 - 3, tag, strlen(tag) + 1);  // straddles a block edge
  return img;
}

struct MemSink : FlashSink {
  std::vector<uint8_t> data;
  uint32_t want = 0;
  bool open = false, committed = false;
  int aborts = 0;
  bool begin(uint32_t size) override { data.clear(); want = size; open = true; committed = false; return true; }
  bool write(const uint8_t* d, size_t n) override { if (!open) return false; data.insert(data.end(), d, d + n); return true; }
  bool end() override { if (!open || data.size() != want) return false; open = false; committed = true; return true; }
  void abort() override { open = false; aborts++; }
};

struct Frame { uint32_t id; uint8_t d[8]; uint8_t len; };

struct Bus {
  std::deque<Frame> down, up;  // controller->node, node->controller
  int dropEvery = 0;           // drop every Nth frame (both directions)
  int dropUpEvery = 0;         // extra: drop every Nth reply
  int count = 0, upCount = 0;
  size_t queueMax = 16;        // controller TX queue
  std::vector<uint8_t>* image = nullptr;
};

static bool sendDown(void* ctx, uint32_t id, const uint8_t* d, uint8_t len) {
  Bus* b = (Bus*)ctx;
  if (b->down.size() >= b->queueMax) return false;
  Frame f{id, {0}, len};
  memcpy(f.d, d, len);
  b->down.push_back(f);
  return true;
}
static bool readImg(void* ctx, uint32_t off, uint8_t* d, uint32_t len) {
  Bus* b = (Bus*)ctx;
  if (off + len > b->image->size()) return false;
  memcpy(d, b->image->data() + off, len);
  return true;
}
static void sendUp(void* ctx, const uint8_t* d, uint8_t len) {
  Bus* b = (Bus*)ctx;
  b->upCount++;
  if (b->dropUpEvery && b->upCount % b->dropUpEvery == 0) return;
  Frame f{canId(ROLE_STICK, CAN_FW_REPLY), {0}, len};
  memcpy(f.d, d, len);
  b->up.push_back(f);
}

// Runs a whole transfer in 1 ms steps; the bus moves ~2 frames per ms (250 kbit/s).
static Sender::State run(std::vector<uint8_t>& img, uint16_t imgChip, MemSink& sink, Receiver& rx, Bus& bus,
                         uint32_t& ms, uint32_t limitMs = 600000) {
  bus.image = &img;
  Sender tx;
  tx.sendFrame = sendDown;
  tx.readImage = readImg;
  tx.ctx = &bus;
  rx.sendReply = sendUp;
  rx.ctx = &bus;
  uint32_t crc = crc32Update(0, img.data(), img.size());
  TEST_ASSERT_TRUE(tx.start(ROLE_STICK, imgChip, (uint32_t)img.size(), crc, ms));
  for (; tx.active() && ms < limitMs; ms++) {
    for (int k = 0; k < 2 && !bus.down.empty(); k++) {
      Frame f = bus.down.front();
      bus.down.pop_front();
      bus.count++;
      if (bus.dropEvery && bus.count % bus.dropEvery == 0) continue;
      uint8_t role, msg;
      if (f.id < kCanBaseId) continue;
      role = (uint8_t)((f.id - kCanBaseId) >> 3);
      msg = (uint8_t)((f.id - kCanBaseId) & 7);
      if (role != ROLE_STICK) continue;
      if (msg == CAN_FW_CMD) rx.onCmd(f.d, f.len, ms);
      if (msg == CAN_FW_DATA) rx.onData(f.d, f.len, ms);
    }
    while (!bus.up.empty()) {
      Frame f = bus.up.front();
      bus.up.pop_front();
      tx.onReply(f.d, f.len, ms);
    }
    rx.poll(ms);
    tx.poll(ms);
  }
  if (tx.state() == Sender::FAILED) printf("  sender failed: %s\n", tx.message());
  printf("  resends %u, frames %d\n", (unsigned)tx.resends(), bus.count);
  return tx.state();
}

static void test_clean_transfer() {
  auto img = makeImage(200000, CHIP_ESP32C3, "GRADE_NODE_FW/scl3300-c3/4", 1);
  MemSink sink;
  Receiver rx(sink, CHIP_ESP32C3, 3, kTag, 0x1E0000);
  Bus bus;
  uint32_t ms = 0;
  TEST_ASSERT_EQUAL(Sender::DONE, run(img, CHIP_ESP32C3, sink, rx, bus, ms));
  TEST_ASSERT_TRUE(sink.committed);
  TEST_ASSERT_TRUE(sink.data == img);
  TEST_ASSERT_FALSE(rx.restartDue(ms));
  TEST_ASSERT_TRUE(rx.restartDue(ms + 1000));
  printf("  200 kB clean: %.1f s simulated\n", ms / 1000.0);
}

static void test_lossy_transfer() {
  auto img = makeImage(150001, CHIP_ESP32C3, "GRADE_NODE_FW/scl3300-c3/4", 2);  // odd size: short last frame
  MemSink sink;
  Receiver rx(sink, CHIP_ESP32C3, 4, kTag, 0x1E0000);
  Bus bus;
  bus.dropEvery = 97;
  bus.dropUpEvery = 13;
  uint32_t ms = 0;
  TEST_ASSERT_EQUAL(Sender::DONE, run(img, CHIP_ESP32C3, sink, rx, bus, ms));
  TEST_ASSERT_TRUE(sink.committed);
  TEST_ASSERT_TRUE(sink.data == img);  // nothing written twice despite repeats
  printf("  150 kB lossy: %.1f s simulated\n", ms / 1000.0);
}

static void test_wrong_variant_refused() {
  auto img = makeImage(50000, CHIP_ESP32C3, "GRADE_NODE_FW/bno085/4", 3);
  MemSink sink;
  Receiver rx(sink, CHIP_ESP32C3, 4, kTag, 0x1E0000);
  Bus bus;
  uint32_t ms = 0;
  TEST_ASSERT_EQUAL(Sender::FAILED, run(img, CHIP_ESP32C3, sink, rx, bus, ms));
  TEST_ASSERT_FALSE(sink.committed);
  TEST_ASSERT_FALSE(rx.busy());
}

static void test_controller_image_refused() {
  auto img = makeImage(50000, CHIP_ESP32C3, nullptr, 4);  // only the bare prefix, like a controller build
  MemSink sink;
  Receiver rx(sink, CHIP_ESP32C3, 4, kTag, 0x1E0000);
  Bus bus;
  uint32_t ms = 0;
  TEST_ASSERT_EQUAL(Sender::FAILED, run(img, CHIP_ESP32C3, sink, rx, bus, ms));
  TEST_ASSERT_FALSE(sink.committed);
}

static void test_wrong_chip_refused() {
  auto img = makeImage(50000, CHIP_ESP32, "GRADE_NODE_FW/scl3300-c3/4", 5);
  MemSink sink;
  Receiver rx(sink, CHIP_ESP32C3, 4, kTag, 0x1E0000);
  Bus bus;
  uint32_t ms = 0;
  // Sender told the right chip but the header says otherwise: node checks block 0.
  TEST_ASSERT_EQUAL(Sender::FAILED, run(img, CHIP_ESP32C3, sink, rx, bus, ms));
  TEST_ASSERT_FALSE(sink.committed);
  ms = 0;
  TEST_ASSERT_EQUAL(Sender::FAILED, run(img, CHIP_ESP32, sink, rx, bus, ms));  // PING shows the chip
}

static void test_no_node() {
  auto img = makeImage(5000, CHIP_ESP32C3, "GRADE_NODE_FW/scl3300-c3/4", 6);
  MemSink sink;
  Receiver rx(sink, CHIP_ESP32C3, 4, kTag, 0x1E0000);
  Bus bus;
  bus.dropEvery = 1;  // nothing gets through
  uint32_t ms = 0;
  TEST_ASSERT_EQUAL(Sender::FAILED, run(img, CHIP_ESP32C3, sink, rx, bus, ms));
  TEST_ASSERT_TRUE(ms < 5000);
}

static void test_node_gives_up_when_controller_goes_away() {
  MemSink sink;
  Receiver rx(sink, CHIP_ESP32C3, 4, kTag, 0x1E0000);
  uint8_t c[7] = {OP_BEGIN};
  putU16(c + 1, CHIP_ESP32C3);
  putU32(c + 3, 100000);
  rx.onCmd(c, 7, 0);
  TEST_ASSERT_TRUE(rx.busy());
  rx.poll(kNodeIdleAbortMs + 1);
  TEST_ASSERT_FALSE(rx.busy());
  TEST_ASSERT_EQUAL(1, sink.aborts);
}

static void test_tag_scanner() {
  TagScanner t;
  const char* a = "xxGRADE_NODE_F";
  const char* b = "W/\0..GRGRADE_NODE_FW/bno085/4\0zz";
  t.feed((const uint8_t*)a, strlen(a));
  t.feed((const uint8_t*)b, 33);
  TEST_ASSERT_TRUE(t.found());
  TEST_ASSERT_EQUAL_STRING("bno085/4", t.text());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_tag_scanner);
  RUN_TEST(test_clean_transfer);
  RUN_TEST(test_lossy_transfer);
  RUN_TEST(test_wrong_variant_refused);
  RUN_TEST(test_controller_image_refused);
  RUN_TEST(test_wrong_chip_refused);
  RUN_TEST(test_no_node);
  RUN_TEST(test_node_gives_up_when_controller_goes_away);
  return UNITY_END();
}
