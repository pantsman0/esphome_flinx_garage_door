/**
 * @file garage_door_protocol.h
 * @brief Pure C99 binary UART protocol library for the garage door opener controller.
 *
 * Implements frame encoding, checksum validation, decoding, and streaming
 * byte-by-byte parsing for the 0x23 / 0x40 serial protocol documented in PROTOCOL.md.
 *
 * Frame layout:
 *   [Header (1B)] [Length (1B)] [Command (1B)] [Payload (0..18B)] [Checksum (1B)] [Trailer (1B)]
 *
 *   Header   : 0x23 ('#') Master -> Opener, 0x40 ('@') Opener -> Master
 *   Length   : Total frame length in bytes (Header through Trailer inclusive)
 *   Command  : Uppercase ASCII command ID (0x41, 0x45, 0x46, 0x49, 0x52, 0x54, 0x56)
 *   Checksum : 8-bit sum modulo 256 of bytes [0 .. Length - 3]
 *   Trailer  : 0x0D ('\r')
 */

#ifndef GARAGE_DOOR_PROTOCOL_H
#define GARAGE_DOOR_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Framing constants */
#define GD_HEADER_TX 0x23u /**< Master -> Opener ('#') */
#define GD_HEADER_RX 0x40u /**< Opener -> Master ('@') */
#define GD_TRAILER   0x0Du /**< Frame terminator ('\r') */

#define GD_MIN_FRAME_LEN 5u
#define GD_MAX_FRAME_LEN 32u

/* Known packet lengths */
#define GD_LEN_CONTROL        7u  /**< 0x41 request & ACK */
#define GD_LEN_QUERY_REQ      6u  /**< 0x45 / 0x46 request */
#define GD_LEN_PARAMS_RESP    23u /**< 0x45 full parameters response */
#define GD_LEN_DEVICE_ID_RESP 10u /**< 0x46 hardware ID response */
#define GD_LEN_TELEMETRY      17u /**< 0x49 unsolicited telemetry broadcast */
#define GD_LEN_SETTING        7u  /**< 0x52 / 0x54 / 0x56 request & ACK */

/* Query magic bytes */
#define GD_QUERY_PARAMS_MAGIC    0xA5u
#define GD_QUERY_DEVICE_ID_MAGIC 0xFFu

/* Auto-close command/status encoding */
#define GD_AUTOCLOSE_CMD_FLAG    0x10u /**< Bit 4 set on 0x52 write commands */
#define GD_AUTOCLOSE_STATUS_OFF  0x00u
#define GD_AUTOCLOSE_STATUS_ON   0x04u
#define GD_AUTOCLOSE_CMD_OFF     (GD_AUTOCLOSE_CMD_FLAG | GD_AUTOCLOSE_STATUS_OFF) /**< 0x10 */
#define GD_AUTOCLOSE_CMD_ON      (GD_AUTOCLOSE_CMD_FLAG | GD_AUTOCLOSE_STATUS_ON)  /**< 0x14 */

/* PE safety beam status constants (0x45 byte 0x0A) */
#define GD_PE_BEAM_NOT_INSTALLED 0x00u
#define GD_PE_BEAM_INSTALLED     0x55u

/* LED timer limits (units of 0.1 minutes = 6 seconds) */
#define GD_LED_TIMER_MIN_MINUTES 1u
#define GD_LED_TIMER_MAX_MINUTES 9u

/** UART command IDs (ASCII uppercase characters). */
typedef enum {
  GD_CMD_CONTROL      = 0x41u, /**< 'A': Motion & accessory control */
  GD_CMD_PARAMS       = 0x45u, /**< 'E': Full parameters & status query */
  GD_CMD_DEVICE_ID    = 0x46u, /**< 'F': Hardware area & customer code query */
  GD_CMD_TELEMETRY    = 0x49u, /**< 'I': Unsolicited real-time telemetry broadcast */
  GD_CMD_AUTOCLOSE    = 0x52u, /**< 'R': Set auto-close mode */
  GD_CMD_LED_TIMER    = 0x54u, /**< 'T': Set courtesy LED auto-off timer */
  GD_CMD_PARTIAL_OPEN = 0x56u, /**< 'V': Set partial open (ventilation) height preset */
} gd_command_t;

/** Action codes for command 0x41 ('A'). */
typedef enum {
  GD_ACTION_OPEN         = 0x00u,
  GD_ACTION_STOP         = 0x01u,
  GD_ACTION_CLOSE        = 0x02u,
  GD_ACTION_PARTIAL_OPEN = 0x03u,
  GD_ACTION_LIGHT_ON     = 0xF0u,
  GD_ACTION_LIGHT_OFF    = 0xF1u, /**< Inferred by symmetry with light status enum */
} gd_action_t;

