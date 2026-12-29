#include <stdio.h>
#include <string.h>
#include "engine/fulla_engine.h"
#include "fm1_pins.h"
#include "protocol/fullanet.h"
#include "ui/ui_compositor.h"
#include "matrix_wl82.h"
#include "cs4344_wl82.h"
#include "adc_wl82.h"
#include "bt_wl82.h"

/*
 * FULLA FM1 DUB — WL82 (AC7911B) platform adapter skeleton.
 * Core 0: UI strip compositor (240x32 RGB565 DMA = 15 KiB), input scan, BT A2DP, USB-MIDI.
 * Core 1: real-time 24 kHz stereo DSP (zero malloc, zero flash writes).
 *
 * Delay buffer budget (locked in PLAN_FULLA_AUDIO_FM1_DUB.md):
 *   Synth mode:     ~2.0s stereo int16 @ 24 kHz (192 KiB)
 *   BT Preamp mode: ~1.2s stereo int16 @ 24 kHz (115 KiB)
 */

#define WL82_ECHO_FRAMES_DEFAULT (FULLA_SAMPLE_RATE * 1u) /* 96 KiB conservative default */
#define WL82_UI_STRIP_H          32u

static int16_t             g_wl82_echo_buf[WL82_ECHO_FRAMES_DEFAULT * 2u];
static fulla_engine_t      g_wl82_engine;
static uint16_t            g_wl82_lcd_strip[FULLA_LCD_WIDTH * WL82_UI_STRIP_H] __attribute__((aligned(4)));
static fulla_ui_snapshot_t g_wl82_ui_snap;

/* HAL hooks to bind to fw-AC79_AIoT_SDK drivers during Phase 1 hardware bring-up */
__attribute__((weak)) void fulla_hal_lcd_blit_strip(uint16_t y0, uint16_t h, const uint16_t *rgb565) {
    (void)y0;
    (void)h;
    (void)rgb565;
}

__attribute__((weak)) void fulla_hal_enter_bootloader(void) {
    /* Trigger m-bootloader recovery/update flag and reboot */
}

__attribute__((weak)) void fulla_hal_usb_midi_send(const uint8_t *sysex, size_t len) {
    (void)sysex;
    (void)len;
}

static char g_diag_line[40];
static char g_top_popup[20];
static uint32_t g_top_popup_ttl = 0;
static uint32_t g_last_vol_pct = 999u;
static bool g_bot_dirty = false;

static void set_top_popup(const char *fmt, int val) {
    snprintf(g_top_popup, sizeof(g_top_popup), fmt, val);
    g_top_popup_ttl = 40u; /* ~2 seconds @ 20 fps */
}

static void set_top_popup_str(const char *text) {
    snprintf(g_top_popup, sizeof(g_top_popup), "%s", text);
    g_top_popup_ttl = 40u;
}

void fulla_wl82_init(void) {
    fulla_engine_init(&g_wl82_engine, (float)FULLA_SAMPLE_RATE,
                      g_wl82_echo_buf, WL82_ECHO_FRAMES_DEFAULT);
    /* Start SILENT on NJD with safe initial master gain until ADC reads PB6 */
    fulla_engine_set_machine(&g_wl82_engine, MACHINE_NJD);
    g_wl82_engine.master_gain = 0.25f;
}

void fulla_wl82_set_master_norm(float norm_0_1) {
    if (norm_0_1 < 0.0f) norm_0_1 = 0.0f;
    if (norm_0_1 > 1.0f) norm_0_1 = 1.0f;
    /* Audio-taper curve capped at 0.45 to prevent USB/speaker-amp brownout */
    g_wl82_engine.master_gain = norm_0_1 * norm_0_1 * 0.45f;
}

static int8_t g_octave_shift = 0;

void fulla_wl82_note_on(uint8_t note, uint8_t velocity) {
    int shifted = (int)note + (int)g_octave_shift * 12;
    if (shifted < 24) shifted = 24;
    if (shifted > 96) shifted = 96;
    fulla_engine_note_on(&g_wl82_engine, (uint8_t)shifted, velocity);
}

