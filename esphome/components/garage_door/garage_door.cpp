#include "garage_door.h"

#include <cmath>
#include <cstring>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace garage_door {

static const char *const TAG = "garage_door";

[[maybe_unused]] static const char *motor_state_to_str(uint8_t state) {
  switch (state) {
    case GD_MOTOR_OPENING:
      return "OPENING";
    case GD_MOTOR_STOPPED:
      return "STOPPED";
    case GD_MOTOR_CLOSING:
      return "CLOSING";
    default:
      return "UNKNOWN";
  }
}

[[maybe_unused]] static const char *origin_to_str(uint8_t origin) {
  switch (origin) {
    case GD_ORIGIN_DONGLE:
      return "DONGLE";
    case GD_ORIGIN_REMOTE:
      return "RF_REMOTE";
    case GD_ORIGIN_LIMIT:
      return "LIMIT";
    default:
      return "UNKNOWN";
  }
}

/* -------------------------------------------------------------------------- */
/* Cover Entity                                                               */
/* -------------------------------------------------------------------------- */
#ifdef USE_COVER
cover::CoverTraits GarageDoorCover::get_traits() {
  auto traits = cover::CoverTraits();
  traits.set_is_assumed_state(false);
  traits.set_supports_position(true);
  traits.set_supports_stop(true);
  traits.set_supports_tilt(false);
  return traits;
}

void GarageDoorCover::control(const cover::CoverCall &call) {
  if (call.get_stop()) {
    this->has_target_ = false;
    this->parent_->send_stop();
    return;
  }

  if (call.get_position().has_value()) {
    const float pos = *call.get_position();
    if (pos >= 0.99f) {
      this->has_target_ = false;
      this->parent_->send_open();
    } else if (pos <= 0.01f) {
      this->has_target_ = false;
      this->parent_->send_close();
    } else {
      const uint8_t target = static_cast<uint8_t>(std::lround(pos * 100.0f));
      const uint8_t current = static_cast<uint8_t>(std::lround(this->position * 100.0f));
      if (target == current) {
        this->has_target_ = false;
        this->parent_->send_stop();
      } else if (target > current) {
        this->has_target_ = true;
        this->target_pct_ = target;
        this->parent_->send_open();
      } else {
        this->has_target_ = true;
        this->target_pct_ = target;
        this->parent_->send_close();
      }
    }
  }
}

void GarageDoorCover::update_from_opener(uint8_t position_pct, uint8_t motor_state) {
  const uint8_t clamped_pct = position_pct > 100u ? 100u : position_pct;
  const float new_pos = static_cast<float>(clamped_pct) / 100.0f;

  cover::CoverOperation new_op = cover::COVER_OPERATION_IDLE;
  if (motor_state == GD_MOTOR_OPENING) {
    new_op = cover::COVER_OPERATION_OPENING;
  } else if (motor_state == GD_MOTOR_CLOSING) {
    new_op = cover::COVER_OPERATION_CLOSING;
  }

  /* Stop automatically if an intermediate target position was requested */
  if (this->has_target_) {
    if (new_op == cover::COVER_OPERATION_IDLE) {
      this->has_target_ = false;
    } else if ((new_op == cover::COVER_OPERATION_OPENING && clamped_pct >= this->target_pct_) ||
               (new_op == cover::COVER_OPERATION_CLOSING && clamped_pct <= this->target_pct_)) {
      this->has_target_ = false;
      this->parent_->send_stop();
    }
  }

  const bool changed = !this->has_state_ ||
                       (std::fabs(this->position - new_pos) > 0.001f) ||
                       (this->current_operation != new_op);
  this->has_state_ = true;
  this->position = new_pos;
  this->current_operation = new_op;
  if (changed) {
    this->publish_state(false);
  }
}
#endif

/* -------------------------------------------------------------------------- */
/* Switch Entities                                                            */
/* -------------------------------------------------------------------------- */
#ifdef USE_SWITCH
void CourtesyLightSwitch::write_state(bool state) {
  if (this->parent_->send_light(state)) {
    this->publish_state(state);
  }
}

void AutoCloseSwitch::write_state(bool state) {
  if (this->parent_->send_set_auto_close(state)) {
    this->publish_state(state);
  }
}
#endif

/* -------------------------------------------------------------------------- */
/* Button Entities                                                            */
/* -------------------------------------------------------------------------- */
#ifdef USE_BUTTON
void PartialOpenButton::press_action() { this->parent_->send_partial_open(); }

void QueryStatusButton::press_action() {
  this->parent_->send_query_params();
  this->parent_->send_query_device_id();
}
#endif

