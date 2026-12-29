#include "ui/ui_compositor.h"
#include "ui/ui_sprites.h"
#include "ui/ui_boot_logo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Sound-system dub palette (RGB565) */
#define COL_BG        FULLA_RGB565( 10,  14,  18)
#define COL_CRT_BG    FULLA_RGB565(  6,  11,  14)
#define COL_BAR       FULLA_RGB565( 18,  26,  32)
#define COL_BORDER    FULLA_RGB565( 48,  66,  78)
#define COL_GRID      FULLA_RGB565( 22,  34,  40)
#define COL_TEXT      FULLA_RGB565(238, 244, 240)
#define COL_MUTED     FULLA_RGB565(132, 152, 162)
#define COL_GREEN     FULLA_RGB565( 46, 214, 114)
#define COL_GREEN_DIM FULLA_RGB565( 20,  58,  34)
#define COL_AMBER     FULLA_RGB565(250, 184,  40)
#define COL_AMBER_DIM FULLA_RGB565( 88,  58,  14)
#define COL_RED       FULLA_RGB565(240,  72,  64)
#define COL_RED_DIM   FULLA_RGB565( 78,  24,  22)
#define COL_CYAN      FULLA_RGB565( 48, 212, 232)
#define COL_CYAN_DIM  FULLA_RGB565( 16,  64,  74)
#define COL_WHITE     FULLA_RGB565(255, 255, 240)

