/**
 * @file garage_door_protocol.c
 * @brief Pure C99 implementation of the garage door opener UART protocol.
 */

#include "garage_door_protocol.h"

#include <string.h>

static uint16_t read_u16_be(const uint8_t *p) {
  return (uint16_t) (((uint16_t) p[0] << 8u) | (uint16_t) p[1]);
}

uint8_t gd_calc_checksum(const uint8_t *data, size_t len) {
  uint32_t sum = 0u;
  if (data == NULL) {
    return 0u;
  }
  for (size_t i = 0u; i < len; ++i) {
    sum += data[i];
  }
  return (uint8_t) (sum & 0xFFu);
}

bool gd_verify_frame(const uint8_t *frame, size_t len) {
  if (frame == NULL || len < GD_MIN_FRAME_LEN || len > GD_MAX_FRAME_LEN) {
    return false;
  }
  if (frame[0] != GD_HEADER_TX && frame[0] != GD_HEADER_RX) {
    return false;
  }
  if ((size_t) frame[1] != len) {
    return false;
  }
  if (frame[len - 1u] != GD_TRAILER) {
    return false;
  }
  return frame[len - 2u] == gd_calc_checksum(frame, len - 2u);
}

size_t gd_encode_frame(uint8_t *out, size_t out_cap, uint8_t cmd,
                       const uint8_t *payload, size_t payload_len) {
  const size_t total_len = GD_MIN_FRAME_LEN + payload_len;
  if (out == NULL || total_len > out_cap || total_len > GD_MAX_FRAME_LEN) {
    return 0u;
  }
  if (payload_len > 0u && payload == NULL) {
    return 0u;
  }

  out[0] = GD_HEADER_TX;
  out[1] = (uint8_t) total_len;
  out[2] = cmd;
  if (payload_len > 0u) {
    memcpy(&out[3], payload, payload_len);
  }
  out[total_len - 2u] = gd_calc_checksum(out, total_len - 2u);
  out[total_len - 1u] = GD_TRAILER;
  return total_len;
}

size_t gd_encode_control(uint8_t *out, size_t out_cap, gd_action_t action, uint8_t origin) {
  const uint8_t payload[2] = {(uint8_t) action, origin};
  return gd_encode_frame(out, out_cap, (uint8_t) GD_CMD_CONTROL, payload, sizeof(payload));
}

size_t gd_encode_query_params(uint8_t *out, size_t out_cap) {
  const uint8_t payload[1] = {GD_QUERY_PARAMS_MAGIC};
  return gd_encode_frame(out, out_cap, (uint8_t) GD_CMD_PARAMS, payload, sizeof(payload));
}

size_t gd_encode_query_device_id(uint8_t *out, size_t out_cap) {
  const uint8_t payload[1] = {GD_QUERY_DEVICE_ID_MAGIC};
  return gd_encode_frame(out, out_cap, (uint8_t) GD_CMD_DEVICE_ID, payload, sizeof(payload));
}

size_t gd_encode_set_autoclose(uint8_t *out, size_t out_cap, bool enabled) {
  return gd_encode_set_autoclose_raw(out, out_cap,
                                     enabled ? GD_AUTOCLOSE_CMD_ON : GD_AUTOCLOSE_CMD_OFF);
}

size_t gd_encode_set_autoclose_raw(uint8_t *out, size_t out_cap, uint8_t mode) {
  const uint8_t payload[2] = {mode, 0x00u};
  return gd_encode_frame(out, out_cap, (uint8_t) GD_CMD_AUTOCLOSE, payload, sizeof(payload));
}

size_t gd_encode_set_led_timer_tenths(uint8_t *out, size_t out_cap, uint8_t tenths_min) {
  const uint8_t payload[2] = {tenths_min, 0x00u};
  return gd_encode_frame(out, out_cap, (uint8_t) GD_CMD_LED_TIMER, payload, sizeof(payload));
}

size_t gd_encode_set_led_timer_minutes(uint8_t *out, size_t out_cap, uint8_t minutes) {
  if (minutes > 25u) {
    return 0u; /* Prevent uint8_t overflow on minutes * 10 */
  }
  return gd_encode_set_led_timer_tenths(out, out_cap, (uint8_t) (minutes * 10u));
}