/* -------------------------------------------------------------------------- */
/* Number Entity                                                              */
/* -------------------------------------------------------------------------- */
#ifdef USE_NUMBER
void LedOffDelayNumber::control(float value) {
  const int rounded = static_cast<int>(std::lround(value));
  if (rounded < static_cast<int>(GD_LED_TIMER_MIN_MINUTES) ||
      rounded > static_cast<int>(GD_LED_TIMER_MAX_MINUTES)) {
    ESP_LOGW(TAG, "LED off delay out of range: %d min (expected %u..%u)",
             rounded, GD_LED_TIMER_MIN_MINUTES, GD_LED_TIMER_MAX_MINUTES);
    return;
  }
  if (this->parent_->send_set_led_off_delay_minutes(static_cast<uint8_t>(rounded))) {
    this->publish_state(static_cast<float>(rounded));
  }
}
#endif

/* -------------------------------------------------------------------------- */
/* Select Entity                                                              */
/* -------------------------------------------------------------------------- */
#ifdef USE_SELECT
void PartialOpenPresetSelect::control(const std::string &value) {
  uint8_t preset = GD_PARTIAL_OPEN_OFF;
  if (value == "Off") {
    preset = GD_PARTIAL_OPEN_OFF;
  } else if (value == "8 cm") {
    preset = GD_PARTIAL_OPEN_8CM;
  } else if (value == "12 cm") {
    preset = GD_PARTIAL_OPEN_12CM;
  } else {
    ESP_LOGW(TAG, "Unknown partial open preset option: %s", value.c_str());
    return;
  }
  if (this->parent_->send_set_partial_open_preset(preset)) {
    this->publish_state(value);
  }
}
#endif

/* -------------------------------------------------------------------------- */
/* Hub Component                                                              */
/* -------------------------------------------------------------------------- */
void GarageDoorComponent::setup() {
  gd_parser_init(&this->parser_);
  this->last_rx_byte_ms_ = millis();
  this->last_tx_ms_ = 0;

  /* Initial sync mirroring stock dongle boot sequence */
  this->send_query_params();
  this->send_query_device_id();
}

void GarageDoorComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Garage Door Opener (UART Binary Protocol):");
  if (this->has_device_id_) {
    ESP_LOGCONFIG(TAG, "  Area Code: 0x%04X, Customer Code: 0x%04X",
                  this->area_code_, this->customer_code_);
  }
}

void GarageDoorComponent::update() {
  this->send_query_params();
  if (!this->has_device_id_) {
    this->send_query_device_id();
  }
}

void GarageDoorComponent::loop() {
  const uint32_t now = millis();

  /* Reset parser if an incomplete frame stalls mid-transmission */
  if (this->parser_.pos > 0u && (now - this->last_rx_byte_ms_) > RX_FRAME_TIMEOUT_MS) {
    ESP_LOGW(TAG, "RX frame timeout after %u bytes; resetting parser",
             static_cast<unsigned>(this->parser_.pos));
    gd_parser_reset(&this->parser_);
  }

  /* Drain incoming UART bytes into the streaming C parser */
  while (this->available()) {
    uint8_t byte = 0;
    if (!this->read_byte(&byte)) {
      break;
    }
    this->last_rx_byte_ms_ = now;

    gd_frame_t frame{};
    const gd_parse_status_t st = gd_parser_feed(&this->parser_, byte, &frame);
    if (st == GD_PARSE_OK) {
      this->handle_frame_(frame);
    } else if (st == GD_PARSE_ERR_CHECKSUM) {
      ESP_LOGW(TAG, "Dropped opener frame due to checksum mismatch");
    } else if (st == GD_PARSE_ERR_UNKNOWN_CMD) {
      ESP_LOGD(TAG, "Received valid frame with unrecognized cmd=0x%02X len=%u",
               frame.command, frame.length);
    }
  }

  this->service_tx_queue_();
}

bool GarageDoorComponent::enqueue_frame_(const uint8_t *frame, size_t len) {
  if (frame == nullptr || len == 0u || len > GD_MAX_FRAME_LEN) {
    return false;
  }
  if (this->tx_count_ >= TX_QUEUE_CAPACITY) {
    ESP_LOGW(TAG, "TX queue full; dropping command 0x%02X", frame[2]);
    return false;
  }
  TxEntry &slot = this->tx_queue_[this->tx_tail_];
  std::memcpy(slot.data, frame, len);
  slot.len = len;
  this->tx_tail_ = (this->tx_tail_ + 1u) % TX_QUEUE_CAPACITY;
  this->tx_count_++;
  return true;
}

void GarageDoorComponent::service_tx_queue_() {
  if (this->tx_count_ == 0u) {
    return;
  }
  const uint32_t now = millis();
  if (this->last_tx_ms_ != 0u && (now - this->last_tx_ms_) < TX_INTER_FRAME_MS) {
    return;
  }

  const TxEntry &slot = this->tx_queue_[this->tx_head_];
  this->write_array(slot.data, slot.len);
  this->flush();
  ESP_LOGD(TAG, "TX cmd=0x%02X (%c) len=%u", slot.data[2], slot.data[2],
           static_cast<unsigned>(slot.len));

  this->tx_head_ = (this->tx_head_ + 1u) % TX_QUEUE_CAPACITY;
  this->tx_count_--;
  this->last_tx_ms_ = now;
}