/* Compact 5x7 ASCII font (indices 32..95, uppercase + digits + basic symbols) */
static const uint8_t FONT_5X7[64][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x00,0x00,0x5F,0x00,0x00}, /* '!' */
    {0x00,0x07,0x00,0x07,0x00}, /* '"' */
    {0x14,0x7F,0x14,0x7F,0x14}, /* '#' */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* '$' */
    {0x23,0x13,0x08,0x64,0x62}, /* '%' */
    {0x36,0x49,0x55,0x22,0x50}, /* '&' */
    {0x00,0x05,0x03,0x00,0x00}, /* '\'' */
    {0x00,0x1C,0x22,0x41,0x00}, /* '(' */
    {0x00,0x41,0x22,0x1C,0x00}, /* ')' */
    {0x14,0x08,0x3E,0x08,0x14}, /* '*' */
    {0x08,0x08,0x3E,0x08,0x08}, /* '+' */
    {0x00,0x50,0x30,0x00,0x00}, /* ',' */
    {0x08,0x08,0x08,0x08,0x08}, /* '-' */
    {0x00,0x60,0x60,0x00,0x00}, /* '.' */
    {0x20,0x10,0x08,0x04,0x02}, /* '/' */
    {0x3E,0x51,0x49,0x45,0x3E}, /* '0' */
    {0x00,0x42,0x7F,0x40,0x00}, /* '1' */
    {0x42,0x61,0x51,0x49,0x46}, /* '2' */
    {0x21,0x41,0x45,0x4B,0x31}, /* '3' */
    {0x18,0x14,0x12,0x7F,0x10}, /* '4' */
    {0x27,0x45,0x45,0x45,0x39}, /* '5' */
    {0x3C,0x4A,0x49,0x49,0x30}, /* '6' */
    {0x01,0x71,0x09,0x05,0x03}, /* '7' */
    {0x36,0x49,0x49,0x49,0x36}, /* '8' */
    {0x06,0x49,0x49,0x29,0x1E}, /* '9' */
    {0x00,0x36,0x36,0x00,0x00}, /* ':' */
    {0x00,0x56,0x36,0x00,0x00}, /* ';' */
    {0x08,0x14,0x22,0x41,0x00}, /* '<' */
    {0x14,0x14,0x14,0x14,0x14}, /* '=' */
    {0x00,0x41,0x22,0x14,0x08}, /* '>' */
    {0x02,0x01,0x51,0x09,0x06}, /* '?' */
    {0x32,0x49,0x79,0x41,0x3E}, /* '@' */
    {0x7E,0x11,0x11,0x11,0x7E}, /* 'A' */
    {0x7F,0x49,0x49,0x49,0x36}, /* 'B' */
    {0x3E,0x41,0x41,0x41,0x22}, /* 'C' */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' */
    {0x7F,0x49,0x49,0x49,0x41}, /* 'E' */
    {0x7F,0x09,0x09,0x09,0x01}, /* 'F' */
    {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' */
    {0x00,0x41,0x7F,0x41,0x00}, /* 'I' */
    {0x20,0x40,0x41,0x3F,0x01}, /* 'J' */
    {0x7F,0x08,0x14,0x22,0x41}, /* 'K' */
    {0x7F,0x40,0x40,0x40,0x40}, /* 'L' */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' */
    {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' */
    {0x7F,0x09,0x09,0x09,0x06}, /* 'P' */
    {0x3E,0x41,0x51,0x21,0x5E}, /* 'Q' */
    {0x7F,0x09,0x19,0x29,0x46}, /* 'R' */
    {0x46,0x49,0x49,0x49,0x31}, /* 'S' */
    {0x01,0x01,0x7F,0x01,0x01}, /* 'T' */
    {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' */
    {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' */
    {0x63,0x14,0x08,0x14,0x63}, /* 'X' */
    {0x07,0x08,0x70,0x08,0x07}, /* 'Y' */
    {0x61,0x51,0x49,0x45,0x43}, /* 'Z' */
    {0x00,0x7F,0x41,0x41,0x00}, /* '[' */
    {0x02,0x04,0x08,0x10,0x20}, /* '\\' */
    {0x00,0x41,0x41,0x7F,0x00}, /* ']' */
    {0x04,0x02,0x01,0x02,0x04}, /* '^' */
    {0x40,0x40,0x40,0x40,0x40}, /* '_' */
};

typedef struct {
    uint16_t *fb;
    uint16_t y0;
    uint16_t y1;
} strip_ctx_t;

static inline void put_px(const strip_ctx_t *c, int x, int y, uint16_t col) {
    if (x < 0 || x >= (int)FULLA_LCD_WIDTH) return;
    if (y < (int)c->y0 || y >= (int)c->y1) return;
    c->fb[(uint32_t)(y - (int)c->y0) * FULLA_LCD_WIDTH + (uint32_t)x] = col;
}

static void fill_rect(const strip_ctx_t *c, int x, int y, int w, int h, uint16_t col) {
    int xa = (x < 0) ? 0 : x;
    int xb = (x + w > (int)FULLA_LCD_WIDTH) ? (int)FULLA_LCD_WIDTH : (x + w);
    int ya = (y < (int)c->y0) ? (int)c->y0 : y;
    int yb = (y + h > (int)c->y1) ? (int)c->y1 : (y + h);
    for (int py = ya; py < yb; ++py) {
        uint16_t *row = &c->fb[(uint32_t)(py - (int)c->y0) * FULLA_LCD_WIDTH];
        for (int px = xa; px < xb; ++px) {
            row[px] = col;
        }
    }
}

static void draw_rect_outline(const strip_ctx_t *c, int x, int y, int w, int h, uint16_t col) {
    fill_rect(c, x, y, w, 1, col);
    fill_rect(c, x, y + h - 1, w, 1, col);
    fill_rect(c, x, y, 1, h, col);
    fill_rect(c, x + w - 1, y, 1, h, col);
}

static void draw_line(const strip_ctx_t *c, int x0, int y0, int x1, int y1, uint16_t col) {
    int dx = abs(x1 - x0), sx = (x0 < x1) ? 1 : -1;
    int dy = -abs(y1 - y0), sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put_px(c, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_circle_filled(const strip_ctx_t *c, int cx, int cy, int r, uint16_t col) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) {
                put_px(c, cx + dx, cy + dy, col);
            }
        }
    }
}

/* Draw side sound-wave arcs clipped tightly to the current DMA strip */
static void draw_wave_arc(const strip_ctx_t *c, int cx, int cy, int r, int dir, uint16_t col) {
    for (int i = -7; i <= 7; ++i) {
        float ang = (float)i * 0.14f;
        int x = cx + dir * (int)(cosf(ang) * (float)r);
        int y = cy + (int)(sinf(ang) * (float)r);
        put_px(c, x, y, col);
        put_px(c, x + dir, y, col);
    }
}

/* Blit indexed-palette Flash sprite with index 0 = transparent, strictly strip-clipped */
static void draw_sprite(const strip_ctx_t *c, const fulla_sprite_t *sp, int dst_x, int dst_y) {
    int sy0 = (int)c->y0 - dst_y;
    int sy1 = (int)c->y1 - dst_y;
    if (sy0 < 0) sy0 = 0;
    if (sy1 > (int)sp->height) sy1 = (int)sp->height;
    if (sy0 >= sy1) return;

    int sx0 = (dst_x < 0) ? -dst_x : 0;
    int sx1 = (dst_x + (int)sp->width > (int)FULLA_LCD_WIDTH)
              ? ((int)FULLA_LCD_WIDTH - dst_x) : (int)sp->width;
    if (sx0 >= sx1) return;

    for (int sy = sy0; sy < sy1; ++sy) {
        const uint8_t *src = &sp->pixels[(uint32_t)sy * sp->width];
        uint16_t *dst = &c->fb[(uint32_t)(dst_y + sy - (int)c->y0) * FULLA_LCD_WIDTH + (uint32_t)dst_x];
        for (int sx = sx0; sx < sx1; ++sx) {
            uint8_t idx = src[sx];
            if (idx != 0 && idx < sp->pal_len) {
                dst[sx] = sp->palette[idx];
            }
        }
    }
}

static void draw_text(const strip_ctx_t *c, int x, int y, const char *str, uint16_t col, int scale) {
    if (!str) return;
    int cx = x;
    while (*str) {
        unsigned char ch = (unsigned char)*str++;
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32);
        if (ch >= 32 && ch <= 95) {
            const uint8_t *g = FONT_5X7[ch - 32];
            for (int col_i = 0; col_i < 5; ++col_i) {
                uint8_t bits = g[col_i];
                for (int row_i = 0; row_i < 7; ++row_i) {
                    if (bits & (1u << row_i)) {
                        fill_rect(c, cx + col_i * scale, y + row_i * scale, scale, scale, col);
                    }
                }
            }
        }
        cx += 6 * scale;
    }
}

