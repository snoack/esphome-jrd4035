#include "jrd4035.h"
#include "esphome/core/log.h"
#include "esphome/core/helpers.h"

namespace esphome::jrd4035 {

static const char *const TAG = "jrd4035";

static constexpr uint8_t FRAME_HEADER = 0xBB;
static constexpr uint8_t FRAME_END = 0x7E;

static constexpr uint8_t TYPE_COMMAND = 0x00;
static constexpr uint8_t TYPE_RESPONSE = 0x01;
static constexpr uint8_t TYPE_NOTIFICATION = 0x02;

static constexpr uint8_t CMD_GET_VERSION = 0x03;
static constexpr uint8_t CMD_POLLING_ONCE = 0x22;
static constexpr uint8_t CMD_SET_REGION = 0x07;
static constexpr uint8_t CMD_SET_TX_POWER = 0xB6;
static constexpr uint8_t CMD_ERROR = 0xFF;

// Per protocol section 2.2.3 / 2.3.3: returned as Type=0x01, Command=0xFF, Parameter=0x15
// when a polling round finds no tag, or the tag's CRC check fails. Not a transport error.
static constexpr uint8_t ERROR_NO_TAG_OR_BAD_CRC = 0x15;

static std::string bytes_to_hex_string(const uint8_t *data, size_t len) {
  std::string out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; i++) {
    char buf[3];
    snprintf(buf, sizeof(buf), "%02X", data[i]);
    out += buf;
  }
  return out;
}

void JRD4035Component::setup() {
  this->version_request_ms_ = millis();
  this->request_version_();
}

void JRD4035Component::dump_config() {
  ESP_LOGCONFIG(TAG, "JRD-4035 UHF RFID:");
  if (this->region_.has_value()) {
    ESP_LOGCONFIG(TAG, "  Region: 0x%02X", static_cast<uint8_t>(*this->region_));
  }
  if (this->tx_power_centidbm_.has_value()) {
    ESP_LOGCONFIG(TAG, "  TX Power: %.1f dBm", *this->tx_power_centidbm_ / 100.0f);
  }
  ESP_LOGCONFIG(TAG, "  Tag timeout: %" PRIu32 " ms", this->tag_timeout_ms_);
  this->check_uart_settings(115200);
}

// The reader sends one tag-notification frame per detected tag, continuously, once multi-polling
// is running; this is fed byte-by-byte from loop() so it never blocks waiting on UART data.
void JRD4035Component::loop() {
  while (this->available()) {
    uint8_t byte;
    if (!this->read_byte(&byte)) {
      break;
    }
    this->feed_(byte);
  }

  if (this->init_state_ == InitState::WAIT_VERSION) {
    if ((millis() - this->version_request_ms_) > 1000) {
      ESP_LOGW(TAG, "No version response, retrying");
      this->version_request_ms_ = millis();
      this->request_version_();
    }
  } else {
    if ((millis() - this->last_poll_ms_) >= this->poll_interval_ms_) {
      this->last_poll_ms_ = millis();
      this->poll_once_();
    }
  }

  this->expire_stale_tags_();
}

void JRD4035Component::reset_parser_() {
  this->state_ = ParseState::WAIT_HEADER;
  this->frame_pos_ = 0;
  this->frame_len_ = 0;
  this->frame_checksum_ = 0;
}