/** Motor motion state (0x49 byte 3, 0x45 byte 15). */
typedef enum {
  GD_MOTOR_OPENING = 0x00u,
  GD_MOTOR_STOPPED = 0x01u,
  GD_MOTOR_CLOSING = 0x02u,
} gd_motor_state_t;

/** Courtesy light state (0x49 byte 4, 0x45 byte 20). */
typedef enum {
  GD_LIGHT_ON  = 0xF0u,
  GD_LIGHT_OFF = 0xF1u,
} gd_light_state_t;

/** Trigger origin byte (0x41 byte 4, 0x49 byte 14). */
typedef enum {
  GD_ORIGIN_DONGLE = 0x01u,
  GD_ORIGIN_REMOTE = 0x02u,
  GD_ORIGIN_LIMIT  = 0xFFu,
} gd_origin_t;

/** Partial open height presets (0x56 byte 3, 0x45 byte 13). */
typedef enum {
  GD_PARTIAL_OPEN_OFF  = 0x00u,
  GD_PARTIAL_OPEN_8CM  = 0x03u,
  GD_PARTIAL_OPEN_12CM = 0x04u,
} gd_partial_open_preset_t;

/** Frame decode / parser result codes. */
typedef enum {
  GD_PARSE_INCOMPLETE      = 0,  /**< Need more bytes */
  GD_PARSE_OK              = 1,  /**< Valid known frame decoded */
  GD_PARSE_ERR_CHECKSUM    = -1, /**< Checksum mismatch */
  GD_PARSE_ERR_FRAMING     = -2, /**< Invalid header, length, or trailer */
  GD_PARSE_ERR_UNKNOWN_CMD = -3, /**< Valid framing/checksum, unrecognized command or length */
} gd_parse_status_t;

/** Decoded 0x41 ('A') control ACK. */
typedef struct {
  uint8_t action;
  uint8_t status; /**< 0x01 = Acknowledged */
} gd_control_ack_t;

/** Decoded 0x49 ('I') real-time telemetry broadcast. */
typedef struct {
  uint8_t  motor_state;              /**< gd_motor_state_t */
  uint8_t  light_state;              /**< gd_light_state_t (0xF0=ON, 0xF1=OFF) */
  bool     light_on;                 /**< true when light_state == GD_LIGHT_ON */
  uint16_t service_cycles_remaining; /**< Big-endian uint16 */
  uint16_t cycles_completed;         /**< Big-endian uint16 */
  uint16_t encoder_position;         /**< Absolute Hall/encoder ticks */
  uint16_t motor_load;               /**< Instantaneous speed / current indicator */
  uint8_t  position_pct;             /**< 0 (closed) .. 100 (open) */
  uint8_t  origin;                   /**< gd_origin_t */
} gd_telemetry_t;

/** Decoded 0x45 ('E') full parameters & status response. */
typedef struct {
  uint16_t service_cycles_remaining;
  uint16_t cycles_completed;
  uint8_t  led_timeout_tenths_min; /**< Units of 0.1 min (6 s), e.g. 50 = 5.0 min */
  uint8_t  pe_beam_status;         /**< 0x00 = Not installed, 0x55 = Installed/active */
  bool     pe_beam_installed;      /**< true when pe_beam_status == GD_PE_BEAM_INSTALLED */
  uint8_t  autoclose_raw;          /**< 0x00 = OFF, 0x04 = ON */
  bool     autoclose_enabled;      /**< true when (autoclose_raw & 0x04) != 0 */
  uint8_t  partial_open_preset;    /**< gd_partial_open_preset_t (0x00, 0x03, 0x04) */
  uint8_t  position_pct;           /**< 0 (closed) .. 100 (open) */
  uint8_t  motor_state;            /**< gd_motor_state_t */
  uint8_t  light_state;            /**< gd_light_state_t */
  bool     light_on;               /**< true when light_state == GD_LIGHT_ON */
  uint8_t  unknown_0;              /**< Offset 0x07 (observed 0x01) */
  uint8_t  unknown_1;              /**< Offset 0x08 (observed 0x03) */
  uint8_t  unknown_4;              /**< Offset 0x0C (observed 0x01) */
  uint8_t  unknown_5;              /**< Offset 0x10 (observed 0x09) */
  uint8_t  unknown_6;              /**< Offset 0x11 (observed 0x06) */
  uint8_t  unknown_7;              /**< Offset 0x12 (observed 0x11) */
  uint8_t  unknown_8;              /**< Offset 0x13 (observed 0x02) */
} gd_params_t;

/** Decoded 0x46 ('F') hardware identifiers response. */
typedef struct {
  uint16_t area_code;
  uint16_t customer_code;
  uint8_t  reserved;
} gd_device_id_t;

