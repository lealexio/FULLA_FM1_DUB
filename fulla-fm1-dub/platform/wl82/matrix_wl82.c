#include "matrix_wl82.h"
#include "system/includes.h"
#include "asm/hwi.h"

/*
 * High-speed 10 kHz TIMER5 interrupt matrix scanner for M-VAVE FM-1.
 *
 * Uses exact verified hardware mapping from m-vave/fm1_open/app/board/fm1_input.h:
 *   - 11 columns driven via dual 74HC595 (PA4=SER, PA3=SRCLK, PA1=RCLK) using direct GPIO registers
 *   - 6 rows read with internal pull-ups (PA0, PA5, PA6, PA7, PA8, PB7; active LOW)
 *   - 14 tactile buttons (0..13) + 27 chromatic keys F3..G5 (14..40)
 *   - 7 quadrature encoders scanned every 1.1 ms (909 Hz frame rate!) -> ZERO missed clicks!
 *
 * TIMER5 (0x10900, IRQ 63) runs on Core 0 at priority 5, never starved by LCD blits or I2S.
 */

#define FM1_PA        0u
#define FM1_PB        1u
#define FM1_OUT       0u
#define FM1_IN        4u
#define FM1_DIR       8u
#define FM1_DIE      12u
#define FM1_PU       16u
#define FM1_PD       20u
#define FM1_PR(p, o) (((volatile uint32_t *)(uintptr_t)0x50000u)[16u * (p) + (o) / 4u])

#define REG32(addr)  (*(volatile uint32_t *)(uintptr_t)(addr))
#define FM1_TMR5_CON 0x10900u
#define FM1_TMR5_CNT 0x10904u
#define FM1_TMR5_PRD 0x10908u

#define FM1_NCOL 11u
#define FM1_NKEY 41u
#define FM1_NENC  7u

extern void fulla_wl82_note_on(uint8_t note, uint8_t velocity);
extern void fulla_wl82_note_off(uint8_t note);
extern void fulla_wl82_next_machine(void);
extern void fulla_wl82_step_machine(int delta);
extern void fulla_wl82_go_home(void);
extern void fulla_wl82_toggle_hold(void);
extern void fulla_wl82_toggle_shift(void);
extern void fulla_wl82_toggle_fx_page(void);
extern void fulla_wl82_toggle_mono(void);
extern void fulla_wl82_set_bt_echo_throw(bool on);
extern void fulla_wl82_cycle_repeat_mode(void);
extern void fulla_wl82_cycle_arp(void);
extern void fulla_wl82_toggle_seq_play(void);
extern void fulla_wl82_adjust_machine_level(int delta);
extern void fulla_wl82_step_mode(int delta);
extern void fulla_wl82_adjust_knob(uint8_t idx, int delta);
extern void fulla_wl82_adjust_echo_color(int delta);
extern void fulla_bt_pair_60s(void);

/* Packed (col << 4) | row: 0..13 buttons, 14..40 chromatic keys F3 (MIDI 53)..G5 (MIDI 79) */
static const uint8_t FM1_KEY_PIN[FM1_NKEY] = {
    0x04, 0x14,                                     /* 0: OCT-, 1: OCT+ */
    0x61, 0x41, 0x21, 0x01,                         /* 2: FX, 3: SEL, 4: ENV, 5: LFO */
    0x92, 0x82,                                     /* 6: EDIT, 7: GLO */
    0x71, 0x51, 0x31, 0x11,                         /* 8: HOME, 9: SAVE, 10: ARP, 11: SEQ */
    0xA2, 0x72,                                     /* 12: PLAY, 13: REC */
    0x34, 0x24, 0x54, 0x44, 0x74, 0x64, 0x84, 0x94, 0xA4,
    0x03, 0x13, 0x23, 0x33, 0x43, 0x53, 0x63, 0x73, 0x83,
    0x93, 0xA3, 0x02, 0x12, 0x22, 0x32, 0x42, 0x62, 0x52
};

/* 7 quadrature rotary encoders (col << 4 | row for pin A, pin B) */
static const uint8_t FM1_ENC_PIN[FM1_NENC][2] = {
    { 0x00, 0x10 }, /* 0: SELECT */
    { 0x20, 0x30 }, /* 1: ALGORITHM */
    { 0x81, 0x91 }, /* 2: KNOB 1 */
    { 0x80, 0x90 }, /* 3: KNOB 2 */
    { 0x60, 0x70 }, /* 4: KNOB 3 */
    { 0x40, 0x50 }, /* 5: KNOB 4 */
    { 0x05, 0x15 }, /* 6: PRESETS */
};

