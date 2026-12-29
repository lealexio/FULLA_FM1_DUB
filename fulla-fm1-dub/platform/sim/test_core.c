#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "engine/fulla_engine.h"
#include "protocol/fullanet.h"
#include "storage/storage.h"
#include "ui/ui_compositor.h"

/* Always active regardless of NDEBUG / Release build flags. */
#define TEST_CHECK(cond)                                                     \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            return 1;                                                        \
        }                                                                    \
    } while (0)

#define TEST_ECHO_FRAMES (FULLA_SAMPLE_RATE / 2u)
static int16_t g_echo_buf[TEST_ECHO_FRAMES * 2u];
static fulla_engine_t g_eng;
static uint16_t g_fb_full[FULLA_LCD_WIDTH * FULLA_LCD_HEIGHT];
static uint16_t g_fb_strip_test[FULLA_LCD_WIDTH * FULLA_LCD_HEIGHT];

static int test_engine_defaults(void) {
    fulla_engine_init(&g_eng, (float)FULLA_SAMPLE_RATE, g_echo_buf, TEST_ECHO_FRAMES);
    TEST_CHECK(g_eng.repeat_mode[MACHINE_NJD] == 0u);
    TEST_CHECK(g_eng.repeat_mode[MACHINE_SYN] == 2u);
    TEST_CHECK(g_eng.repeat_mode[MACHINE_LICK] == 2u);
    TEST_CHECK(g_eng.repeat_mode[MACHINE_PRE] == 0u);
    return 0;
}

static int test_storage_crc(void) {
    fulla_preset_t p_in, p_out;
    fulla_preset_init_default(&p_in, 0, 0);
    uint8_t blob[512];
    size_t packed = fulla_storage_pack(FULLA_REC_PRESET, &p_in, sizeof(p_in), blob, sizeof(blob));
    TEST_CHECK(packed > sizeof(p_in));
    size_t unpacked = fulla_storage_unpack(blob, packed, FULLA_REC_PRESET, &p_out, sizeof(p_out));
    TEST_CHECK(unpacked == sizeof(p_out));
    TEST_CHECK(memcmp(&p_in, &p_out, sizeof(p_in)) == 0);
    blob[20] ^= 0x01u;
    TEST_CHECK(fulla_storage_unpack(blob, packed, FULLA_REC_PRESET, &p_out, sizeof(p_out)) == 0);
    return 0;
}

static int test_fullanet_sysex(void) {
    const uint8_t payload[] = { 0x00, 0x7F, 0x80, 0xFF, 0x42, 'O', 'K' };
    uint8_t sysex[64];
    size_t slen = fullanet_encode(FULLANET_CMD_SET_PARAM, payload, sizeof(payload), sysex, sizeof(sysex));
    TEST_CHECK(slen > 0 && sysex[0] == 0xF0u && sysex[slen - 1u] == 0xF7u);
    for (size_t i = 1; i < slen - 1u; ++i) {
        TEST_CHECK((sysex[i] & 0x80u) == 0u);
    }
    fullanet_msg_t msg;
    TEST_CHECK(fullanet_decode(sysex, slen, &msg));
    TEST_CHECK(msg.cmd == FULLANET_CMD_SET_PARAM && msg.payload_len == sizeof(payload));
    TEST_CHECK(memcmp(msg.payload, payload, sizeof(payload)) == 0);
    sysex[6] ^= 0x04u;
    TEST_CHECK(!fullanet_decode(sysex, slen, &msg));
    return 0;
}

static int test_ui_strip_equivalence(void) {
    fulla_ui_snapshot_t snap;
    fulla_engine_snapshot_ui(&g_eng, &snap);
    fulla_ui_render_full(&snap, g_fb_full);
    uint16_t strip_buf[FULLA_LCD_WIDTH * 32u];
    for (uint16_t y = 0; y < FULLA_LCD_HEIGHT; y = (uint16_t)(y + 32u)) {
        uint16_t h = (uint16_t)(FULLA_LCD_HEIGHT - y);
        if (h > 32u) h = 32u;
        fulla_ui_render_strip(&snap, strip_buf, y, h);
        memcpy(&g_fb_strip_test[(uint32_t)y * FULLA_LCD_WIDTH], strip_buf,
               (size_t)h * FULLA_LCD_WIDTH * sizeof(uint16_t));
    }
    TEST_CHECK(memcmp(g_fb_full, g_fb_strip_test, sizeof(g_fb_full)) == 0);
    return 0;
}

int main(void) {
    if (test_engine_defaults() != 0) return 1;
    if (test_storage_crc() != 0) return 1;
    if (test_fullanet_sysex() != 0) return 1;
    if (test_ui_strip_equivalence() != 0) return 1;
    printf("Self-tests PASSED: engine defaults, storage CRC32, fullanet v1 SysEx, UI 32-row strip equivalence\n");
    return 0;
}