void fulla_wl82_note_off(uint8_t note) {
    int shifted = (int)note + (int)g_octave_shift * 12;
    if (shifted < 24) shifted = 24;
    if (shifted > 96) shifted = 96;
    fulla_engine_note_off(&g_wl82_engine, (uint8_t)shifted);
}

void fulla_wl82_next_machine(void) {
    uint8_t next = (uint8_t)((g_wl82_engine.active_machine + 1u) % MACHINE_COUNT);
    fulla_engine_set_machine(&g_wl82_engine, (fulla_machine_id_t)next);
    g_bot_dirty = true;
}

void fulla_wl82_step_machine(int delta) {
    int next = (int)g_wl82_engine.active_machine + delta;
    while (next < 0) next += (int)MACHINE_COUNT;
    next %= (int)MACHINE_COUNT;
    fulla_engine_set_machine(&g_wl82_engine, (fulla_machine_id_t)next);
    g_bot_dirty = true;
}

void fulla_wl82_go_home(void) {
    fulla_engine_set_machine(&g_wl82_engine, MACHINE_NJD);
    g_bot_dirty = true;
}

void fulla_wl82_toggle_hold(void) {
    fulla_engine_set_hold(&g_wl82_engine, !g_wl82_engine.hold);
}

void fulla_wl82_toggle_shift(void) {
    if (g_wl82_engine.fx_page) {
        g_wl82_engine.fx_page = false;
    } else {
        g_wl82_engine.shift_page = !g_wl82_engine.shift_page;
    }
    set_top_popup_str(g_wl82_engine.shift_page ? "SYNTH P2" : "SYNTH P1");
    g_bot_dirty = true;
}

void fulla_wl82_toggle_fx_page(void) {
    g_wl82_engine.fx_page = !g_wl82_engine.fx_page;
    if (g_wl82_engine.fx_page) {
        set_top_popup_str("FX KNOBS");
    } else {
        set_top_popup_str(g_wl82_engine.shift_page ? "SYNTH P2" : "SYNTH P1");
    }
    g_bot_dirty = true;
}

void fulla_wl82_toggle_mono(void) {
    fulla_engine_set_mono(&g_wl82_engine, !g_wl82_engine.mono_out);
}

void fulla_wl82_toggle_echo_throw(void) {
    g_wl82_engine.echo_throw = !g_wl82_engine.echo_throw;
}

void fulla_wl82_toggle_rev_throw(void) {
    g_wl82_engine.rev_throw = !g_wl82_engine.rev_throw;
}

void fulla_wl82_set_bt_echo_throw(bool on) {
    g_wl82_engine.bt_echo_throw = on;
    if (on) {
        set_top_popup_str("ECHO SEND");
    } else if (g_top_popup_ttl > 0 && strcmp(g_top_popup, "ECHO SEND") == 0) {
        g_top_popup_ttl = 1u; /* Clear popup cleanly on release */
    }
    g_bot_dirty = true;
}

void fulla_wl82_cycle_echo_mode(void) {
    fulla_echo_mode_t m = (fulla_echo_mode_t)((g_wl82_engine.echo.mode + 1u) % ECHO_MODE_COUNT);
    fulla_echo_set_mode(&g_wl82_engine.echo, m);
    g_bot_dirty = true;
}

void fulla_wl82_cycle_repeat_mode(void) {
    static const char *const RPT_LABELS[5] = {
        "1-SHOT", "RPT 4HZ", "RPT 8HZ", "RPT 12HZ", "RPT 18HZ"
    };
    uint8_t m = (uint8_t)g_wl82_engine.active_machine;
    if (m >= MACHINE_COUNT) return;
    g_wl82_engine.repeat_mode[m] = (uint8_t)((g_wl82_engine.repeat_mode[m] + 1u) % 5u);
    g_wl82_engine.rpt_counter = 0u;
    set_top_popup_str(RPT_LABELS[g_wl82_engine.repeat_mode[m]]);
    g_bot_dirty = true;
}