size_t gd_encode_set_partial_open(uint8_t *out, size_t out_cap, uint8_t preset) {
  const uint8_t payload[2] = {preset, 0x00u};
  return gd_encode_frame(out, out_cap, (uint8_t) GD_CMD_PARTIAL_OPEN, payload, sizeof(payload));
}

gd_parse_status_t gd_decode_frame(const uint8_t *frame, size_t len, gd_frame_t *out) {
  if (frame == NULL || out == NULL || len < GD_MIN_FRAME_LEN || len > GD_MAX_FRAME_LEN) {
    return GD_PARSE_ERR_FRAMING;
  }
  if (frame[0] != GD_HEADER_RX || (size_t) frame[1] != len || frame[len - 1u] != GD_TRAILER) {
    return GD_PARSE_ERR_FRAMING;
  }
  if (frame[len - 2u] != gd_calc_checksum(frame, len - 2u)) {
    return GD_PARSE_ERR_CHECKSUM;
  }

  memset(out, 0, sizeof(*out));
  out->header = frame[0];
  out->length = frame[1];
  out->command = frame[2];

  switch (out->command) {
    case GD_CMD_CONTROL:
      if (len != GD_LEN_CONTROL) {
        return GD_PARSE_ERR_UNKNOWN_CMD;
      }
      out->data.control_ack.action = frame[3];
      out->data.control_ack.status = frame[4];
      return GD_PARSE_OK;

    case GD_CMD_TELEMETRY:
      if (len != GD_LEN_TELEMETRY) {
        return GD_PARSE_ERR_UNKNOWN_CMD;
      }
      out->data.telemetry.motor_state = frame[3];
      out->data.telemetry.light_state = frame[4];
      out->data.telemetry.light_on = (frame[4] == GD_LIGHT_ON);
      out->data.telemetry.service_cycles_remaining = read_u16_be(&frame[5]);
      out->data.telemetry.cycles_completed = read_u16_be(&frame[7]);
      out->data.telemetry.encoder_position = read_u16_be(&frame[9]);
      out->data.telemetry.motor_load = read_u16_be(&frame[11]);
      out->data.telemetry.position_pct = frame[13];
      out->data.telemetry.origin = frame[14];
      return GD_PARSE_OK;

    case GD_CMD_PARAMS:
      if (len != GD_LEN_PARAMS_RESP) {
        return GD_PARSE_ERR_UNKNOWN_CMD;
      }
      out->data.params.service_cycles_remaining = read_u16_be(&frame[3]);
      out->data.params.cycles_completed = read_u16_be(&frame[5]);
      out->data.params.unknown_0 = frame[7];
      out->data.params.unknown_1 = frame[8];
      out->data.params.led_timeout_tenths_min = frame[9];
      out->data.params.pe_beam_status = frame[10];
      out->data.params.pe_beam_installed = (frame[10] == GD_PE_BEAM_INSTALLED);
      out->data.params.autoclose_raw = frame[11];
      out->data.params.autoclose_enabled = ((frame[11] & GD_AUTOCLOSE_STATUS_ON) != 0u);
      out->data.params.unknown_4 = frame[12];
      out->data.params.partial_open_preset = frame[13];
      out->data.params.position_pct = frame[14];
      out->data.params.motor_state = frame[15];
      out->data.params.unknown_5 = frame[16];
      out->data.params.unknown_6 = frame[17];
      out->data.params.unknown_7 = frame[18];
      out->data.params.unknown_8 = frame[19];
      out->data.params.light_state = frame[20];
      out->data.params.light_on = (frame[20] == GD_LIGHT_ON);
      return GD_PARSE_OK;

    case GD_CMD_DEVICE_ID:
      if (len != GD_LEN_DEVICE_ID_RESP) {
        return GD_PARSE_ERR_UNKNOWN_CMD;
      }
      out->data.device_id.area_code = read_u16_be(&frame[3]);
      out->data.device_id.customer_code = read_u16_be(&frame[5]);
      out->data.device_id.reserved = frame[7];
      return GD_PARSE_OK;

    case GD_CMD_AUTOCLOSE:
    case GD_CMD_LED_TIMER:
    case GD_CMD_PARTIAL_OPEN:
      if (len != GD_LEN_SETTING) {
        return GD_PARSE_ERR_UNKNOWN_CMD;
      }
      out->data.setting_ack.value = frame[3];
      out->data.setting_ack.param2 = frame[4];
      return GD_PARSE_OK;

    default:
      return GD_PARSE_ERR_UNKNOWN_CMD;
  }
}

