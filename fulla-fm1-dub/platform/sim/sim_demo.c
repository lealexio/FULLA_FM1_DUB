#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "engine/fulla_engine.h"
#include "protocol/fullanet.h"
#include "storage/storage.h"
#include "ui/ui_compositor.h"

/* Always active regardless of NDEBUG / Release build flags. */
#define SIM_CHECK(cond)                                                     \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            exit(1);                                                        \
        }                                                                   \
    } while (0)

/* 2 seconds of stereo int16 delay buffer @ 24 kHz (192 KiB, matches WL82 Synth mode) */
#define DEMO_ECHO_FRAMES (FULLA_SAMPLE_RATE * 2u)
static int16_t g_echo_buf[DEMO_ECHO_FRAMES * 2u];
static fulla_engine_t g_eng;
static uint16_t g_fb_full[FULLA_LCD_WIDTH * FULLA_LCD_HEIGHT];
static uint16_t g_fb_strip_test[FULLA_LCD_WIDTH * FULLA_LCD_HEIGHT];

static void write_u32_le(FILE *f, uint32_t v) {
    uint8_t b[4] = { (uint8_t)(v & 0xFFu), (uint8_t)((v >> 8) & 0xFFu),
                     (uint8_t)((v >> 16) & 0xFFu), (uint8_t)((v >> 24) & 0xFFu) };
    fwrite(b, 1, 4, f);
}

static void write_u16_le(FILE *f, uint16_t v) {
    uint8_t b[2] = { (uint8_t)(v & 0xFFu), (uint8_t)((v >> 8) & 0xFFu) };
    fwrite(b, 1, 2, f);
}

static void write_wav_header(FILE *f, uint32_t sr, uint32_t frames) {
    uint32_t data_bytes = frames * 2u * sizeof(int16_t);
    fwrite("RIFF", 1, 4, f);
    write_u32_le(f, 36u + data_bytes);
    fwrite("WAVEfmt ", 1, 8, f);
    write_u32_le(f, 16u);
    write_u16_le(f, 1u);
    write_u16_le(f, 2u);
    write_u32_le(f, sr);
    write_u32_le(f, sr * 4u);
    write_u16_le(f, 4u);
    write_u16_le(f, 16u);
    fwrite("data", 1, 4, f);
    write_u32_le(f, data_bytes);
}

static int save_bmp_rgb565(const char *path, const uint16_t *fb) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    const uint32_t w = FULLA_LCD_WIDTH;
    const uint32_t h = FULLA_LCD_HEIGHT;
    const uint32_t row_bytes = w * 3u;
    const uint32_t img_bytes = row_bytes * h;

    /* BMP file header (14 bytes) */
    fwrite("BM", 1, 2, f);
    write_u32_le(f, 54u + img_bytes);
    write_u32_le(f, 0u);
    write_u32_le(f, 54u);

    /* DIB header (40 bytes) */
    write_u32_le(f, 40u);
    write_u32_le(f, w);
    write_u32_le(f, h);
    write_u16_le(f, 1u);
    write_u16_le(f, 24u);
    write_u32_le(f, 0u);
    write_u32_le(f, img_bytes);
    write_u32_le(f, 2835u);
    write_u32_le(f, 2835u);
    write_u32_le(f, 0u);
    write_u32_le(f, 0u);

    /* Bottom-up BGR rows */
    uint8_t row[FULLA_LCD_WIDTH * 3u];
    for (int y = (int)h - 1; y >= 0; --y) {
        for (uint32_t x = 0; x < w; ++x) {
            uint16_t px = fb[(uint32_t)y * w + x];
            uint8_t r = (uint8_t)(((px >> 11) & 0x1Fu) << 3);
            uint8_t g = (uint8_t)(((px >> 5)  & 0x3Fu) << 2);
            uint8_t b = (uint8_t)((px & 0x1Fu) << 3);
            row[x * 3u + 0u] = b;
            row[x * 3u + 1u] = g;
            row[x * 3u + 2u] = r;
        }
        fwrite(row, 1, row_bytes, f);
    }
    fclose(f);
    return 0;
}