void fulla_wl82_cycle_arp(void) {
    static const char *const ARP_LABELS[ARP_MODE_COUNT] = {
        "ARP OFF", "ARP UP", "ARP DOWN", "ARP RND"
    };
    fulla_arp_mode_t a = (fulla_arp_mode_t)((g_wl82_engine.seq.arp_mode + 1u) % ARP_MODE_COUNT);
    fulla_seq_set_arp_mode(&g_wl82_engine.seq, a);
    set_top_popup_str(ARP_LABELS[a]);
    g_bot_dirty = true;
}

void fulla_wl82_shift_octave(int delta) {
    int next = (int)g_octave_shift + delta;
    if (next < -2) next = -2;
    if (next > 2)  next = 2;
    g_octave_shift = (int8_t)next;
}

void fulla_wl82_adjust_machine_level(int delta) {
    /* All 4 machines store their output LEVEL/MASTER at param index 7 */
    float lvl = fulla_clampf(fulla_engine_get_param(&g_wl82_engine, 7u) + (float)delta * 0.05f,
                             0.0f, 1.0f);
    fulla_engine_set_param(&g_wl82_engine, 7u, lvl);
    set_top_popup("LVL:%d%%", (int)(lvl * 100.0f + 0.5f));
    g_bot_dirty = true;
}

void fulla_wl82_notify_popup(const char *text) {
    set_top_popup_str(text);
    g_bot_dirty = true;
}

void fulla_wl82_demo_step(uint32_t frame) {
    (void)frame;
}

static float g_bt_in_l[FULLA_BLOCK_SIZE];
static float g_bt_in_r[FULLA_BLOCK_SIZE];

void fulla_wl82_audio_tick(float *out_l, float *out_r, uint32_t num_frames) {
    if (num_frames > FULLA_BLOCK_SIZE) {
        num_frames = FULLA_BLOCK_SIZE;
    }
    uint32_t bt_frames = fulla_bt_read_pcm(g_bt_in_l, g_bt_in_r, num_frames);
    bt_preamp_set_input(&g_wl82_engine.pre, g_bt_in_l, g_bt_in_r);
    g_wl82_engine.bt_audio_active = (bt_frames > 0u);

    fulla_engine_process(&g_wl82_engine, out_l, out_r, num_frames);
}

/* Convert little-endian RGB565 strip to big-endian (ST7789 expects high byte first). */
static void rgb565_to_be(uint16_t *buf, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        uint16_t px = buf[i];
        buf[i] = (uint16_t)((px >> 8) | (px << 8));
    }
}

void fulla_wl82_step_mode(int delta) {
    uint8_t cur = 0;
    uint8_t count = 4u;
    switch (g_wl82_engine.active_machine) {
        case MACHINE_NJD:  cur = g_wl82_engine.njd.mode;  count = NJD_MODE_COUNT;  break;
        case MACHINE_SYN:  cur = g_wl82_engine.syn.mode;  count = SYN_MODE_COUNT;  break;
        case MACHINE_LICK: cur = g_wl82_engine.lick.mode; count = LICK_MODE_COUNT; break;
        case MACHINE_PRE:  cur = g_wl82_engine.pre.mode;  count = PRE_MODE_COUNT;  break;
        default: break;
    }
    int next = (int)cur + delta;
    while (next < 0) next += (int)count;
    next %= (int)count;
    fulla_engine_set_mode(&g_wl82_engine, (uint8_t)next);
    snprintf(g_top_popup, sizeof(g_top_popup), "MODE %d", next + 1);
    g_top_popup_ttl = 40u;
    g_bot_dirty = true;
}