static const int8_t FM1_QUAD[16] = {
     0,  1, -1,  0,
    -1,  0,  0,  1,
     1,  0,  0, -1,
     0, -1,  1,  0
};

/* Scanner state updated strictly inside TIMER5 ISR */
static volatile uint32_t g_isr_notes = 0;
static volatile uint32_t g_isr_buttons = 0;
static volatile int16_t  g_isr_enc_steps[FM1_NENC];

static uint8_t  g_rows[FM1_NCOL];
static uint8_t  g_press_cnt[FM1_NKEY];
static uint8_t  g_release_cnt[FM1_NKEY];
static uint8_t  g_enc_prev[FM1_NENC];
static uint8_t  g_enc_last[FM1_NENC];
static uint8_t  g_enc_rest[FM1_NENC];
static uint8_t  g_enc_home[FM1_NENC];
static uint8_t  g_enc_sth[FM1_NENC];
static uint8_t  g_enc_stc[FM1_NENC];
static uint8_t  g_enc_still[FM1_NENC];
static int8_t   g_enc_sub[FM1_NENC];
static int8_t   g_enc_dir[FM1_NENC];
static uint8_t  g_cur_col = 0;

/* Main-task shadows for edge detection */
static uint32_t g_prev_notes = 0;
static uint32_t g_prev_buttons = 0;

/* Direct-register 74HC595 shift+latch matching fm1-x0x timing cleanly across all 16 bits */
static inline void sr_shift_and_latch(unsigned column) {
    unsigned word = 65535u ^ (1u << column);
    if (column < 2u) {
        word ^= 1u << (11u + column);
    }

    for (int b = 15; b >= 0; --b) {
        if ((word >> b) & 1u) {
            FM1_PR(FM1_PA, FM1_OUT) |= (1u << 4);  /* PA4 SER = 1 */
        } else {
            FM1_PR(FM1_PA, FM1_OUT) &= ~(1u << 4); /* PA4 SER = 0 */
        }
        FM1_PR(FM1_PA, FM1_OUT) |= (1u << 3);      /* PA3 SRCLK = 1 */
        FM1_PR(FM1_PA, FM1_OUT) &= ~(1u << 3);     /* PA3 SRCLK = 0 */
    }
    FM1_PR(FM1_PA, FM1_OUT) |= (1u << 1);          /* PA1 RCLK = 1 */
    FM1_PR(FM1_PA, FM1_OUT) &= ~(1u << 1);         /* PA1 RCLK = 0 */
}

static inline unsigned contact(uint8_t pin) {
    return (g_rows[pin >> 4] >> (pin & 0x0Fu)) & 1u;
}

static void scan_decode_frame(void) {
    for (unsigned k = 0; k < FM1_NKEY; ++k) {
        unsigned down = contact(FM1_KEY_PIN[k]);
        uint32_t mask = 1u << (k < 14u ? k : (k - 14u));
        volatile uint32_t *bits = (k < 14u) ? &g_isr_buttons : &g_isr_notes;
        if (down) {
            g_release_cnt[k] = 0;
            if (g_press_cnt[k] < 2u && ++g_press_cnt[k] == 2u) {
                *bits |= mask;
            }
        } else {
            g_press_cnt[k] = 0;
            if (g_release_cnt[k] < 8u && ++g_release_cnt[k] == 8u) {
                *bits &= ~mask;
            }
        }
    }

    /* Quadrature decoder + adaptive detent learner (proven fm1-x0x half/full-cycle algorithm) */
    for (unsigned e = 0; e < FM1_NENC; ++e) {
        unsigned cur = (contact(FM1_ENC_PIN[e][0]) << 1) | contact(FM1_ENC_PIN[e][1]);
        if (cur != g_enc_last[e]) {
            g_enc_last[e] = (uint8_t)cur;
            g_enc_still[e] = 0;
        }
        if (g_enc_prev[e] == 0xFFu) {
            g_enc_prev[e] = (uint8_t)cur;
            g_enc_rest[e] = (uint8_t)(1u << cur);
            g_enc_home[e] = (uint8_t)cur;
        }
        if (g_enc_still[e] < 255u && ++g_enc_still[e] == 40u) {
            uint32_t h = g_enc_home[e];
            if (cur == h && g_enc_sth[e] < 255u) {
                g_enc_sth[e]++;
            } else if (cur == (h ^ 3u) && g_enc_stc[e] < 255u) {
                g_enc_stc[e]++;
            }
            if (g_enc_sth[e] >= 200u || g_enc_stc[e] >= 200u) {
                g_enc_sth[e] >>= 1;
                g_enc_stc[e] >>= 1;
            }
            g_enc_rest[e] = (uint8_t)((1u << h) |
                ((g_enc_stc[e] >= 3u && (uint32_t)g_enc_stc[e] * 3u >= (uint32_t)g_enc_sth[e])
                 ? (1u << (h ^ 3u)) : 0u));
        }
        if (cur == g_enc_prev[e]) {
            continue;
        }
        uint32_t idx = ((uint32_t)g_enc_prev[e] << 2) | cur;
        int8_t delta = FM1_QUAD[idx];
        if (delta != 0) {
            int sub = (int)g_enc_sub[e] + (int)delta;
            if (sub > 16) sub = 16;
            if (sub < -16) sub = -16;
            g_enc_sub[e] = (int8_t)sub;
            g_enc_dir[e] = delta;
        } else {
            /* Skipped intermediate state on fast flick: advance two steps in current direction */
            int sub = (int)g_enc_sub[e] + 2 * (int)g_enc_dir[e];
            if (sub > 16) sub = 16;
            if (sub < -16) sub = -16;
            g_enc_sub[e] = (int8_t)sub;
        }
        g_enc_prev[e] = (uint8_t)cur;
        if ((g_enc_rest[e] >> cur) & 1u) {
            if (g_enc_sub[e] >= 2) {
                if (g_isr_enc_steps[e] < 32767) g_isr_enc_steps[e]++;
            } else if (g_enc_sub[e] <= -2) {
                if (g_isr_enc_steps[e] > -32768) g_isr_enc_steps[e]--;
            }
            g_enc_sub[e] = 0;
        }
    }
}

