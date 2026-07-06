#pragma once

#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/optional.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/sensor/sensor.h"

#include <cinttypes>
#include <string>
#include <unordered_map>
#include <vector>

namespace esphome::jrd4035 {

// Reader-module operating region, see protocol section 2.15/2.16.
enum class Region : uint8_t {
  CHINA_900MHZ = 0x01,
  AMERICA = 0x02,
  EUROPE = 0x03,
  CHINA_800MHZ = 0x04,
  SOUTH_KOREA = 0x06,
};

class JRD4035BinarySensor;
class JRD4035TagTrigger;
class JRD4035TagRemovedTrigger;

struct SeenTag {
  uint32_t last_seen_ms;
  int8_t rssi_dbm;
};

class JRD4035Component : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_region(Region region) { this->region_ = region; }
  void set_tx_power_dbm(float power) { this->tx_power_centidbm_ = static_cast<uint16_t>(power * 100); }
  void set_tag_timeout(uint32_t timeout_ms) { this->tag_timeout_ms_ = timeout_ms; }

  void register_binary_sensor(JRD4035BinarySensor *obj) { this->binary_sensors_.push_back(obj); }
  void register_on_tag_trigger(JRD4035TagTrigger *trig) { this->on_tag_triggers_.push_back(trig); }
  void register_on_tag_removed_trigger(JRD4035TagRemovedTrigger *trig) { this->on_tag_removed_triggers_.push_back(trig); }

  void set_last_epc_text_sensor(text_sensor::TextSensor *s) { this->last_epc_text_sensor_ = s; }
  void set_last_rssi_sensor(sensor::Sensor *s) { this->last_rssi_sensor_ = s; }

  optional<SeenTag> get_present_tag(const std::string &epc) const {
    auto it = this->seen_tags_.find(epc);
    if (it == this->seen_tags_.end()) return {};
    return it->second;
  }

 protected:
  // Frame: BB | Type | Command | PL(MSB) | PL(LSB) | Parameter[PL] | Checksum | 7E
  enum class ParseState : uint8_t {
    WAIT_HEADER,
    WAIT_TYPE,
    WAIT_COMMAND,
    WAIT_LEN_MSB,
    WAIT_LEN_LSB,
    WAIT_PARAMETER,
    WAIT_CHECKSUM,
    WAIT_END,
  };

  void feed_(uint8_t byte);
  void reset_parser_();
  void handle_frame_();
  void handle_version_response_();
  void handle_tag_notification_();
  void handle_error_notification_();
  void expire_stale_tags_();
  void apply_config_and_start_polling_();
  void poll_once_();

  bool send_command_(uint8_t command, const uint8_t *parameter, uint16_t parameter_len);
  void request_version_();
  void apply_region_();
  void apply_tx_power_();

  void mark_tag_seen_(const std::string &epc, int8_t rssi_dbm);

  enum class InitState : uint8_t { WAIT_VERSION, POLLING };
  InitState init_state_{InitState::WAIT_VERSION};
  uint32_t version_request_ms_{0};
  uint32_t last_poll_ms_{0};
  uint32_t poll_interval_ms_{500};

  ParseState state_{ParseState::WAIT_HEADER};
  uint8_t frame_type_{0};
  uint8_t frame_command_{0};
  uint16_t frame_len_{0};
  uint8_t frame_buffer_[256]{};
  uint16_t frame_pos_{0};
  uint8_t frame_checksum_{0};

  optional<Region> region_{};
  optional<uint16_t> tx_power_centidbm_{};
  uint32_t tag_timeout_ms_{1500};

  std::vector<JRD4035BinarySensor *> binary_sensors_;
  std::vector<JRD4035TagTrigger *> on_tag_triggers_;
  std::vector<JRD4035TagRemovedTrigger *> on_tag_removed_triggers_;
  std::unordered_map<std::string, SeenTag> seen_tags_;

  text_sensor::TextSensor *last_epc_text_sensor_{nullptr};
  sensor::Sensor *last_rssi_sensor_{nullptr};
};

class JRD4035BinarySensor : public binary_sensor::BinarySensorInitiallyOff {
 public:
  void set_epc(const std::string &epc) { this->epc_ = epc; }
  const std::string &get_epc() const { return this->epc_; }

 protected:
  std::string epc_;
};

class JRD4035TagTrigger : public Trigger<std::string, int8_t> {
 public:
  void process(const std::string &epc, int8_t rssi_dbm) { this->trigger(epc, rssi_dbm); }
};

class JRD4035TagRemovedTrigger : public Trigger<std::string> {
 public:
  void process(const std::string &epc) { this->trigger(epc); }
};

}  // namespace esphome::jrd4035