void fulla_wl82_adjust_echo_time(int delta) {
    float ms = fulla_clampf(g_wl82_engine.echo.time_ms + (float)(delta * 25), 20.0f, 1000.0f);
    fulla_echo_set_time_ms(&g_wl82_engine.echo, ms);
    set_top_popup("T:%dMS", (int)(g_wl82_engine.echo.time_ms + 0.5f));
    g_bot_dirty = true;
}

void fulla_wl82_adjust_echo_feedback(int delta) {
    float fb = g_wl82_engine.echo.feedback + (float)delta * 0.05f;
    g_wl82_engine.echo.feedback = fulla_clampf(fb, 0.0f, 1.02f);
    set_top_popup("FB:%d%%", (int)(g_wl82_engine.echo.feedback * 100.0f + 0.5f));
    g_bot_dirty = true;
}

void fulla_wl82_adjust_echo_send(int delta) {
    float es = g_wl82_engine.echo_send + (float)delta * 0.05f;
    g_wl82_engine.echo_send = fulla_clampf(es, 0.0f, 1.0f);
    set_top_popup("EC:%d%%", (int)(g_wl82_engine.echo_send * 100.0f + 0.5f));
    g_bot_dirty = true;
}

void fulla_wl82_adjust_rev_send(int delta) {
    float rs = g_wl82_engine.rev_send + (float)delta * 0.05f;
    g_wl82_engine.rev_send = fulla_clampf(rs, 0.0f, 1.0f);
    set_top_popup("RV:%d%%", (int)(g_wl82_engine.rev_send * 100.0f + 0.5f));
    g_bot_dirty = true;
}

void fulla_wl82_adjust_knob(uint8_t idx, int delta) {
    if (g_wl82_engine.fx_page) {
        switch (idx) {
            case 0: fulla_wl82_adjust_echo_time(delta);     break;
            case 1: fulla_wl82_adjust_echo_feedback(delta); break;
            case 2: fulla_wl82_adjust_echo_send(delta);     break;
            case 3: fulla_wl82_adjust_rev_send(delta);      break;
            default: break;
        }
        return;
    }

    uint8_t pid = (uint8_t)((g_wl82_engine.shift_page ? 4u : 0u) + (idx & 3u));
    float val = fulla_clampf(fulla_engine_get_param(&g_wl82_engine, pid) + (float)delta * 0.05f,
                             0.0f, 1.0f);
    fulla_engine_set_param(&g_wl82_engine, pid, val);

    const char *lbl = fulla_engine_param_label(&g_wl82_engine, pid);
    char tag[8];
    size_t ti = 0;
    while (lbl && lbl[ti] && ti < 6u) {
        tag[ti] = lbl[ti];
        ti++;
    }
    tag[ti] = '\0';
    snprintf(g_top_popup, sizeof(g_top_popup), "%s:%d%%", tag, (int)(val * 100.0f + 0.5f));
    g_top_popup_ttl = 40u;
    g_bot_dirty = true;
}

void fulla_wl82_adjust_echo_color(int delta) {
    float ec = g_wl82_engine.echo.color + (float)delta * 0.05f;
    g_wl82_engine.echo.color = fulla_clampf(ec, 0.0f, 1.0f);
    set_top_popup("CL:%d%%", (int)(g_wl82_engine.echo.color * 100.0f + 0.5f));
}