static void run_core_self_tests(void) {
    /* 1. Storage pack/unpack + CRC tamper test */
    fulla_preset_t p_in, p_out;
    fulla_preset_init_default(&p_in, 0, 0);
    uint8_t blob[512];
    size_t packed = fulla_storage_pack(FULLA_REC_PRESET, &p_in, sizeof(p_in), blob, sizeof(blob));
    SIM_CHECK(packed > sizeof(p_in));
    size_t unpacked = fulla_storage_unpack(blob, packed, FULLA_REC_PRESET, &p_out, sizeof(p_out));
    SIM_CHECK(unpacked == sizeof(p_out));
    SIM_CHECK(memcmp(&p_in, &p_out, sizeof(p_in)) == 0);
    blob[20] ^= 0x01u; /* flip one bit */
    SIM_CHECK(fulla_storage_unpack(blob, packed, FULLA_REC_PRESET, &p_out, sizeof(p_out)) == 0);

    /* 2. fullanet v1 SysEx encode/decode + CRC tamper test */
    const uint8_t payload[] = { 0x00, 0x7F, 0x80, 0xFF, 0x42, 'O', 'K' };
    uint8_t sysex[64];
    size_t slen = fullanet_encode(FULLANET_CMD_SET_PARAM, payload, sizeof(payload), sysex, sizeof(sysex));
    SIM_CHECK(slen > 0 && sysex[0] == 0xF0u && sysex[slen - 1u] == 0xF7u);
    for (size_t i = 1; i < slen - 1u; ++i) {
        SIM_CHECK((sysex[i] & 0x80u) == 0u); /* strictly MIDI 7-bit safe */
    }
    fullanet_msg_t msg;
    SIM_CHECK(fullanet_decode(sysex, slen, &msg));
    SIM_CHECK(msg.cmd == FULLANET_CMD_SET_PARAM && msg.payload_len == sizeof(payload));
    SIM_CHECK(memcmp(msg.payload, payload, sizeof(payload)) == 0);
    sysex[6] ^= 0x04u;
    SIM_CHECK(!fullanet_decode(sysex, slen, &msg));

    /* 3. UI strip-render equivalence (32-row DMA strips == full 240x240) */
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
    SIM_CHECK(memcmp(g_fb_full, g_fb_strip_test, sizeof(g_fb_full)) == 0);
    /* Save boot splash preview (65% loaded) */
    fulla_ui_render_splash(g_fb_full, 0, FULLA_LCD_HEIGHT, 65u);
    save_bmp_rgb565("ui_splash.bmp", g_fb_full);
    printf("Self-tests PASSED: storage CRC32, fullanet v1 SysEx, UI 32-row strip equivalence\n");
}