void JRD4035Component::feed_(uint8_t byte) {
  switch (this->state_) {
    case ParseState::WAIT_HEADER:
      if (byte == FRAME_HEADER) {
        this->state_ = ParseState::WAIT_TYPE;
      }
      break;

    case ParseState::WAIT_TYPE:
      this->frame_type_ = byte;
      this->frame_checksum_ = byte;
      this->state_ = ParseState::WAIT_COMMAND;
      break;

    case ParseState::WAIT_COMMAND:
      this->frame_command_ = byte;
      this->frame_checksum_ += byte;
      this->state_ = ParseState::WAIT_LEN_MSB;
      break;

    case ParseState::WAIT_LEN_MSB:
      this->frame_len_ = static_cast<uint16_t>(byte) << 8;
      this->frame_checksum_ += byte;
      this->state_ = ParseState::WAIT_LEN_LSB;
      break;

    case ParseState::WAIT_LEN_LSB:
      this->frame_len_ |= byte;
      this->frame_checksum_ += byte;
      this->frame_pos_ = 0;
      if (this->frame_len_ > sizeof(this->frame_buffer_)) {
        ESP_LOGW(TAG, "Notification frame too long (%u), dropping", this->frame_len_);
        this->reset_parser_();
        break;
      }
      this->state_ = this->frame_len_ == 0 ? ParseState::WAIT_CHECKSUM : ParseState::WAIT_PARAMETER;
      break;

    case ParseState::WAIT_PARAMETER:
      this->frame_buffer_[this->frame_pos_++] = byte;
      this->frame_checksum_ += byte;
      if (this->frame_pos_ >= this->frame_len_) {
        this->state_ = ParseState::WAIT_CHECKSUM;
      }
      break;

    case ParseState::WAIT_CHECKSUM:
      // Checksum is the cumulative sum from Type through the last Parameter byte, LSB only.
      if (byte != this->frame_checksum_) {
        ESP_LOGW(TAG, "Frame checksum mismatch: got 0x%02X, expected 0x%02X", byte, this->frame_checksum_);
        this->reset_parser_();
        break;
      }
      this->state_ = ParseState::WAIT_END;
      break;

    case ParseState::WAIT_END:
      if (byte == FRAME_END) {
        this->handle_frame_();
      } else {
        ESP_LOGW(TAG, "Frame missing end byte (got 0x%02X)", byte);
      }
      this->reset_parser_();
      break;
  }
}

void JRD4035Component::handle_frame_() {
  if (this->frame_type_ == TYPE_NOTIFICATION || this->frame_type_ == TYPE_RESPONSE) {
    if (this->frame_command_ == CMD_ERROR) {
      this->handle_error_notification_();
      return;
    }
  }

  switch (this->frame_command_) {
    case CMD_GET_VERSION:
      this->handle_version_response_();
      return;

    case CMD_POLLING_ONCE:  // Tag notification, see protocol 2.2.2/2.3.2.
      if (this->frame_type_ != TYPE_NOTIFICATION)
        return;
      this->handle_tag_notification_();
      return;

    default:
      return;
  }
}

void JRD4035Component::handle_version_response_() {
  if (this->frame_type_ != TYPE_RESPONSE || this->frame_len_ < 3)
    return;
  // Parameter[0] selects info type (Hardware/Software/Manufacturer); remaining bytes are ASCII.
  std::string info(reinterpret_cast<const char *>(&this->frame_buffer_[1]), this->frame_len_ - 1);
  ESP_LOGI(TAG, "Reader info: %s", info.c_str());

  if (this->init_state_ == InitState::WAIT_VERSION) {
    this->apply_config_and_start_polling_();
  }
}

void JRD4035Component::apply_config_and_start_polling_() {
  if (this->region_.has_value()) {
    this->apply_region_();
  }
  if (this->tx_power_centidbm_.has_value()) {
    this->apply_tx_power_();
  }
  this->init_state_ = InitState::POLLING;
  this->last_poll_ms_ = millis();
}

void JRD4035Component::handle_tag_notification_() {
  // Layout: RSSI(1) | PC(2) | EPC(N) | CRC(2), where N = frame_len_ - 5.
  if (this->frame_len_ < 6) {
    ESP_LOGW(TAG, "Tag notification too short (%u)", this->frame_len_);
    return;
  }
  auto rssi_dbm = static_cast<int8_t>(this->frame_buffer_[0]);
  size_t epc_len = this->frame_len_ - 5;
  std::string epc = bytes_to_hex_string(&this->frame_buffer_[3], epc_len);

  ESP_LOGV(TAG, "Tag seen: EPC=%s RSSI=%d dBm", epc.c_str(), rssi_dbm);
  this->mark_tag_seen_(epc, rssi_dbm);
}

