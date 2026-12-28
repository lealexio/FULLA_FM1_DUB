#ifndef FULLA_PROTOCOL_H
#define FULLA_PROTOCOL_H

#include "fulla_types.h"

/* fullanet v1 over WebMIDI SysEx:
 * [0xF0] [0x7D] ['F'] ['1'] [cmd] [7-bit packed payload + CRC32] [0xF7]
 */
#define FULLANET_SYSEX_START   0xF0u
#define FULLANET_SYSEX_END     0xF7u
#define FULLANET_MFR_ID        0x7Du
#define FULLANET_TAG0          ((uint8_t)'F')
#define FULLANET_TAG1          ((uint8_t)'1')
#define FULLANET_MAX_PAYLOAD   192u

typedef enum {
    FULLANET_CMD_HELLO            = 0x01,
    FULLANET_CMD_VERSION          = 0x02,
    FULLANET_CMD_STATE            = 0x03,
    FULLANET_CMD_DIAG             = 0x04,
    FULLANET_CMD_SET_MACHINE      = 0x10,
    FULLANET_CMD_SET_MODE         = 0x11,
    FULLANET_CMD_SET_PARAM        = 0x12,
    FULLANET_CMD_SET_FX           = 0x13,
    FULLANET_CMD_SET_PRESET       = 0x14,
    FULLANET_CMD_BT_CTRL          = 0x20,
    FULLANET_CMD_ENTER_BOOTLOADER = 0x7E,
    FULLANET_CMD_RSP_OK           = 0x80,
    FULLANET_CMD_RSP_ERR          = 0xFF
} fullanet_cmd_t;

typedef struct {
    uint8_t  cmd;
    uint8_t  payload[FULLANET_MAX_PAYLOAD];
    uint16_t payload_len;
} fullanet_msg_t;

/* Encode raw command + payload + CRC32 into a MIDI-safe SysEx frame.
 * Returns frame length or 0 if out_cap is too small. */
size_t fullanet_encode(uint8_t cmd, const uint8_t *payload, uint16_t payload_len,
                       uint8_t *out_sysex, size_t out_cap);

/* Decode and CRC-verify a SysEx frame into fullanet_msg_t.
 * Returns true if valid fullanet v1 frame. */
bool fullanet_decode(const uint8_t *sysex, size_t sysex_len, fullanet_msg_t *out_msg);

#endif /* FULLA_PROTOCOL_H */