void gd_parser_init(gd_parser_t *parser) {
  gd_parser_reset(parser);
}

void gd_parser_reset(gd_parser_t *parser) {
  if (parser == NULL) {
    return;
  }
  parser->pos = 0u;
  parser->expected_len = 0u;
}

static void gd_parser_shift(gd_parser_t *parser, size_t drop) {
  if (drop >= parser->pos) {
    gd_parser_reset(parser);
    return;
  }
  const size_t remaining = parser->pos - drop;
  memmove(parser->buf, &parser->buf[drop], remaining);
  parser->pos = remaining;
  parser->expected_len = 0u;
}

static void gd_parser_resync(gd_parser_t *parser, size_t start_idx) {
  size_t i = start_idx;
  while (i < parser->pos) {
    if (parser->buf[i] == GD_HEADER_RX) {
      gd_parser_shift(parser, i);
      if (parser->pos >= 2u) {
        const uint8_t len = parser->buf[1];
        if (len >= GD_MIN_FRAME_LEN && len <= GD_MAX_FRAME_LEN) {
          parser->expected_len = len;
          return;
        }
        /* Invalid length byte after 0x40; skip this 0x40 and continue scanning */
        i = 1u;
        continue;
      }
      return;
    }
    ++i;
  }
  gd_parser_reset(parser);
}

gd_parse_status_t gd_parser_feed(gd_parser_t *parser, uint8_t byte, gd_frame_t *out_frame) {
  if (parser == NULL || out_frame == NULL) {
    return GD_PARSE_ERR_FRAMING;
  }

  /* Wait for RX header byte (0x40) */
  if (parser->pos == 0u) {
    if (byte != GD_HEADER_RX) {
      return GD_PARSE_INCOMPLETE;
    }
    parser->buf[0] = byte;
    parser->pos = 1u;
    parser->expected_len = 0u;
    return GD_PARSE_INCOMPLETE;
  }

  /* Second byte is total frame length */
  if (parser->pos == 1u) {
    if (byte < GD_MIN_FRAME_LEN || byte > GD_MAX_FRAME_LEN) {
      if (byte == GD_HEADER_RX) {
        parser->buf[0] = byte;
        parser->pos = 1u;
      } else {
        gd_parser_reset(parser);
      }
      return GD_PARSE_ERR_FRAMING;
    }
    parser->buf[1] = byte;
    parser->pos = 2u;
    parser->expected_len = byte;
    return GD_PARSE_INCOMPLETE;
  }

  /* Guard against buffer overflow */
  if (parser->pos >= GD_MAX_FRAME_LEN) {
    gd_parser_reset(parser);
    return GD_PARSE_ERR_FRAMING;
  }

  /* Accumulate remaining bytes up to expected_len */
  parser->buf[parser->pos++] = byte;

  if (parser->pos < (size_t) parser->expected_len) {
    return GD_PARSE_INCOMPLETE;
  }

  /* Full candidate frame received; decode and resync if needed */
  gd_parse_status_t last_err = GD_PARSE_ERR_FRAMING;
  while (parser->expected_len > 0u && parser->pos >= (size_t) parser->expected_len) {
    const size_t frame_len = (size_t) parser->expected_len;
    const gd_parse_status_t status = gd_decode_frame(parser->buf, frame_len, out_frame);
    if (status == GD_PARSE_OK || status == GD_PARSE_ERR_UNKNOWN_CMD) {
      gd_parser_resync(parser, frame_len);
      return status;
    }
    last_err = status;
    gd_parser_resync(parser, 1u);
  }
  return last_err;
}
