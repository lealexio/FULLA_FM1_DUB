#include "protocol/fullanet.h"
#include "storage/storage.h"
#include <string.h>

/* 7-bit packing: every 7 raw bytes become 8 MIDI-safe bytes (MSB bitmask + 7 data bytes). */
static size_t pack_7bit(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    size_t si = 0, di = 0;
    while (si < src_len) {
        if (di + 1u >= dst_cap) return 0;
        size_t chunk = src_len - si;
        if (chunk > 7u) chunk = 7u;
        if (di + 1u + chunk > dst_cap) return 0;

        uint8_t msbs = 0;
        size_t msb_pos = di++;
        for (size_t i = 0; i < chunk; ++i) {
            uint8_t b = src[si + i];
            if (b & 0x80u) msbs |= (uint8_t)(1u << i);
            dst[di++] = (uint8_t)(b & 0x7Fu);
        }
        dst[msb_pos] = msbs;
        si += chunk;
    }
    return di;
}

static size_t unpack_7bit(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    size_t si = 0, di = 0;
    while (si < src_len) {
        uint8_t msbs = src[si++];
        if (msbs & 0x80u) return 0;
        size_t chunk = src_len - si;
        if (chunk > 7u) chunk = 7u;
        if (di + chunk > dst_cap) return 0;

        for (size_t i = 0; i < chunk; ++i) {
            uint8_t b = src[si + i];
            if (b & 0x80u) return 0;
            if (msbs & (1u << i)) b |= 0x80u;
            dst[di++] = b;
        }
        si += chunk;
    }
    return di;
}

size_t fullanet_encode(uint8_t cmd, const uint8_t *payload, uint16_t payload_len,
                       uint8_t *out_sysex, size_t out_cap) {
    if (!out_sysex || payload_len > FULLANET_MAX_PAYLOAD || out_cap < 8u) {
        return 0;
    }

    uint8_t raw[FULLANET_MAX_PAYLOAD + 5u];
    raw[0] = cmd;
    if (payload && payload_len > 0) {
        memcpy(&raw[1], payload, payload_len);
    }
    uint32_t crc = fulla_crc32(raw, (size_t)payload_len + 1u);
    raw[1u + payload_len] = (uint8_t)(crc & 0xFFu);
    raw[2u + payload_len] = (uint8_t)((crc >> 8) & 0xFFu);
    raw[3u + payload_len] = (uint8_t)((crc >> 16) & 0xFFu);
    raw[4u + payload_len] = (uint8_t)((crc >> 24) & 0xFFu);

    out_sysex[0] = FULLANET_SYSEX_START;
    out_sysex[1] = FULLANET_MFR_ID;
    out_sysex[2] = FULLANET_TAG0;
    out_sysex[3] = FULLANET_TAG1;

    size_t packed = pack_7bit(raw, (size_t)payload_len + 5u, &out_sysex[4], out_cap - 5u);
    if (packed == 0) return 0;

    out_sysex[4u + packed] = FULLANET_SYSEX_END;
    return 5u + packed;
}

bool fullanet_decode(const uint8_t *sysex, size_t sysex_len, fullanet_msg_t *out_msg) {
    if (!sysex || !out_msg || sysex_len < 11u) {
        return false;
    }
    if (sysex[0] != FULLANET_SYSEX_START ||
        sysex[1] != FULLANET_MFR_ID ||
        sysex[2] != FULLANET_TAG0 ||
        sysex[3] != FULLANET_TAG1 ||
        sysex[sysex_len - 1u] != FULLANET_SYSEX_END) {
        return false;
    }

    uint8_t raw[FULLANET_MAX_PAYLOAD + 5u];
    size_t raw_len = unpack_7bit(&sysex[4], sysex_len - 5u, raw, sizeof(raw));
    if (raw_len < 5u) {
        return false;
    }

    size_t payload_len = raw_len - 5u;
    uint32_t calc_crc = fulla_crc32(raw, raw_len - 4u);
    uint32_t rx_crc = (uint32_t)raw[raw_len - 4u]
                    | ((uint32_t)raw[raw_len - 3u] << 8)
                    | ((uint32_t)raw[raw_len - 2u] << 16)
                    | ((uint32_t)raw[raw_len - 1u] << 24);
    if (calc_crc != rx_crc) {
        return false;
    }

    out_msg->cmd = raw[0];
    out_msg->payload_len = (uint16_t)payload_len;
    if (payload_len > 0) {
        memcpy(out_msg->payload, &raw[1], payload_len);
    }
    return true;
}