static void draw_top_bar(const strip_ctx_t *c, const fulla_ui_snapshot_t *s) {
    fill_rect(c, 0, 0, FULLA_LCD_WIDTH, FULLA_TOP_BAR_H, COL_BAR);
    fill_rect(c, 0, FULLA_TOP_BAR_H - 1, FULLA_LCD_WIDTH, 1, COL_BORDER);

    uint16_t mcol = (s->machine_id == MACHINE_NJD)  ? COL_AMBER
                  : (s->machine_id == MACHINE_SYN)  ? COL_CYAN
                  : (s->machine_id == MACHINE_LICK) ? COL_RED
                  : COL_GREEN;
    fill_rect(c, 4, 4, 38, 20, mcol);
    draw_text(c, 8, 10, s->machine_short, COL_BG, 1);

    char buf[24];
    snprintf(buf, sizeof(buf), "P%02u", (unsigned)(s->preset_index + 1u));
    draw_text(c, 46, 10, buf, COL_TEXT, 1);

    snprintf(buf, sizeof(buf), "%uBPM", (unsigned)(s->bpm + 0.5f));
    draw_text(c, 70, 10, buf, COL_MUTED, 1);

    /* Status badge or live knob popup right beside battery icon */
    if (s->top_popup && s->top_popup[0]) {
        draw_text(c, 122, 10, s->top_popup, COL_AMBER, 1);
    } else if (s->clip_flag) {
        draw_text(c, 134, 10, "CLIP", COL_RED, 1);
    } else if (s->dry_only) {
        draw_text(c, 134, 10, "DRY", COL_AMBER, 1);
    } else if (s->fx_page) {
        draw_text(c, 134, 10, "FX", COL_AMBER, 1);
    } else if (s->bt_connected) {
        draw_text(c, 134, 10, "BT", COL_CYAN, 1);
    } else if (s->freeze) {
        draw_text(c, 134, 10, "FRZ", COL_CYAN, 1);
    } else if (s->hold) {
        draw_text(c, 134, 10, "HLD", COL_CYAN, 1);
    } else if (s->arp_mode) {
        static const char *const arp_badges[4] = { "", "ARPU", "ARPD", "ARPR" };
        draw_text(c, 134, 10, arp_badges[s->arp_mode & 3u], COL_CYAN, 1);
    }

    /* Crisp retro battery icon */
    fill_rect(c, 198, 8, 30, 12, COL_BORDER);
    fill_rect(c, 200, 10, 26, 8, COL_BG);
    fill_rect(c, 228, 11, 3, 6, COL_BORDER);
    int bw = (int)((s->battery_pct * 24u) / 100u);
    uint16_t bcol = (s->battery_pct < 20u) ? COL_RED : (s->battery_pct < 40u ? COL_AMBER : COL_GREEN);
    fill_rect(c, 201, 11, bw, 6, bcol);
}