int main(void) {
    const uint32_t sr = FULLA_SAMPLE_RATE;
    const uint32_t total_frames = sr * 12u; /* 12s: 3s NJD, 3s SYN, 3s LICK, 3s PRE */

    fulla_engine_init(&g_eng, (float)sr, g_echo_buf, DEMO_ECHO_FRAMES);
    SIM_CHECK(g_eng.repeat_mode[MACHINE_NJD] == 0u);
    SIM_CHECK(g_eng.repeat_mode[MACHINE_SYN] == 2u);
    SIM_CHECK(g_eng.repeat_mode[MACHINE_LICK] == 2u);
    SIM_CHECK(g_eng.repeat_mode[MACHINE_PRE] == 0u);
    run_core_self_tests();

    FILE *f = fopen("fulla_demo_24k.wav", "wb");
    if (!f) {
        fprintf(stderr, "Failed to open fulla_demo_24k.wav\n");
        return 1;
    }
    write_wav_header(f, sr, total_frames);

    float out_l[FULLA_BLOCK_SIZE];
    float out_r[FULLA_BLOCK_SIZE];
    float bt_in_l[FULLA_BLOCK_SIZE];
    float bt_in_r[FULLA_BLOCK_SIZE];
    int16_t pcm[FULLA_BLOCK_SIZE * 2u];
    float phase_bt_sub = 0.0f, phase_bt_mid = 0.0f, phase_bt_top = 0.0f;

    bool saved_njd = false, saved_syn = false, saved_lick = false, saved_pre = false;
    fulla_ui_snapshot_t snap;

    uint32_t pos = 0;
    while (pos < total_frames) {
        uint32_t n = total_frames - pos;
        if (n > FULLA_BLOCK_SIZE) n = FULLA_BLOCK_SIZE;

        /* Section 1 (0-3s): NJD Siren + TAPE ECHO + SPRING */
        if (pos == 0) {
            fulla_engine_set_machine(&g_eng, MACHINE_NJD);
            fulla_echo_set_mode(&g_eng.echo, ECHO_TAPE);
            fulla_reverb_set_mode(&g_eng.rev, REV_SPRING);
            fulla_engine_note_on(&g_eng, 60, 127);
        } else if (pos == sr * 1u) {
            g_eng.echo_throw = true;
            fulla_engine_note_on(&g_eng, 67, 127);
        } else if (pos == sr * 2u) {
            g_eng.echo_throw = false;
            fulla_engine_note_off(&g_eng, 67);
        }

        /* Section 2 (3-6s): SYNARE + PING PONG + HALL */
        if (pos >= sr * 3u && pos < sr * 3u + FULLA_BLOCK_SIZE) {
            fulla_engine_set_machine(&g_eng, MACHINE_SYN);
            fulla_echo_set_mode(&g_eng.echo, ECHO_PING_PONG);
            fulla_reverb_set_mode(&g_eng.rev, REV_HALL);
            fulla_engine_note_on(&g_eng, 48, 120);
        } else if (pos >= sr * 4u && pos < sr * 4u + FULLA_BLOCK_SIZE) {
            fulla_engine_set_mode(&g_eng, SYN_MODE_UFO);
            fulla_engine_note_on(&g_eng, 55, 115);
        } else if (pos >= sr * 5u && pos < sr * 5u + FULLA_BLOCK_SIZE) {
            fulla_engine_set_mode(&g_eng, SYN_MODE_SNARE);
            fulla_engine_note_on(&g_eng, 60, 127);
        }

        /* Section 3 (6-9s): LICKSHOT laser drops */
        if (pos >= sr * 6u && pos < sr * 6u + FULLA_BLOCK_SIZE) {
            fulla_engine_set_machine(&g_eng, MACHINE_LICK);
            fulla_engine_set_mode(&g_eng, LICK_MODE_DROP);
            fulla_engine_note_on(&g_eng, 64, 127);
        } else if (pos >= sr * 7u && pos < sr * 7u + FULLA_BLOCK_SIZE) {
            fulla_engine_set_mode(&g_eng, LICK_MODE_RISE);
            fulla_engine_note_on(&g_eng, 57, 127);
        } else if (pos >= sr * 8u && pos < sr * 8u + FULLA_BLOCK_SIZE) {
            fulla_engine_set_mode(&g_eng, LICK_MODE_BOOM);
            fulla_engine_note_on(&g_eng, 45, 127);
        }

        /* Section 4 (9-12s): BT PREAMP + 4-band full-kill isolator */
        if (pos >= sr * 9u) {
            if (pos < sr * 9u + FULLA_BLOCK_SIZE) {
                fulla_engine_set_machine(&g_eng, MACHINE_PRE);
                g_eng.bt_connected = true;
                g_eng.echo_send = 0.15f;
                g_eng.rev_send = 0.12f;
            }
            /* Synthesize mock BT groove (sub 60 Hz + mid 880 Hz + top 5 kHz) */
            for (uint32_t i = 0; i < n; ++i) {
                phase_bt_sub += 60.0f / (float)sr; if (phase_bt_sub >= 1.0f) phase_bt_sub -= 1.0f;
                phase_bt_mid += 880.0f / (float)sr; if (phase_bt_mid >= 1.0f) phase_bt_mid -= 1.0f;
                phase_bt_top += 5000.0f / (float)sr; if (phase_bt_top >= 1.0f) phase_bt_top -= 1.0f;
                float m = 0.35f * sinf(phase_bt_sub * FULLA_TWO_PI)
                        + 0.22f * sinf(phase_bt_mid * FULLA_TWO_PI)
                        + 0.12f * sinf(phase_bt_top * FULLA_TWO_PI);
                bt_in_l[i] = m;
                bt_in_r[i] = m * 0.92f;
            }
            bt_preamp_set_input(&g_eng.pre, bt_in_l, bt_in_r);

            /* Sweep isolator kills live (SUB kill then MID boost) */
            if (pos < sr * 10u) {
                fulla_engine_set_param(&g_eng, PRE_PARAM_SUB, 0.0f);  /* full kill SUB */
                fulla_engine_set_param(&g_eng, PRE_PARAM_TOP, 0.80f);
            } else {
                fulla_engine_set_param(&g_eng, PRE_PARAM_SUB, 0.82f);
                fulla_engine_set_param(&g_eng, PRE_PARAM_MID, 0.25f);
            }
        }

        fulla_engine_process(&g_eng, out_l, out_r, n);

        for (uint32_t i = 0; i < n; ++i) {
            pcm[i * 2u]      = fulla_f32_to_i16(out_l[i]);
            pcm[i * 2u + 1u] = fulla_f32_to_i16(out_r[i]);
        }
        fwrite(pcm, sizeof(int16_t) * 2u, n, f);

        /* Capture one 240x240 UI BMP screenshot per machine */
        if (!saved_njd && pos >= sr / 2u) {
            fulla_engine_snapshot_ui(&g_eng, &snap);
            fulla_ui_render_full(&snap, g_fb_full);
            save_bmp_rgb565("ui_njd.bmp", g_fb_full);
            saved_njd = true;
        } else if (!saved_syn && pos >= sr * 3u + sr / 4u) {
            fulla_engine_snapshot_ui(&g_eng, &snap);
            fulla_ui_render_full(&snap, g_fb_full);
            save_bmp_rgb565("ui_syn.bmp", g_fb_full);
            saved_syn = true;
        } else if (!saved_lick && pos >= sr * 6u + sr / 8u) {
            fulla_engine_snapshot_ui(&g_eng, &snap);
            fulla_ui_render_full(&snap, g_fb_full);
            save_bmp_rgb565("ui_lick.bmp", g_fb_full);
            saved_lick = true;
        } else if (!saved_pre && pos >= sr * 10u + sr / 4u) {
            fulla_engine_snapshot_ui(&g_eng, &snap);
            fulla_ui_render_full(&snap, g_fb_full);
            save_bmp_rgb565("ui_pre.bmp", g_fb_full);
            saved_pre = true;
        }

        pos += n;
    }

    fclose(f);
    printf("Rendered fulla_demo_24k.wav (%u Hz stereo, 12s) + ui_njd/syn/lick/pre.bmp (clips=%u)\n",
           sr, g_eng.clips);
    return 0;
}