static void prepare_snapshot(void) {
    g_wl82_engine.bt_connected = (fulla_bt_is_connected() != 0);
    uint32_t vol_pct = (uint32_t)(fulla_adc_get_master() * 100.0f + 0.5f);
    static const char *const RPT_SHORT[5] = { "", "R4", "R8", "R12", "R18" };
    static const char *const ARP_SHORT[ARP_MODE_COUNT] = { "", "AU", "AD", "AR" };
    uint8_t rmode = g_wl82_engine.repeat_mode[g_wl82_engine.active_machine];
    const char *rtag = (rmode < 5u) ? RPT_SHORT[rmode] : "";
    const char *atag = (g_wl82_engine.seq.arp_mode < ARP_MODE_COUNT)
                       ? ARP_SHORT[g_wl82_engine.seq.arp_mode] : "";
    /* Avoid %+d flag (unsupported in JieLi minimal snprintf -> prints NULL!) */
    snprintf(g_diag_line, sizeof(g_diag_line), "V:%u%% %s",
             (unsigned)vol_pct,
             g_wl82_engine.mono_out ? "MONO" : "STER");
    size_t dlen = strlen(g_diag_line);
    if (g_wl82_engine.hold && dlen + 4u < sizeof(g_diag_line)) {
        snprintf(g_diag_line + dlen, sizeof(g_diag_line) - dlen, " HLD");
        dlen = strlen(g_diag_line);
    }
    if (rtag[0] && dlen + 4u < sizeof(g_diag_line)) {
        snprintf(g_diag_line + dlen, sizeof(g_diag_line) - dlen, " %s", rtag);
        dlen = strlen(g_diag_line);
    }
    if (atag[0] && dlen + 3u < sizeof(g_diag_line)) {
        snprintf(g_diag_line + dlen, sizeof(g_diag_line) - dlen, " %s", atag);
    }

    fulla_engine_snapshot_ui(&g_wl82_engine, &g_wl82_ui_snap);
    g_wl82_ui_snap.diag_text = g_diag_line;
    if (g_top_popup_ttl > 0) {
        g_top_popup_ttl--;
        g_wl82_ui_snap.top_popup = g_top_popup;
    } else {
        g_wl82_ui_snap.top_popup = NULL;
    }
}

void fulla_wl82_ui_top_if_dirty(void) {
    uint32_t vol_pct = (uint32_t)(fulla_adc_get_master() * 100.0f + 0.5f);
    bool bot = g_bot_dirty;
    if (vol_pct == g_last_vol_pct && g_top_popup_ttl == 0 && !bot) {
        return;
    }
    g_last_vol_pct = vol_pct;
    g_bot_dirty = false;
    prepare_snapshot();
    /* Fast top-bar + diag line refresh only (28 + 32 px instead of full 240 px!) */
    fulla_ui_render_strip(&g_wl82_ui_snap, g_wl82_lcd_strip, 0, FULLA_TOP_BAR_H);
    rgb565_to_be(g_wl82_lcd_strip, (uint32_t)FULLA_LCD_WIDTH * FULLA_TOP_BAR_H);
    fulla_hal_lcd_blit_strip(0, FULLA_TOP_BAR_H, g_wl82_lcd_strip);

    fulla_ui_render_strip(&g_wl82_ui_snap, g_wl82_lcd_strip, 28u, 32u);
    rgb565_to_be(g_wl82_lcd_strip, (uint32_t)FULLA_LCD_WIDTH * 32u);
    fulla_hal_lcd_blit_strip(28u, 32u, g_wl82_lcd_strip);

    if (bot) {
        const uint16_t by = FULLA_LCD_HEIGHT - FULLA_BOT_BAR_H; /* 196..239 */
        fulla_ui_render_strip(&g_wl82_ui_snap, g_wl82_lcd_strip, by, 32u);
        rgb565_to_be(g_wl82_lcd_strip, (uint32_t)FULLA_LCD_WIDTH * 32u);
        fulla_hal_lcd_blit_strip(by, 32u, g_wl82_lcd_strip);

        fulla_ui_render_strip(&g_wl82_ui_snap, g_wl82_lcd_strip, by + 32u, FULLA_BOT_BAR_H - 32u);
        rgb565_to_be(g_wl82_lcd_strip, (uint32_t)FULLA_LCD_WIDTH * (FULLA_BOT_BAR_H - 32u));
        fulla_hal_lcd_blit_strip(by + 32u, FULLA_BOT_BAR_H - 32u, g_wl82_lcd_strip);
    }
}