static void draw_vu_meter(const strip_ctx_t *c, float vu) {
    /* 21 crisp segmented LEDs (green bottom, amber mid, red peak) */
    const int x = 221;
    const int w = 11;
    const int top_y = 36;
    const int segs = 21;
    const int step = 7;
    int lit = (int)(fulla_clampf(vu, 0.0f, 1.0f) * (float)segs + 0.3f);

    for (int i = 0; i < segs; ++i) {
        int sy = top_y + (segs - 1 - i) * step;
        int on = (i < lit);
        uint16_t col;
        if (i >= 17)      col = on ? COL_RED   : COL_RED_DIM;
        else if (i >= 13) col = on ? COL_AMBER : COL_AMBER_DIM;
        else              col = on ? COL_GREEN : COL_GREEN_DIM;
        fill_rect(c, x, sy, w, 4, col);
    }
}

static void draw_crt_scope(const strip_ctx_t *c, const fulla_ui_snapshot_t *s) {
    const int sx = 10, sy = 138, sw = 203, sh = 48;
    const int mid_y = sy + sh / 2;

    fill_rect(c, sx, sy, sw, sh, COL_CRT_BG);
    draw_rect_outline(c, sx, sy, sw, sh, COL_BORDER);

    /* Subtle CRT graticule lines */
    for (int gx = sx + 25; gx < sx + sw - 2; gx += 25) {
        fill_rect(c, gx, sy + 1, 1, sh - 2, COL_GRID);
    }
    fill_rect(c, sx + 1, mid_y, sw - 2, 1, COL_GRID);
    fill_rect(c, sx + 1, mid_y - 12, sw - 2, 1, FULLA_RGB565(14, 22, 26));
    fill_rect(c, sx + 1, mid_y + 12, sw - 2, 1, FULLA_RGB565(14, 22, 26));

    uint16_t wcol = (s->machine_id == MACHINE_SYN)  ? COL_CYAN
                  : (s->machine_id == MACHINE_LICK) ? COL_AMBER
                  : COL_GREEN;
    uint16_t gcol = (s->machine_id == MACHINE_SYN)  ? COL_CYAN_DIM
                  : (s->machine_id == MACHINE_LICK) ? COL_AMBER_DIM
                  : FULLA_RGB565(18, 84, 52);

    int prev_x = sx + 3;
    int prev_y = mid_y;
    for (int i = 0; i < (int)FULLA_SCOPE_SAMPLES; ++i) {
        int px = sx + 3 + (i * (sw - 6)) / (int)(FULLA_SCOPE_SAMPLES - 1u);
        int py = mid_y - (int)(fulla_clampf(s->scope[i], -1.0f, 1.0f) * 19.0f);
        if (i > 0) {
            draw_line(c, prev_x, prev_y + 1, px, py + 1, gcol);
            draw_line(c, prev_x, prev_y, px, py, wcol);
        }
        prev_x = px;
        prev_y = py;
    }
}

