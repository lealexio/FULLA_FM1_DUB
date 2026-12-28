#include "storage/storage.h"
#include <stdio.h>
#include <string.h>

uint32_t fulla_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

size_t fulla_storage_pack(uint16_t record_type,
                          const void *payload, size_t payload_len,
                          uint8_t *out_buf, size_t out_cap) {
    const size_t total = sizeof(fulla_record_header_t) + payload_len + sizeof(uint32_t);
    if (!out_buf || (!payload && payload_len > 0) || out_cap < total) {
        return 0;
    }

    fulla_record_header_t hdr;
    hdr.magic = FULLA_STORAGE_MAGIC;
    hdr.schema_version = FULLA_STORAGE_SCHEMA_V1;
    hdr.record_type = record_type;
    hdr.payload_len = (uint32_t)payload_len;

    memcpy(out_buf, &hdr, sizeof(hdr));
    if (payload_len > 0) {
        memcpy(out_buf + sizeof(hdr), payload, payload_len);
    }

    uint32_t crc = fulla_crc32(out_buf, sizeof(hdr) + payload_len);
    memcpy(out_buf + sizeof(hdr) + payload_len, &crc, sizeof(crc));
    return total;
}

size_t fulla_storage_unpack(const uint8_t *in_buf, size_t in_len,
                            uint16_t expected_type,
                            void *out_payload, size_t out_cap) {
    if (!in_buf || in_len < sizeof(fulla_record_header_t) + sizeof(uint32_t)) {
        return 0;
    }

    fulla_record_header_t hdr;
    memcpy(&hdr, in_buf, sizeof(hdr));

    if (hdr.magic != FULLA_STORAGE_MAGIC ||
        hdr.schema_version != FULLA_STORAGE_SCHEMA_V1 ||
        hdr.record_type != expected_type) {
        return 0;
    }

    const size_t expected_total = sizeof(hdr) + hdr.payload_len + sizeof(uint32_t);
    if (in_len < expected_total || hdr.payload_len > out_cap) {
        return 0;
    }

    uint32_t stored_crc = 0;
    memcpy(&stored_crc, in_buf + sizeof(hdr) + hdr.payload_len, sizeof(stored_crc));
    uint32_t calc_crc = fulla_crc32(in_buf, sizeof(hdr) + hdr.payload_len);
    if (stored_crc != calc_crc) {
        return 0;
    }

    if (out_payload && hdr.payload_len > 0) {
        memcpy(out_payload, in_buf + sizeof(hdr), hdr.payload_len);
    }
    return hdr.payload_len;
}

void fulla_preset_init_default(fulla_preset_t *p, uint8_t bank, uint8_t slot) {
    memset(p, 0, sizeof(*p));
    snprintf(p->name, sizeof(p->name), "B%u-P%02u DUB",
             (unsigned)((bank % 8u) + 1u), (unsigned)((slot % 8u) + 1u));
    p->machine_id = MACHINE_NJD;
    p->machine_mode = 0;
    p->echo_mode = ECHO_TAPE;
    p->rev_mode = REV_SPRING;
    p->bpm = 128.0f;

    p->machine_params[0] = 0.50f;
    p->machine_params[1] = 0.42f;
    p->machine_params[2] = 0.65f;
    p->machine_params[3] = 0.72f;
    p->machine_params[4] = 0.35f;
    p->machine_params[5] = 0.15f;
    p->machine_params[6] = 0.00f;
    p->machine_params[7] = 0.80f;

    p->echo_time_ms = 375.0f;
    p->echo_feedback = 0.62f;
    p->echo_color = 0.58f;
    p->echo_wear = 0.22f;
    p->echo_send = 0.38f;
    p->echo_to_rev = 0.28f;
    p->rev_size = 0.68f;
    p->rev_damp = 0.45f;
    p->rev_send = 0.24f;
    p->arp_mode = ARP_OFF;
}
