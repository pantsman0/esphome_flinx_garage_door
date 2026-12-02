#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "garage_door_protocol.h"

static void assert_bytes_eq(const uint8_t *got, size_t got_len,
                            const uint8_t *exp, size_t exp_len,
                            const char *label) {
  if (got_len != exp_len || memcmp(got, exp, exp_len) != 0) {
    fprintf(stderr, "FAIL [%s]: len got=%zu exp=%zu\n", label, got_len, exp_len);
    fprintf(stderr, "  got: ");
    for (size_t i = 0; i < got_len; ++i) fprintf(stderr, "%02x ", got[i]);
    fprintf(stderr, "\n  exp: ");
    for (size_t i = 0; i < exp_len; ++i) fprintf(stderr, "%02x ", exp[i]);
    fprintf(stderr, "\n");
    exit(1);
  }
}

static void test_encoders(void) {
  uint8_t buf[GD_MAX_FRAME_LEN];
  size_t n;

  /* 0x41 Motion & Light Control */
  {
    const uint8_t exp[] = {0x23, 0x07, 0x41, 0x00, 0x01, 0x6c, 0x0d};
    n = gd_encode_control(buf, sizeof(buf), GD_ACTION_OPEN, GD_ORIGIN_DONGLE);
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_open");
    assert(gd_verify_frame(buf, n));
  }
  {
    const uint8_t exp[] = {0x23, 0x07, 0x41, 0x01, 0x01, 0x6d, 0x0d};
    n = gd_encode_control(buf, sizeof(buf), GD_ACTION_STOP, GD_ORIGIN_DONGLE);
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_stop");
  }
  {
    const uint8_t exp[] = {0x23, 0x07, 0x41, 0x02, 0x01, 0x6e, 0x0d};
    n = gd_encode_control(buf, sizeof(buf), GD_ACTION_CLOSE, GD_ORIGIN_DONGLE);
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_close");
  }
  {
    const uint8_t exp[] = {0x23, 0x07, 0x41, 0x03, 0x01, 0x6f, 0x0d};
    n = gd_encode_control(buf, sizeof(buf), GD_ACTION_PARTIAL_OPEN, GD_ORIGIN_DONGLE);
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_partial_open");
  }
  {
    const uint8_t exp[] = {0x23, 0x07, 0x41, 0xf0, 0x01, 0x5c, 0x0d};
    n = gd_encode_control(buf, sizeof(buf), GD_ACTION_LIGHT_ON, GD_ORIGIN_DONGLE);
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_light_on");
  }
  {
    const uint8_t exp[] = {0x23, 0x07, 0x41, 0xf1, 0x01, 0x5d, 0x0d};
    n = gd_encode_control(buf, sizeof(buf), GD_ACTION_LIGHT_OFF, GD_ORIGIN_DONGLE);
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_light_off");
  }

  /* 0x45 & 0x46 Queries */
  {
    const uint8_t exp[] = {0x23, 0x06, 0x45, 0xa5, 0x13, 0x0d};
    n = gd_encode_query_params(buf, sizeof(buf));
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_query_params");
  }
  {
    const uint8_t exp[] = {0x23, 0x06, 0x46, 0xff, 0x6e, 0x0d};
    n = gd_encode_query_device_id(buf, sizeof(buf));
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_query_device_id");
  }

  /* 0x52 Auto-Close */
  {
    const uint8_t exp[] = {0x23, 0x07, 0x52, 0x10, 0x00, 0x8c, 0x0d};
    n = gd_encode_set_autoclose(buf, sizeof(buf), false);
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_autoclose_off");
  }
  {
    const uint8_t exp[] = {0x23, 0x07, 0x52, 0x14, 0x00, 0x90, 0x0d};
    n = gd_encode_set_autoclose(buf, sizeof(buf), true);
    assert_bytes_eq(buf, n, exp, sizeof(exp), "encode_autoclose_on");
  }

  /* 0x54 LED Auto-Off Timer (1, 3, 5, 6, 7, 9 min) */
  {
    const struct {
      uint8_t mins;
      uint8_t frame[7];
    } cases[] = {
        {1, {0x23, 0x07, 0x54, 0x0a, 0x00, 0x88, 0x0d}},
        {3, {0x23, 0x07, 0x54, 0x1e, 0x00, 0x9c, 0x0d}},
        {5, {0x23, 0x07, 0x54, 0x32, 0x00, 0xb0, 0x0d}},
        {6, {0x23, 0x07, 0x54, 0x3c, 0x00, 0xba, 0x0d}},
        {7, {0x23, 0x07, 0x54, 0x46, 0x00, 0xc4, 0x0d}},
        {9, {0x23, 0x07, 0x54, 0x5a, 0x00, 0xd8, 0x0d}},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
      n = gd_encode_set_led_timer_minutes(buf, sizeof(buf), cases[i].mins);
      assert_bytes_eq(buf, n, cases[i].frame, 7, "encode_led_timer");
    }
    /* Overflow guard */
    assert(gd_encode_set_led_timer_minutes(buf, sizeof(buf), 26) == 0u);
    /* Capacity guard */
    assert(gd_encode_set_led_timer_minutes(buf, 6, 5) == 0u);
  }

  /* 0x56 Partial Open Presets */
  {
    const uint8_t exp_off[] = {0x23, 0x07, 0x56, 0x00, 0x00, 0x80, 0x0d};
    const uint8_t exp_8cm[] = {0x23, 0x07, 0x56, 0x03, 0x00, 0x83, 0x0d};
    const uint8_t exp_12cm[] = {0x23, 0x07, 0x56, 0x04, 0x00, 0x84, 0x0d};
    assert_bytes_eq(buf, gd_encode_set_partial_open(buf, sizeof(buf), GD_PARTIAL_OPEN_OFF),
                    exp_off, sizeof(exp_off), "encode_partial_off");
    assert_bytes_eq(buf, gd_encode_set_partial_open(buf, sizeof(buf), GD_PARTIAL_OPEN_8CM),
                    exp_8cm, sizeof(exp_8cm), "encode_partial_8cm");
    assert_bytes_eq(buf, gd_encode_set_partial_open(buf, sizeof(buf), GD_PARTIAL_OPEN_12CM),
                    exp_12cm, sizeof(exp_12cm), "encode_partial_12cm");
  }
}