static void draw_center_art(const strip_ctx_t *c, const fulla_ui_snapshot_t *s) {
    const float phase = s->anim_phase * FULLA_TWO_PI;
    const float energy = fulla_clampf(s->vu_l, 0.0f, 1.0f);

    fill_rect(c, 0, FULLA_TOP_BAR_H, FULLA_LCD_WIDTH,
              FULLA_LCD_HEIGHT - FULLA_TOP_BAR_H - FULLA_BOT_BAR_H, COL_BG);

    /* Subtle retro scanlines in background */
    for (int sy = (int)FULLA_TOP_BAR_H; sy < (int)(FULLA_LCD_HEIGHT - FULLA_BOT_BAR_H); sy += 4) {
        fill_rect(c, 0, sy, FULLA_LCD_WIDTH, 1, FULLA_RGB565(7, 10, 14));
    }

    /* Mode caption & optional hardware diagnostic line */
    draw_text(c, 8, 34, s->mode_name, COL_MUTED, 1);
    if (s->diag_text) {
        draw_text(c, 8, 44, s->diag_text, COL_CYAN, 1);
    }

    if (s->machine_id == MACHINE_NJD) {
        /* Shaking retro steel-and-wood dub siren box reacting to LFO & audio level */
        int shake_amp = (energy > 0.08f) ? 2 : 0;
        int sx = 52 + (int)(sinf(phase * 9.0f) * (float)shake_amp);
        int sy = 36 + (int)(cosf(phase * 11.0f) * (float)shake_amp);
        draw_sprite(c, &FULLA_SPRITE_NJD, sx, sy);

        /* Blinking glowing beacon LED core dead-center on the red glass dome */
        if (energy > 0.12f || sinf(phase * 2.0f) > 0.3f) {
            draw_circle_filled(c, sx + 53, sy + 16, 4, (energy > 0.45f) ? COL_WHITE : COL_AMBER);
        }

        /* Pulsing amber soundwave arcs radiating from both sides of the box */
        int pulse = (int)(s->anim_phase * 14.0f);
        uint16_t a1 = (energy > 0.08f) ? COL_AMBER : COL_AMBER_DIM;
        uint16_t a2 = (energy > 0.25f) ? COL_RED   : COL_AMBER_DIM;
        draw_wave_arc(c, sx + 12,  sy + 54, 18 + (pulse % 10), -1, a1);
        draw_wave_arc(c, sx + 12,  sy + 54, 28 + (pulse % 10), -1, a2);
        draw_wave_arc(c, sx + 102, sy + 54, 18 + (pulse % 10),  1, a1);
        draw_wave_arc(c, sx + 102, sy + 54, 28 + (pulse % 10),  1, a2);
    } else if (s->machine_id == MACHINE_SYN) {
        /* Hovering UFO saucer + hexagonal Synare pad with pulsing cyan energy arcs */
        int bob = (int)(sinf(phase * 2.0f) * 3.0f);
        int sx = 38;
        int sy = 48 + bob;
        draw_sprite(c, &FULLA_SPRITE_SYN, sx, sy);

        int pulse = (int)(s->anim_phase * 12.0f);
        uint16_t c1 = (energy > 0.08f) ? COL_CYAN : COL_CYAN_DIM;
        draw_wave_arc(c, sx + 16,  sy + 48, 12 + (pulse % 12), -1, c1);
        draw_wave_arc(c, sx + 122, sy + 48, 12 + (pulse % 12),  1, c1);
    } else if (s->machine_id == MACHINE_LICK) {
        /* Retro dub ray gun firing animated zigzag lightning bolt + sparks */
        int recoil = (energy > 0.15f) ? -3 : 0;
        int sx = 12 + recoil;
        int sy = 56;
        draw_sprite(c, &FULLA_SPRITE_LICK, sx, sy);

        int tip_x = sx + 90;
        int tip_y = sy + 27;
        int end_x = 212;
        int jitter = (int)(sinf(phase * 14.0f) * 6.0f);
        int m1x = tip_x + 30, m1y = tip_y + jitter;
        int m2x = tip_x + 62, m2y = tip_y - jitter;
        int m3x = tip_x + 92, m3y = tip_y + jitter / 2;

        uint16_t bolt = (energy > 0.10f) ? COL_AMBER : COL_RED_DIM;
        uint16_t core = (energy > 0.30f) ? COL_WHITE : COL_AMBER;
        draw_line(c, tip_x, tip_y - 2, m1x, m1y - 2, COL_RED);
        draw_line(c, m1x,   m1y - 2,   m2x, m2y - 2, COL_RED);
        draw_line(c, m2x,   m2y - 2,   m3x, m3y - 1, COL_RED);
        draw_line(c, m3x,   m3y - 1,   end_x, tip_y, COL_RED);

        draw_line(c, tip_x, tip_y, m1x, m1y, bolt);
        draw_line(c, m1x,   m1y,   m2x, m2y, bolt);
        draw_line(c, m2x,   m2y,   m3x, m3y, core);
        draw_line(c, m3x,   m3y,   end_x, tip_y, bolt);

        draw_line(c, tip_x, tip_y + 2, m1x, m1y + 2, COL_RED);
        draw_line(c, m1x,   m1y + 2,   m2x, m2y + 2, COL_RED);
        draw_line(c, m2x,   m2y + 2,   m3x, m3y + 1, COL_RED);
    } else {
        /* 4-band wooden/rack isolator preamp with live rotating knob pointers & spectrum bars */
        const int sx = 28, sy = 56;
        draw_sprite(c, &FULLA_SPRITE_PRE, sx, sy);

        static const int knob_cx[4] = { 29, 62, 94, 126 };
        static const uint16_t bcols[4] = { COL_RED, COL_AMBER, COL_GREEN, COL_CYAN };
        for (int b = 0; b < 4; ++b) {
            float v = fulla_clampf(s->iso_bands[b], 0.0f, 1.0f);
            float ang = (v * 4.6f) - 2.3f; /* sweep -132 deg .. +132 deg */
            int kx = sx + knob_cx[b];
            int ky = sy + 31;
            /* Solid knob cap covers baked vertical tick so only the live needle shows */
            draw_circle_filled(c, kx, ky, 8, FULLA_RGB565(24, 34, 42));
            draw_circle_filled(c, kx, ky, 6, bcols[b]);
            int px = kx + (int)(sinf(ang) * 9.0f);
            int py = ky - (int)(cosf(ang) * 9.0f);
            draw_line(c, kx, ky, px, py, COL_WHITE);

            /* Compact live level bar beneath each rack knob */
            int bx = sx + knob_cx[b] - 12;
            int bw = (int)(v * 24.0f);
            fill_rect(c, bx, sy + 69, 24, 5, COL_GRID);
            if (bw > 0) fill_rect(c, bx, sy + 69, bw, 5, bcols[b]);
        }
    }

    draw_crt_scope(c, s);
    draw_vu_meter(c, energy);
}