/** Decoded 0x52 / 0x54 / 0x56 setting ACK. */
typedef struct {
  uint8_t value;  /**< Byte 3 echoed value */
  uint8_t param2; /**< Byte 4 echoed value (0x00) */
} gd_setting_ack_t;

/** Tagged union representing any decoded opener-to-master frame. */
typedef struct {
  uint8_t header;
  uint8_t length;
  uint8_t command; /**< gd_command_t */
  union {
    gd_control_ack_t control_ack;
    gd_telemetry_t   telemetry;
    gd_params_t      params;
    gd_device_id_t   device_id;
    gd_setting_ack_t setting_ack;
  } data;
} gd_frame_t;

/** Stateful streaming byte-by-byte UART frame parser. */
typedef struct {
  uint8_t buf[GD_MAX_FRAME_LEN];
  size_t  pos;
  uint8_t expected_len;
} gd_parser_t;

/* -------------------------------------------------------------------------- */
/* Checksum & Frame Verification                                              */
/* -------------------------------------------------------------------------- */

/**
 * @brief Calculates 8-bit sum modulo 256 over @p data[0..len-1].
 */
uint8_t gd_calc_checksum(const uint8_t *data, size_t len);

/**
 * @brief Verifies header (0x23 or 0x40), length, checksum, and 0x0D trailer.
 */
bool gd_verify_frame(const uint8_t *frame, size_t len);

/* -------------------------------------------------------------------------- */
/* Frame Encoders (Master -> Opener, Header 0x23)                             */
/* -------------------------------------------------------------------------- */

/**
 * @brief Generic master-to-opener frame encoder.
 * @return Total bytes written to @p out, or 0 on invalid arguments / insufficient capacity.
 */
size_t gd_encode_frame(uint8_t *out, size_t out_cap, uint8_t cmd,
                       const uint8_t *payload, size_t payload_len);

/**
 * @brief Encodes command 0x41 ('A') motion or courtesy light control.
 */
size_t gd_encode_control(uint8_t *out, size_t out_cap, gd_action_t action, uint8_t origin);

/**
 * @brief Encodes command 0x45 ('E') full parameters & status query (23 06 45 A5 13 0D).
 */
size_t gd_encode_query_params(uint8_t *out, size_t out_cap);

/**
 * @brief Encodes command 0x46 ('F') device identifiers query (23 06 46 FF 6E 0D).
 */
size_t gd_encode_query_device_id(uint8_t *out, size_t out_cap);

/**
 * @brief Encodes command 0x52 ('R') auto-close enable/disable (0x14=ON, 0x10=OFF).
 */
size_t gd_encode_set_autoclose(uint8_t *out, size_t out_cap, bool enabled);

/**
 * @brief Encodes command 0x52 ('R') with a raw mode byte.
 */
size_t gd_encode_set_autoclose_raw(uint8_t *out, size_t out_cap, uint8_t mode);

/**
 * @brief Encodes command 0x54 ('T') LED auto-off delay in units of 0.1 minutes (6 s).
 */
size_t gd_encode_set_led_timer_tenths(uint8_t *out, size_t out_cap, uint8_t tenths_min);

/**
 * @brief Encodes command 0x54 ('T') LED auto-off delay in whole minutes (1..25 -> *10).
 */
size_t gd_encode_set_led_timer_minutes(uint8_t *out, size_t out_cap, uint8_t minutes);

/**
 * @brief Encodes command 0x56 ('V') partial open height preset (0x00=OFF, 0x03=8cm, 0x04=12cm).
 */
size_t gd_encode_set_partial_open(uint8_t *out, size_t out_cap, uint8_t preset);

/* -------------------------------------------------------------------------- */
/* Frame Decoder & Streaming Parser (Opener -> Master, Header 0x40)           */
/* -------------------------------------------------------------------------- */

/**
 * @brief Decodes a complete opener-to-master frame into @p out.
 */
gd_parse_status_t gd_decode_frame(const uint8_t *frame, size_t len, gd_frame_t *out);

/**
 * @brief Initializes a streaming frame parser.
 */
void gd_parser_init(gd_parser_t *parser);

/**
 * @brief Resets the streaming frame parser state.
 */
void gd_parser_reset(gd_parser_t *parser);

/**
 * @brief Feeds a single received UART byte into the streaming parser.
 *
 * Automatically synchronizes on 0x40 headers and resynchronizes on framing or
 * checksum errors without losing embedded valid frames.
 *
 * @param parser    Parser instance
 * @param byte      Incoming UART byte
 * @param out_frame Populated when return value is GD_PARSE_OK
 * @return GD_PARSE_INCOMPLETE, GD_PARSE_OK, or a negative error code
 */
gd_parse_status_t gd_parser_feed(gd_parser_t *parser, uint8_t byte, gd_frame_t *out_frame);

#ifdef __cplusplus
}
#endif

#endif /* GARAGE_DOOR_PROTOCOL_H */