void fulla_wl82_ui_splash(uint8_t progress_0_100) {
    for (uint16_t y = 0; y < FULLA_LCD_HEIGHT; y = (uint16_t)(y + WL82_UI_STRIP_H)) {
        uint16_t h = (uint16_t)(FULLA_LCD_HEIGHT - y);
        if (h > WL82_UI_STRIP_H) h = WL82_UI_STRIP_H;
        fulla_ui_render_splash(g_wl82_lcd_strip, y, h, progress_0_100);
        rgb565_to_be(g_wl82_lcd_strip, (uint32_t)FULLA_LCD_WIDTH * (uint32_t)h);
        fulla_hal_lcd_blit_strip(y, h, g_wl82_lcd_strip);
    }
}

void fulla_wl82_ui_tick(void) {
    g_last_vol_pct = (uint32_t)(fulla_adc_get_master() * 100.0f + 0.5f);
    prepare_snapshot();
    for (uint16_t y = 0; y < FULLA_LCD_HEIGHT; y = (uint16_t)(y + WL82_UI_STRIP_H)) {
        uint16_t h = (uint16_t)(FULLA_LCD_HEIGHT - y);
        if (h > WL82_UI_STRIP_H) h = WL82_UI_STRIP_H;
        fulla_ui_render_strip(&g_wl82_ui_snap, g_wl82_lcd_strip, y, h);
        rgb565_to_be(g_wl82_lcd_strip, (uint32_t)FULLA_LCD_WIDTH * (uint32_t)h);
        fulla_hal_lcd_blit_strip(y, h, g_wl82_lcd_strip);
    }
}

void fulla_wl82_handle_sysex(const uint8_t *data, size_t len) {
    fullanet_msg_t msg;
    if (!fullanet_decode(data, len, &msg)) {
        return;
    }

    uint8_t rsp[64];
    size_t rsp_len = 0;

    switch (msg.cmd) {
        case FULLANET_CMD_HELLO:
        case FULLANET_CMD_VERSION: {
            const uint8_t info[] = FULLA_APP_NAME " " FULLA_FW_VERSION;
            rsp_len = fullanet_encode(FULLANET_CMD_RSP_OK, info, (uint16_t)(sizeof(info) - 1u),
                                      rsp, sizeof(rsp));
            break;
        }
        case FULLANET_CMD_SET_MACHINE:
            if (msg.payload_len >= 1u) {
                fulla_engine_set_machine(&g_wl82_engine, (fulla_machine_id_t)msg.payload[0]);
                rsp_len = fullanet_encode(FULLANET_CMD_RSP_OK, NULL, 0, rsp, sizeof(rsp));
            }
            break;
        case FULLANET_CMD_SET_MODE:
            if (msg.payload_len >= 1u) {
                fulla_engine_set_mode(&g_wl82_engine, msg.payload[0]);
                rsp_len = fullanet_encode(FULLANET_CMD_RSP_OK, NULL, 0, rsp, sizeof(rsp));
            }
            break;
        case FULLANET_CMD_SET_PARAM:
            if (msg.payload_len >= 2u) {
                float val = (float)msg.payload[1] / 127.0f;
                fulla_engine_set_param(&g_wl82_engine, msg.payload[0], val);
                rsp_len = fullanet_encode(FULLANET_CMD_RSP_OK, NULL, 0, rsp, sizeof(rsp));
            }
            break;
        case FULLANET_CMD_ENTER_BOOTLOADER:
            rsp_len = fullanet_encode(FULLANET_CMD_RSP_OK, NULL, 0, rsp, sizeof(rsp));
            if (rsp_len > 0) fulla_hal_usb_midi_send(rsp, rsp_len);
            fulla_hal_enter_bootloader();
            return;
        default:
            rsp_len = fullanet_encode(FULLANET_CMD_RSP_ERR, NULL, 0, rsp, sizeof(rsp));
            break;
    }

    if (rsp_len > 0) {
        fulla_hal_usb_midi_send(rsp, rsp_len);
    }
}
