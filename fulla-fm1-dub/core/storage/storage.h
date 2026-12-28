#ifndef FULLA_STORAGE_H
#define FULLA_STORAGE_H

#include "fulla_types.h"
#include "machines/machine_api.h"
#include "seq/seq.h"

#define FULLA_STORAGE_MAGIC        0x42443146u /* "F1DB" little-endian */
#define FULLA_STORAGE_SCHEMA_V1    1u
#define FULLA_PRESET_NAME_LEN      12u
#define FULLA_NUM_PRESETS          64u /* 8 banks x 8 slots */

typedef enum {
    FULLA_REC_CALIB = 1,
    FULLA_REC_GLOBAL,
    FULLA_REC_PRESET,
    FULLA_REC_CRASH_LOG
} fulla_record_type_t;

typedef struct {
    uint32_t magic;
    uint16_t schema_version;
    uint16_t record_type;
    uint32_t payload_len;
    /* Followed by payload[payload_len] + uint32_t crc32 */
} fulla_record_header_t;

typedef struct {
    char     name[FULLA_PRESET_NAME_LEN];
    uint8_t  machine_id;
    uint8_t  machine_mode;
    uint8_t  echo_mode;
    uint8_t  rev_mode;
    float    bpm;
    float    machine_params[FULLA_NUM_PARAMS];
    float    echo_time_ms;
    float    echo_feedback;
    float    echo_color;
    float    echo_wear;
    float    echo_send;
    float    echo_to_rev;
    float    rev_size;
    float    rev_damp;
    float    rev_send;
    uint8_t  arp_mode;
    uint8_t  reserved[3];
    fulla_seq_step_t seq_steps[FULLA_SEQ_STEPS];
} fulla_preset_t;

typedef struct {
    bool     mono_out;
    uint8_t  bt_profile; /* 0: LIVE, 1: STABLE */
    uint8_t  brightness;
    uint8_t  reserved;
    float    master_vol;
} fulla_global_cfg_t;

uint32_t fulla_crc32(const uint8_t *data, size_t len);

/* Encode payload into F1DB + header + payload + CRC32. Returns total bytes written, or 0 on error. */
size_t fulla_storage_pack(uint16_t record_type,
                          const void *payload, size_t payload_len,
                          uint8_t *out_buf, size_t out_cap);

/* Validate header, schema and CRC32. Copies payload into out_payload. Returns payload bytes or 0. */
size_t fulla_storage_unpack(const uint8_t *in_buf, size_t in_len,
                            uint16_t expected_type,
                            void *out_payload, size_t out_cap);

void fulla_preset_init_default(fulla_preset_t *p, uint8_t bank, uint8_t slot);

#endif /* FULLA_STORAGE_H */