/* 10 kHz TIMER5 interrupt (Core 0, priority 5) */
static ___interrupt void fulla_panel_isr(void) {
    REG32(FM1_TMR5_CON) |= 0x4000u; /* Clear pending flag */

    /* Read settled row levels for the column latched 100 us ago */
    unsigned col = g_cur_col;
    uint32_t a = FM1_PR(FM1_PA, FM1_IN);
    uint32_t b = FM1_PR(FM1_PB, FM1_IN);
    g_rows[col] = (uint8_t)(~((a & 1u) | ((a >> 4) & 30u) | ((b >> 2) & 32u)) & 0x3Fu);

    /* Latch next column immediately so it has a full 100 us to settle */
    unsigned next = (col == (FM1_NCOL - 1u)) ? 0u : (col + 1u);
    g_cur_col = (uint8_t)next;
    sr_shift_and_latch(next);

    /* Decode entire frame every 11 ticks (909 Hz!) */
    if (col == (FM1_NCOL - 1u)) {
        scan_decode_frame();
    }
}

static void on_button_press(unsigned idx) {
    switch (idx) {
        case 0:  fulla_wl82_adjust_machine_level(-1); break; /* OCT- -> Machine Level -5% */
        case 1:  fulla_wl82_adjust_machine_level(1);  break; /* OCT+ -> Machine Level +5% */
        case 2:  fulla_wl82_toggle_fx_page();    break; /* FX */
        case 3:  fulla_wl82_next_machine();      break; /* SEL */
        case 4:  fulla_wl82_set_bt_echo_throw(true); break; /* ENV (momentary BT Echo throw) */
        case 5:  fulla_wl82_cycle_repeat_mode();     break; /* LFO -> 1-SHOT / RPT 4..18 Hz */
        case 6:  fulla_wl82_toggle_shift();          break; /* EDIT */
        case 7:  fulla_wl82_toggle_mono();       break; /* GLO */
        case 8:  fulla_wl82_go_home();           break; /* HOME */
        case 9:  fulla_bt_pair_60s();            break; /* SAVE -> PAIR 60s BT */
        case 10: fulla_wl82_cycle_arp();         break; /* ARP */
        case 11: fulla_wl82_toggle_seq_play();   break; /* SEQ */
        case 12: fulla_wl82_next_machine();      break; /* PLAY */
        case 13: fulla_wl82_toggle_hold();       break; /* REC */
        default: break;
    }
}

static void on_encoder_step(unsigned enc, int delta) {
    switch (enc) {
        case 0: fulla_wl82_step_machine(delta);      break; /* SELECT */
        case 1: fulla_wl82_step_mode(delta);         break; /* ALGORITHM */
        case 2: fulla_wl82_adjust_knob(0u, delta);   break; /* KNOB 1 */
        case 3: fulla_wl82_adjust_knob(1u, delta);   break; /* KNOB 2 */
        case 4: fulla_wl82_adjust_knob(2u, delta);   break; /* KNOB 3 */
        case 5: fulla_wl82_adjust_knob(3u, delta);   break; /* KNOB 4 */
        case 6: fulla_wl82_adjust_echo_color(delta); break; /* PRESETS */
        default: break;
    }
}