void JRD4035Component::handle_error_notification_() {
  if (this->frame_len_ < 1)
    return;
  uint8_t code = this->frame_buffer_[0];
  if (code == ERROR_NO_TAG_OR_BAD_CRC) {
    // Expected steady-state result of a polling round with nothing in the field; not worth logging.
    return;
  }
  ESP_LOGW(TAG, "Reader reported error code 0x%02X", code);
}

void JRD4035Component::mark_tag_seen_(const std::string &epc, int8_t rssi_dbm) {
  uint32_t now = millis();

  if (this->last_epc_text_sensor_ != nullptr) {
    this->last_epc_text_sensor_->publish_state(epc);
  }
  if (this->last_rssi_sensor_ != nullptr) {
    this->last_rssi_sensor_->publish_state(rssi_dbm);
  }

  auto [it, inserted] = this->seen_tags_.emplace(epc, SeenTag{now, rssi_dbm});
  if (!inserted) {
    it->second.last_seen_ms = now;
    it->second.rssi_dbm = rssi_dbm;
    return;
  }

  ESP_LOGD(TAG, "Tag present: EPC=%s RSSI=%d dBm", epc.c_str(), rssi_dbm);
  for (auto *trig : this->on_tag_triggers_) {
    trig->process(epc, rssi_dbm);
  }
  for (auto *bs : this->binary_sensors_) {
    if (bs->get_epc() == epc) {
      bs->publish_state(true);
    }
  }
}

void JRD4035Component::expire_stale_tags_() {
  uint32_t now = millis();
  for (auto it = this->seen_tags_.begin(); it != this->seen_tags_.end();) {
    if ((now - it->second.last_seen_ms) > this->tag_timeout_ms_) {
      ESP_LOGD(TAG, "Tag removed: EPC=%s", it->first.c_str());
      for (auto *trig : this->on_tag_removed_triggers_) {
        trig->process(it->first, 0);
      }
      for (auto *bs : this->binary_sensors_) {
        if (bs->get_epc() == it->first) {
          bs->publish_state(false);
        }
      }
      it = this->seen_tags_.erase(it);
    } else {
      ++it;
    }
  }
}

bool JRD4035Component::send_command_(uint8_t command, const uint8_t *parameter, uint16_t parameter_len) {
  uint8_t checksum = TYPE_COMMAND + command + (parameter_len >> 8) + (parameter_len & 0xFF);
  for (uint16_t i = 0; i < parameter_len; i++) {
    checksum += parameter[i];
  }

  this->write_byte(FRAME_HEADER);
  this->write_byte(TYPE_COMMAND);
  this->write_byte(command);
  this->write_byte(parameter_len >> 8);
  this->write_byte(parameter_len & 0xFF);
  if (parameter_len > 0) {
    this->write_array(parameter, parameter_len);
  }
  this->write_byte(checksum);
  this->write_byte(FRAME_END);
  return true;
}

void JRD4035Component::request_version_() {
  uint8_t param = 0x00;  // 0x00=hardware, 0x01=software, 0x02=manufacturer
  this->send_command_(CMD_GET_VERSION, &param, 1);
}

void JRD4035Component::apply_region_() {
  uint8_t param = static_cast<uint8_t>(*this->region_);
  this->send_command_(CMD_SET_REGION, &param, 1);
}

void JRD4035Component::apply_tx_power_() {
  uint16_t power = *this->tx_power_centidbm_;
  uint8_t param[2] = {static_cast<uint8_t>(power >> 8), static_cast<uint8_t>(power & 0xFF)};
  this->send_command_(CMD_SET_TX_POWER, param, sizeof(param));
}

void JRD4035Component::poll_once_() {
  this->send_command_(CMD_POLLING_ONCE, nullptr, 0);
}

}  // namespace esphome::jrd4035