/* -------------------------------------------------------------------------- */
/* Outgoing Commands                                                          */
/* -------------------------------------------------------------------------- */
bool GarageDoorComponent::send_open() {
  uint8_t buf[GD_LEN_CONTROL];
  const size_t n = gd_encode_control(buf, sizeof(buf), GD_ACTION_OPEN, GD_ORIGIN_DONGLE);
  return this->enqueue_frame_(buf, n);
}

bool GarageDoorComponent::send_stop() {
  uint8_t buf[GD_LEN_CONTROL];
  const size_t n = gd_encode_control(buf, sizeof(buf), GD_ACTION_STOP, GD_ORIGIN_DONGLE);
  return this->enqueue_frame_(buf, n);
}

bool GarageDoorComponent::send_close() {
  uint8_t buf[GD_LEN_CONTROL];
  const size_t n = gd_encode_control(buf, sizeof(buf), GD_ACTION_CLOSE, GD_ORIGIN_DONGLE);
  return this->enqueue_frame_(buf, n);
}

bool GarageDoorComponent::send_partial_open() {
  uint8_t buf[GD_LEN_CONTROL];
  const size_t n = gd_encode_control(buf, sizeof(buf), GD_ACTION_PARTIAL_OPEN, GD_ORIGIN_DONGLE);
  return this->enqueue_frame_(buf, n);
}

bool GarageDoorComponent::send_light(bool on) {
  uint8_t buf[GD_LEN_CONTROL];
  const gd_action_t action = on ? GD_ACTION_LIGHT_ON : GD_ACTION_LIGHT_OFF;
  const size_t n = gd_encode_control(buf, sizeof(buf), action, GD_ORIGIN_DONGLE);
  if (!this->enqueue_frame_(buf, n)) {
    return false;
  }
  this->send_query_params();
  return true;
}

bool GarageDoorComponent::send_set_auto_close(bool enabled) {
  uint8_t buf[GD_LEN_SETTING];
  const size_t n = gd_encode_set_autoclose(buf, sizeof(buf), enabled);
  if (!this->enqueue_frame_(buf, n)) {
    return false;
  }
  this->send_query_params();
  return true;
}

bool GarageDoorComponent::send_set_led_off_delay_minutes(uint8_t minutes) {
  uint8_t buf[GD_LEN_SETTING];
  const size_t n = gd_encode_set_led_timer_minutes(buf, sizeof(buf), minutes);
  if (n == 0u || !this->enqueue_frame_(buf, n)) {
    return false;
  }
  this->send_query_params();
  return true;
}

bool GarageDoorComponent::send_set_partial_open_preset(uint8_t preset) {
  uint8_t buf[GD_LEN_SETTING];
  const size_t n = gd_encode_set_partial_open(buf, sizeof(buf), preset);
  if (!this->enqueue_frame_(buf, n)) {
    return false;
  }
  this->send_query_params();
  return true;
}

bool GarageDoorComponent::send_query_params() {
  uint8_t buf[GD_LEN_QUERY_REQ];
  const size_t n = gd_encode_query_params(buf, sizeof(buf));
  return this->enqueue_frame_(buf, n);
}

bool GarageDoorComponent::send_query_device_id() {
  uint8_t buf[GD_LEN_QUERY_REQ];
  const size_t n = gd_encode_query_device_id(buf, sizeof(buf));
  return this->enqueue_frame_(buf, n);
}

/* -------------------------------------------------------------------------- */
/* Incoming Frame Dispatch                                                    */
/* -------------------------------------------------------------------------- */
void GarageDoorComponent::handle_frame_(const gd_frame_t &frame) {
  switch (frame.command) {
    case GD_CMD_CONTROL:
      ESP_LOGD(TAG, "RX ACK 0x41 ('A'): action=0x%02X status=0x%02X",
               frame.data.control_ack.action, frame.data.control_ack.status);
      break;

    case GD_CMD_TELEMETRY:
      this->handle_telemetry_(frame.data.telemetry);
      break;

    case GD_CMD_PARAMS:
      this->handle_params_(frame.data.params);
      break;

    case GD_CMD_DEVICE_ID:
      this->handle_device_id_(frame.data.device_id);
      break;

    case GD_CMD_AUTOCLOSE:
    case GD_CMD_LED_TIMER:
    case GD_CMD_PARTIAL_OPEN:
      ESP_LOGD(TAG, "RX ACK 0x%02X ('%c'): value=0x%02X",
               frame.command, frame.command, frame.data.setting_ack.value);
      break;

    default:
      break;
  }
}

