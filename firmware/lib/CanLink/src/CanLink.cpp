#include "CanLink.h"
#include "driver/twai.h"

bool CanLink::begin(int txPin, int rxPin, uint32_t bitrate) {
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)txPin, (gpio_num_t)rxPin, TWAI_MODE_NORMAL);
  g.tx_queue_len = 32;  // firmware updates queue a block of frames at a time
  g.rx_queue_len = 64;
  twai_timing_config_t t;
  switch (bitrate) {
    case 125000: t = TWAI_TIMING_CONFIG_125KBITS(); break;
    case 500000: t = TWAI_TIMING_CONFIG_500KBITS(); break;
    default: t = TWAI_TIMING_CONFIG_250KBITS(); break;
  }
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&g, &t, &f) != ESP_OK) return false;
  if (twai_start() != ESP_OK) return false;
  started_ = true;
  state_ = 1;
  return true;
}

bool CanLink::send(uint32_t id, const uint8_t* data, uint8_t len) {
  if (trySend(id, data, len)) return true;
  txFail++;
  return false;
}

bool CanLink::trySend(uint32_t id, const uint8_t* data, uint8_t len) {
  if (!started_ || state_ != 1) return false;
  twai_message_t m = {};
  m.identifier = id;
  m.extd = 0;
  m.data_length_code = len > 8 ? 8 : len;
  memcpy(m.data, data, m.data_length_code);
  return twai_transmit(&m, 0) == ESP_OK;
}

bool CanLink::receive(uint32_t& id, uint8_t* data, uint8_t& len) {
  if (!started_) return false;
  twai_message_t m;
  while (twai_receive(&m, 0) == ESP_OK) {
    if (m.extd || m.rtr) continue;
    id = m.identifier;
    len = m.data_length_code;
    memcpy(data, m.data, len);
    rxCount++;
    return true;
  }
  return false;
}

void CanLink::service() {
  if (!started_) return;
  uint32_t now = millis();
  if (now - lastCheckMs_ < 100) return;
  lastCheckMs_ = now;
  twai_status_info_t s;
  if (twai_get_status_info(&s) != ESP_OK) return;
  if (s.state == TWAI_STATE_BUS_OFF) {
    if (state_ != 3) {
      busOffCount++;
      twai_initiate_recovery();
      state_ = 3;
    }
  } else if (s.state == TWAI_STATE_STOPPED) {
    twai_start();
    state_ = 1;
  } else if (s.state == TWAI_STATE_RUNNING) {
    state_ = 1;
  }
}

const char* CanLink::stateName() const {
  switch (state_) {
    case 1: return "running";
    case 2: return "bus-off";
    case 3: return "recovering";
    default: return "stopped";
  }
}