static void test_decoders(void) {
  gd_frame_t f;

  /* 0x45 before PE beam (from serial_log.txt) */
  {
    const uint8_t raw[] = {0x40, 0x17, 0x45, 0x06, 0x6b, 0x01, 0x65, 0x01, 0x03, 0x1e, 0x00, 0x00,
                           0x01, 0x00, 0x00, 0x01, 0x09, 0x06, 0x11, 0x02, 0xf1, 0xaa, 0x0d};
    assert(gd_decode_frame(raw, sizeof(raw), &f) == GD_PARSE_OK);
    assert(f.command == GD_CMD_PARAMS);
    assert(f.data.params.service_cycles_remaining == 1643);
    assert(f.data.params.cycles_completed == 357);
    assert(f.data.params.led_timeout_tenths_min == 30);
    assert(f.data.params.pe_beam_status == GD_PE_BEAM_NOT_INSTALLED);
    assert(!f.data.params.pe_beam_installed);
    assert(f.data.params.autoclose_raw == GD_AUTOCLOSE_STATUS_OFF);
    assert(!f.data.params.autoclose_enabled);
    assert(f.data.params.partial_open_preset == GD_PARTIAL_OPEN_OFF);
    assert(f.data.params.position_pct == 0);
    assert(f.data.params.motor_state == GD_MOTOR_STOPPED);
    assert(!f.data.params.light_on);
  }

  /* 0x45 with PE beam installed & Auto-Close ON (from filtered_autoclose_on_off.txt) */
  {
    const uint8_t raw[] = {0x40, 0x17, 0x45, 0x06, 0x47, 0x01, 0x89, 0x01, 0x03, 0x5a, 0x55, 0x04,
                           0x01, 0x00, 0x00, 0x01, 0x09, 0x06, 0x11, 0x02, 0xf0, 0x3e, 0x0d};
    assert(gd_decode_frame(raw, sizeof(raw), &f) == GD_PARSE_OK);
    assert(f.data.params.service_cycles_remaining == 1607);
    assert(f.data.params.cycles_completed == 393);
    assert(f.data.params.led_timeout_tenths_min == 90);
    assert(f.data.params.pe_beam_status == GD_PE_BEAM_INSTALLED);
    assert(f.data.params.pe_beam_installed);
    assert(f.data.params.autoclose_raw == GD_AUTOCLOSE_STATUS_ON);
    assert(f.data.params.autoclose_enabled);
    assert(f.data.params.light_on);
  }

  /* 0x45 with Partial Open 12 cm (from filtered_partial_open_8_12cm_off.txt) */
  {
    const uint8_t raw[] = {0x40, 0x17, 0x45, 0x06, 0x47, 0x01, 0x89, 0x01, 0x03, 0x5a, 0x55, 0x00,
                           0x01, 0x04, 0x00, 0x01, 0x09, 0x06, 0x11, 0x02, 0xf0, 0x3e, 0x0d};
    assert(gd_decode_frame(raw, sizeof(raw), &f) == GD_PARSE_OK);
    assert(f.data.params.partial_open_preset == GD_PARTIAL_OPEN_12CM);
    assert(!f.data.params.autoclose_enabled);
  }

  /* 0x46 Hardware IDs */
  {
    const uint8_t raw[] = {0x40, 0x0a, 0x46, 0x00, 0x01, 0x00, 0x92, 0x00, 0x23, 0x0d};
    assert(gd_decode_frame(raw, sizeof(raw), &f) == GD_PARSE_OK);
    assert(f.command == GD_CMD_DEVICE_ID);
    assert(f.data.device_id.area_code == 0x0001);
    assert(f.data.device_id.customer_code == 0x0092);
    assert(f.data.device_id.reserved == 0x00);
  }

  /* 0x49 Partial Open Telemetry (from filtered_do_partial_open.txt) */
  {
    const uint8_t raw[] = {0x40, 0x11, 0x49, 0x01, 0xf0, 0x06, 0x47, 0x01, 0x89,
                           0x6b, 0x1d, 0x00, 0x00, 0x04, 0xff, 0xed, 0x0d};
    assert(gd_decode_frame(raw, sizeof(raw), &f) == GD_PARSE_OK);
    assert(f.command == GD_CMD_TELEMETRY);
    assert(f.data.telemetry.motor_state == GD_MOTOR_STOPPED);
    assert(f.data.telemetry.light_on);
    assert(f.data.telemetry.encoder_position == 0x6b1d);
    assert(f.data.telemetry.motor_load == 0x0000);
    assert(f.data.telemetry.position_pct == 4);
    assert(f.data.telemetry.origin == GD_ORIGIN_LIMIT);
  }

  /* Bad checksum rejection */
  {
    const uint8_t raw[] = {0x40, 0x07, 0x52, 0x14, 0x00, 0xFF, 0x0d};
    assert(gd_decode_frame(raw, sizeof(raw), &f) == GD_PARSE_ERR_CHECKSUM);
  }
}