static void draw_bottom_bar(const strip_ctx_t *c, const fulla_ui_snapshot_t *s) {
    const int by = FULLA_LCD_HEIGHT - FULLA_BOT_BAR_H;
    fill_rect(c, 0, by, FULLA_LCD_WIDTH, FULLA_BOT_BAR_H, COL_BAR);
    fill_rect(c, 0, by, FULLA_LCD_WIDTH, 1, COL_BORDER);

    /* Line 1: Active FX summary */
    const char *emode = (s->echo_mode == ECHO_TAPE) ? "TAPE"
                      : (s->echo_mode == ECHO_SYNC) ? "SYNC" : "PING";
    const char *rmode = (s->rev_mode == REV_SPRING) ? "SPR" : "HAL";
    char line1[42];
    snprintf(line1, sizeof(line1), "ECHO:%s %ums F%u R:%s %u",
             emode, (unsigned)(s->echo_time_ms + 0.5f),
             (unsigned)(s->echo_feedback * 100.0f),
             rmode, (unsigned)(s->rev_send * 100.0f));
    draw_text(c, 6, by + 6, line1, COL_AMBER, 1);

    /* Line 2: 4 crisp horizontal slider tracks + glowing thumb + label */
    for (int i = 0; i < 4; ++i) {
        int kx = 6 + i * 58;
        int track_w = 50;
        float v = fulla_clampf(s->knob_values[i], 0.0f, 1.0f);
        draw_rect_outline(c, kx, by + 18, track_w, 9,
                          s->fx_page ? COL_AMBER_DIM : COL_BORDER);
        fill_rect(c, kx + 1, by + 19, track_w - 2, 7, COL_CRT_BG);
        int fill = (int)(v * (float)(track_w - 6));
        uint16_t scol = s->fx_page    ? COL_AMBER
                      : s->shift_page ? COL_CYAN
                      : (i % 2 ? COL_CYAN : COL_GREEN);
        if (fill > 0) {
            fill_rect(c, kx + 2, by + 21, fill, 3, scol);
        }
        /* Sliding thumb marker */
        fill_rect(c, kx + 2 + fill, by + 17, 3, 11, COL_WHITE);

        uint16_t lcol = s->fx_page    ? COL_AMBER
                      : s->shift_page ? COL_CYAN
                      : COL_TEXT;
        draw_text(c, kx + 2, by + 31, s->knob_labels[i], lcol, 1);
    }
}