void fulla_matrix_init(void) {
    /* Configure PA0, PA5..PA8, PB7 as inputs with pull-ups; PA1, PA3, PA4 as outputs; PA2 LOW */
    const uint32_t a_in  = 1u | (15u << 5);
    const uint32_t a_out = (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4);
    FM1_PR(FM1_PA, FM1_DIE) |= a_in | a_out;
    FM1_PR(FM1_PB, FM1_DIE) |= (1u << 7);
    FM1_PR(FM1_PA, FM1_OUT) &= ~a_out; /* keeps PA2 (BL + /OE) LOW */
    FM1_PR(FM1_PA, FM1_DIR) = (FM1_PR(FM1_PA, FM1_DIR) | a_in) & ~a_out;
    FM1_PR(FM1_PB, FM1_DIR) |= (1u << 7);
    FM1_PR(FM1_PA, FM1_PU)  = (FM1_PR(FM1_PA, FM1_PU) | a_in) & ~a_out;
    FM1_PR(FM1_PA, FM1_PD)  &= ~(a_in | a_out);
    FM1_PR(FM1_PB, FM1_PU)  |= (1u << 7);
    FM1_PR(FM1_PB, FM1_PD)  &= ~(1u << 7);

    g_isr_notes = 0;
    g_isr_buttons = 0;
    g_prev_notes = 0;
    g_prev_buttons = 0;
    for (unsigned i = 0; i < FM1_NKEY; ++i) {
        g_press_cnt[i] = 0;
        g_release_cnt[i] = 0;
    }
    for (unsigned e = 0; e < FM1_NENC; ++e) {
        g_enc_prev[e] = 0xFFu;
        g_enc_last[e] = 0xFFu;
        g_enc_rest[e] = 0;
        g_enc_home[e] = 0;
        g_enc_sth[e] = 0;
        g_enc_stc[e] = 0;
        g_enc_still[e] = 0;
        g_enc_sub[e] = 0;
        g_enc_dir[e] = 0;
        g_isr_enc_steps[e] = 0;
    }
    for (unsigned c = 0; c < FM1_NCOL; ++c) {
        g_rows[c] = 0;
    }

    g_cur_col = 0;
    sr_shift_and_latch(0);

    /* Start TIMER5 @ 10 kHz (IRQ 63, Core 0, priority 5 — matches official fm1_open) */
    REG32(FM1_TMR5_CON) = 0x4000u;
    REG32(FM1_TMR5_CNT) = 0u;
    REG32(FM1_TMR5_PRD) = 600u;
    request_irq(IRQ_TIMER5_IDX, 5, fulla_panel_isr, 0);
    REG32(FM1_TMR5_CON) = 0x4019u;
}

void fulla_matrix_dispatch(void) {
    /* 1. Dispatch 27 note keys (F3=53 .. G5=79) */
    uint32_t notes = g_isr_notes;
    uint32_t n_diff = notes ^ g_prev_notes;
    if (n_diff) {
        g_prev_notes = notes;
        for (unsigned i = 0; i < 27u; ++i) {
            uint32_t bit = 1u << i;
            if (!(n_diff & bit)) continue;
            uint8_t midi = (uint8_t)(53u + i);
            if (notes & bit) fulla_wl82_note_on(midi, 115);
            else             fulla_wl82_note_off(midi);
        }
    }

    /* 2. Dispatch 14 tactile buttons (press + release for momentary ENV BT-Echo throw) */
    uint32_t btns = g_isr_buttons;
    uint32_t b_diff = btns ^ g_prev_buttons;
    uint32_t b_pressed  = btns & b_diff;
    uint32_t b_released = (~btns) & b_diff;
    g_prev_buttons = btns;
    if (b_pressed) {
        for (unsigned i = 0; i < 14u; ++i) {
            if (b_pressed & (1u << i)) {
                on_button_press(i);
            }
        }
    }
    if (b_released & (1u << 4)) {
        fulla_wl82_set_bt_echo_throw(false); /* Release ENV -> stop BT Echo send */
    }

    /* 3. Atomically consume accumulated rotary encoder detents */
    int16_t steps_snap[FM1_NENC];
    local_irq_disable();
    for (unsigned e = 0; e < FM1_NENC; ++e) {
        steps_snap[e] = g_isr_enc_steps[e];
        g_isr_enc_steps[e] = 0;
    }
    local_irq_enable();
    for (unsigned e = 0; e < FM1_NENC; ++e) {
        if (steps_snap[e] != 0) {
            on_encoder_step(e, (int)steps_snap[e]);
        }
    }
}