static void test_streaming_resync(void) {
  gd_parser_t parser;
  gd_frame_t frame;
  gd_parser_init(&parser);

  /* Noise + false 0x40 with bad length + truncated corrupt frame containing an embedded valid ACK */
  const uint8_t stream[] = {
      0xaa, 0xbb,                   /* leading noise */
      0x40, 0x01,                   /* false header + invalid length (<5) */
      0x40, 0x09, 0x99,             /* false header + length 9, truncated with embedded real frame: */
      0x40, 0x07, 0x52, 0x14, 0x00, 0xad, 0x0d, /* real 7-byte 0x52 ACK */
      0x40, 0x07, 0x41, 0x03, 0x01, 0x8c, 0x0d, /* real 7-byte 0x41 ACK */
  };

  int decoded = 0;
  uint8_t cmds[4] = {0};
  for (size_t i = 0; i < sizeof(stream); ++i) {
    if (gd_parser_feed(&parser, stream[i], &frame) == GD_PARSE_OK) {
      assert(decoded < 4);
      cmds[decoded++] = frame.command;
    }
  }
  assert(decoded == 2);
  assert(cmds[0] == GD_CMD_AUTOCLOSE);
  assert(cmds[1] == GD_CMD_CONTROL);
}

static size_t parse_hex_bytes(const char *s, uint8_t *out, size_t max_len) {
  size_t count = 0;
  while (*s && count < max_len) {
    while (*s && isspace((unsigned char) *s)) ++s;
    if (!isxdigit((unsigned char) s[0]) || !isxdigit((unsigned char) s[1])) break;
    char pair[3] = {s[0], s[1], '\0'};
    out[count++] = (uint8_t) strtoul(pair, NULL, 16);
    s += 2;
  }
  return count;
}