void fulla_ui_render_strip(const fulla_ui_snapshot_t *s, uint16_t *dst_rgb565,
                           uint16_t y0, uint16_t strip_h) {
    if (!s || !dst_rgb565 || strip_h == 0) return;
    strip_ctx_t ctx;
    ctx.fb = dst_rgb565;
    ctx.y0 = y0;
    ctx.y1 = (uint16_t)(y0 + strip_h);
    if (ctx.y1 > FULLA_LCD_HEIGHT) ctx.y1 = FULLA_LCD_HEIGHT;

    if (ctx.y0 < FULLA_TOP_BAR_H) {
        draw_top_bar(&ctx, s);
    }
    if (ctx.y1 > FULLA_TOP_BAR_H && ctx.y0 < (FULLA_LCD_HEIGHT - FULLA_BOT_BAR_H)) {
        draw_center_art(&ctx, s);
    }
    if (ctx.y1 > (FULLA_LCD_HEIGHT - FULLA_BOT_BAR_H)) {
        draw_bottom_bar(&ctx, s);
    }
}

void fulla_ui_render_full(const fulla_ui_snapshot_t *s, uint16_t *dst_rgb565) {
    fulla_ui_render_strip(s, dst_rgb565, 0, FULLA_LCD_HEIGHT);
}

void fulla_ui_render_splash(uint16_t *dst_rgb565, uint16_t y0, uint16_t strip_h,
                            uint8_t progress_0_100) {
    if (!dst_rgb565 || strip_h == 0) return;
    if (progress_0_100 > 100u) progress_0_100 = 100u;

    strip_ctx_t ctx;
    ctx.fb = dst_rgb565;
    ctx.y0 = y0;
    ctx.y1 = (uint16_t)(y0 + strip_h);
    if (ctx.y1 > FULLA_LCD_HEIGHT) ctx.y1 = FULLA_LCD_HEIGHT;

    /* Pure black background */
    fill_rect(&ctx, 0, (int)ctx.y0, (int)FULLA_LCD_WIDTH, (int)(ctx.y1 - ctx.y0), 0x0000u);

    /* Centered 1-bit FULLA AUDIO logo (1.91 KiB in Flash) */
    const int lx = ((int)FULLA_LCD_WIDTH - (int)FULLA_LOGO_W) / 2;
    const int ly = 54;
    int sy0 = (int)ctx.y0 - ly;
    int sy1 = (int)ctx.y1 - ly;
    if (sy0 < 0) sy0 = 0;
    if (sy1 > (int)FULLA_LOGO_H) sy1 = (int)FULLA_LOGO_H;
    for (int sy = sy0; sy < sy1; ++sy) {
        const uint8_t *row = &FULLA_BOOT_LOGO_1BPP[(uint32_t)sy * FULLA_LOGO_ROW_BYTES];
        uint16_t *dst = &ctx.fb[(uint32_t)(ly + sy - (int)ctx.y0) * FULLA_LCD_WIDTH + (uint32_t)lx];
        for (int sx = 0; sx < (int)FULLA_LOGO_W; ++sx) {
            if (row[sx >> 3] & (uint8_t)(1u << (7 - (sx & 7)))) {
                dst[sx] = COL_WHITE;
            }
        }
    }

    /* Subtitle + version */
    draw_text(&ctx, 72, 166, "FM1 DUB", COL_AMBER, 2);
    draw_text(&ctx, 99, 198, "V" FULLA_FW_VERSION, COL_MUTED, 1);

    /* Retro loading bar */
    const int bx = 50, by = 186, bw = 140, bh = 7;
    draw_rect_outline(&ctx, bx, by, bw, bh, COL_BORDER);
    int fill = ((bw - 4) * (int)progress_0_100) / 100;
    if (fill > 0) {
        fill_rect(&ctx, bx + 2, by + 2, fill, bh - 4,
                  (progress_0_100 < 70u) ? COL_AMBER : COL_GREEN);
    }
}