void GarageDoorComponent::handle_telemetry_(const gd_telemetry_t &t) {
  ESP_LOGD(TAG,
           "RX 0x49 Telemetry: state=%s pos=%u%% light=%s enc=0x%04X load=0x%04X "
           "cycles=%u rem=%u origin=%s",
           motor_state_to_str(t.motor_state), t.position_pct, t.light_on ? "ON" : "OFF",
           t.encoder_position, t.motor_load, t.cycles_completed,
           t.service_cycles_remaining, origin_to_str(t.origin));

#ifdef USE_COVER
  if (this->cover_ != nullptr) {
    this->cover_->update_from_opener(t.position_pct, t.motor_state);
  }
#endif
#ifdef USE_SWITCH
  if (this->courtesy_light_switch_ != nullptr) {
    this->courtesy_light_switch_->publish_state(t.light_on);
  }
#endif
#ifdef USE_SENSOR
  if (this->cycles_completed_sensor_ != nullptr) {
    this->cycles_completed_sensor_->publish_state(t.cycles_completed);
  }
  if (this->service_cycles_remaining_sensor_ != nullptr) {
    this->service_cycles_remaining_sensor_->publish_state(t.service_cycles_remaining);
  }
  if (this->encoder_position_sensor_ != nullptr) {
    this->encoder_position_sensor_->publish_state(t.encoder_position);
  }
  if (this->motor_load_sensor_ != nullptr) {
    this->motor_load_sensor_->publish_state(t.motor_load);
  }
#endif
}

void GarageDoorComponent::handle_params_(const gd_params_t &p) {
  ESP_LOGD(TAG,
           "RX 0x45 Params: state=%s pos=%u%% light=%s pe_beam=0x%02X(%s) "
           "autoclose=0x%02X(%s) led_delay=%.1fmin partial=0x%02X cycles=%u rem=%u",
           motor_state_to_str(p.motor_state), p.position_pct, p.light_on ? "ON" : "OFF",
           p.pe_beam_status, p.pe_beam_installed ? "YES" : "NO",
           p.autoclose_raw, p.autoclose_enabled ? "ON" : "OFF",
           static_cast<float>(p.led_timeout_tenths_min) / 10.0f,
           p.partial_open_preset, p.cycles_completed, p.service_cycles_remaining);

#ifdef USE_COVER
  if (this->cover_ != nullptr) {
    this->cover_->update_from_opener(p.position_pct, p.motor_state);
  }
#endif
#ifdef USE_SWITCH
  if (this->courtesy_light_switch_ != nullptr) {
    this->courtesy_light_switch_->publish_state(p.light_on);
  }
  if (this->auto_close_switch_ != nullptr) {
    this->auto_close_switch_->publish_state(p.autoclose_enabled);
  }
#endif
#ifdef USE_BINARY_SENSOR
  if (this->pe_beam_binary_sensor_ != nullptr) {
    this->pe_beam_binary_sensor_->publish_state(p.pe_beam_installed);
  }
#endif
#ifdef USE_NUMBER
  if (this->led_off_delay_number_ != nullptr) {
    const float mins = static_cast<float>(p.led_timeout_tenths_min) / 10.0f;
    this->led_off_delay_number_->publish_state(mins);
  }
#endif
#ifdef USE_SELECT
  if (this->partial_open_preset_select_ != nullptr) {
    if (p.partial_open_preset == GD_PARTIAL_OPEN_OFF) {
      this->partial_open_preset_select_->publish_state("Off");
    } else if (p.partial_open_preset == GD_PARTIAL_OPEN_8CM) {
      this->partial_open_preset_select_->publish_state("8 cm");
    } else if (p.partial_open_preset == GD_PARTIAL_OPEN_12CM) {
      this->partial_open_preset_select_->publish_state("12 cm");
    } else {
      ESP_LOGW(TAG, "Unmapped partial open preset value: 0x%02X", p.partial_open_preset);
    }
  }
#endif
#ifdef USE_SENSOR
  if (this->cycles_completed_sensor_ != nullptr) {
    this->cycles_completed_sensor_->publish_state(p.cycles_completed);
  }
  if (this->service_cycles_remaining_sensor_ != nullptr) {
    this->service_cycles_remaining_sensor_->publish_state(p.service_cycles_remaining);
  }
#endif
}

void GarageDoorComponent::handle_device_id_(const gd_device_id_t &id) {
  this->area_code_ = id.area_code;
  this->customer_code_ = id.customer_code;
  this->has_device_id_ = true;
  ESP_LOGI(TAG, "Opener Device ID: area_code=0x%04X customer_code=0x%04X reserved=0x%02X",
           id.area_code, id.customer_code, id.reserved);
}

}  // namespace garage_door
}  // namespace esphome