static int replay_log_file(const char *path) {
  FILE *fp = fopen(path, "r");
  assert(fp != NULL);

  gd_parser_t parser;
  gd_parser_init(&parser);

  char line[1024];
  int rx_count = 0;
  int tx_count = 0;
  while (fgets(line, sizeof(line), fp) != NULL) {
    const char *rx = strstr(line, "new_motor_revice:");
    if (rx != NULL) {
      uint8_t raw[64];
      const size_t n = parse_hex_bytes(rx + strlen("new_motor_revice:"), raw, sizeof(raw));
      assert(n >= GD_MIN_FRAME_LEN);
      assert(gd_verify_frame(raw, n));

      int got_ok = 0;
      gd_frame_t frame;
      for (size_t i = 0; i < n; ++i) {
        const gd_parse_status_t st = gd_parser_feed(&parser, raw[i], &frame);
        if (st == GD_PARSE_OK) {
          got_ok = 1;
        }
      }
      assert(got_ok == 1);
      rx_count++;
    }
    const char *tx = strstr(line, "new_motor_send:");
    if (tx != NULL) {
      uint8_t raw[64];
      const size_t n = parse_hex_bytes(tx + strlen("new_motor_send:"), raw, sizeof(raw));
      assert(n >= GD_MIN_FRAME_LEN);
      assert(gd_verify_frame(raw, n));
      tx_count++;
    }
  }
  fclose(fp);
  printf("  replayed %-42s : %3d TX, %3d RX frames OK\n", path, tx_count, rx_count);
  return rx_count;
}

int main(void) {
  test_encoders();
  test_decoders();
  test_streaming_resync();

  const char *logs[] = {
      "/home/philip/garage_door/serial_log.txt",
      "/home/philip/garage_door/filtered_autoclose_on_off.txt",
      "/home/philip/garage_door/filtered_do_partial_open.txt",
      "/home/philip/garage_door/filtered_led_off_delay_5_3_1_9min.txt",
      "/home/philip/garage_door/filtered_led_set_on_7_6_9min.txt",
      "/home/philip/garage_door/filtered_partial_open_8_12cm_off.txt",
  };
  int total_rx = 0;
  for (size_t i = 0; i < sizeof(logs) / sizeof(logs[0]); ++i) {
    total_rx += replay_log_file(logs[i]);
  }
  printf("ALL TESTS PASSED (%d real RX frames decoded)\n", total_rx);
  return 0;
}
