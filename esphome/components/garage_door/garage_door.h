#pragma once

#include <cstdint>
#include <string>

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/uart/uart.h"

#ifdef USE_COVER
#include "esphome/components/cover/cover.h"
#endif
#ifdef USE_SWITCH
#include "esphome/components/switch/switch.h"
#endif
#ifdef USE_BUTTON
#include "esphome/components/button/button.h"
#endif
#ifdef USE_NUMBER
#include "esphome/components/number/number.h"
#endif
#ifdef USE_SELECT
#include "esphome/components/select/select.h"
#endif
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif

#include "garage_door_protocol.h"

namespace esphome {
namespace garage_door {

class GarageDoorComponent;

#ifdef USE_COVER
class GarageDoorCover : public cover::Cover, public Parented<GarageDoorComponent> {
 public:
  cover::CoverTraits get_traits() override;
  void control(const cover::CoverCall &call) override;
  void update_from_opener(uint8_t position_pct, uint8_t motor_state);

 protected:
  bool has_state_{false};
  bool has_target_{false};
  uint8_t target_pct_{0};
};
#endif

#ifdef USE_SWITCH
class CourtesyLightSwitch : public switch_::Switch, public Parented<GarageDoorComponent> {
 protected:
  void write_state(bool state) override;
};

class AutoCloseSwitch : public switch_::Switch, public Parented<GarageDoorComponent> {
 protected:
  void write_state(bool state) override;
};
#endif

#ifdef USE_BUTTON
class PartialOpenButton : public button::Button, public Parented<GarageDoorComponent> {
 protected:
  void press_action() override;
};

class QueryStatusButton : public button::Button, public Parented<GarageDoorComponent> {
 protected:
  void press_action() override;
};
#endif

#ifdef USE_NUMBER
class LedOffDelayNumber : public number::Number, public Parented<GarageDoorComponent> {
 protected:
  void control(float value) override;
};
#endif

#ifdef USE_SELECT
class PartialOpenPresetSelect : public select::Select, public Parented<GarageDoorComponent> {
 protected:
  void control(const std::string &value) override;
};
#endif

class GarageDoorComponent : public PollingComponent, public uart::UARTDevice {
 public:
  GarageDoorComponent() = default;

  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  /* Entity registration setters */
#ifdef USE_COVER
  void set_cover(GarageDoorCover *cover) { this->cover_ = cover; }
#endif
#ifdef USE_SWITCH
  void set_courtesy_light_switch(CourtesyLightSwitch *sw) { this->courtesy_light_switch_ = sw; }
  void set_auto_close_switch(AutoCloseSwitch *sw) { this->auto_close_switch_ = sw; }
#endif
#ifdef USE_NUMBER
  void set_led_off_delay_number(LedOffDelayNumber *num) { this->led_off_delay_number_ = num; }
#endif
#ifdef USE_SELECT
  void set_partial_open_preset_select(PartialOpenPresetSelect *sel) { this->partial_open_preset_select_ = sel; }
#endif
#ifdef USE_BINARY_SENSOR
  void set_pe_beam_binary_sensor(binary_sensor::BinarySensor *bs) { this->pe_beam_binary_sensor_ = bs; }
#endif
#ifdef USE_SENSOR
  void set_cycles_completed_sensor(sensor::Sensor *s) { this->cycles_completed_sensor_ = s; }
  void set_service_cycles_remaining_sensor(sensor::Sensor *s) { this->service_cycles_remaining_sensor_ = s; }
  void set_encoder_position_sensor(sensor::Sensor *s) { this->encoder_position_sensor_ = s; }
  void set_motor_load_sensor(sensor::Sensor *s) { this->motor_load_sensor_ = s; }
#endif

  /* Outgoing UART commands (Dongle -> Opener) */
  bool send_open();
  bool send_stop();
  bool send_close();
  bool send_partial_open();
  bool send_light(bool on);
  bool send_set_auto_close(bool enabled);
  bool send_set_led_off_delay_minutes(uint8_t minutes);
  bool send_set_partial_open_preset(uint8_t preset);
  bool send_query_params();
  bool send_query_device_id();

  /* Cached protocol state */
  bool has_device_id() const { return this->has_device_id_; }
  uint16_t get_area_code() const { return this->area_code_; }
  uint16_t get_customer_code() const { return this->customer_code_; }

 protected:
  static constexpr size_t TX_QUEUE_CAPACITY = 8;
  static constexpr uint32_t TX_INTER_FRAME_MS = 120;
  static constexpr uint32_t RX_FRAME_TIMEOUT_MS = 500;

  struct TxEntry {
    uint8_t data[GD_MAX_FRAME_LEN];
    size_t len{0};
  };

  bool enqueue_frame_(const uint8_t *frame, size_t len);
  void service_tx_queue_();
  void handle_frame_(const gd_frame_t &frame);
  void handle_telemetry_(const gd_telemetry_t &t);
  void handle_params_(const gd_params_t &p);
  void handle_device_id_(const gd_device_id_t &id);

  gd_parser_t parser_{};
  uint32_t last_rx_byte_ms_{0};
  uint32_t last_tx_ms_{0};

  TxEntry tx_queue_[TX_QUEUE_CAPACITY]{};
  size_t tx_head_{0};
  size_t tx_tail_{0};
  size_t tx_count_{0};

  bool has_device_id_{false};
  uint16_t area_code_{0};
  uint16_t customer_code_{0};

#ifdef USE_COVER
  GarageDoorCover *cover_{nullptr};
#endif
#ifdef USE_SWITCH
  CourtesyLightSwitch *courtesy_light_switch_{nullptr};
  AutoCloseSwitch *auto_close_switch_{nullptr};
#endif
#ifdef USE_NUMBER
  LedOffDelayNumber *led_off_delay_number_{nullptr};
#endif
#ifdef USE_SELECT
  PartialOpenPresetSelect *partial_open_preset_select_{nullptr};
#endif
#ifdef USE_BINARY_SENSOR
  binary_sensor::BinarySensor *pe_beam_binary_sensor_{nullptr};
#endif
#ifdef USE_SENSOR
  sensor::Sensor *cycles_completed_sensor_{nullptr};
  sensor::Sensor *service_cycles_remaining_sensor_{nullptr};
  sensor::Sensor *encoder_position_sensor_{nullptr};
  sensor::Sensor *motor_load_sensor_{nullptr};
#endif
};

}  // namespace garage_door
}  // namespace esphome
