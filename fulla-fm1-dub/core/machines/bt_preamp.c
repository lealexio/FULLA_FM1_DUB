#include "machines/bt_preamp.h"

static const fulla_machine_meta_t PRE_META = {
    .short_name = "PRE",
    .long_name  = "BT PREAMP",
    .mode_names = { "FLAT", "ISOLATOR", "DUB CUT", "" },
    .mode_count = PRE_MODE_COUNT,
    .knob_labels = {
        "SUB",   "BASS", "MID", "TOP",
        "PHONE", "ECHO", "REV", "MASTER"
    }
};

float bt_preamp_iso_gain(float knob_0_1) {
    float k = fulla_clampf(knob_0_1, 0.0f, 1.0f);
    if (k <= 0.01f) {
        return 0.0f; /* True full kill (-inf dB) */
    }
    if (k <= 0.5f) {
        /* Smooth ramp from full kill to unity (0 dB) */
        float t = k / 0.5f;
        return t * t;
    }
    /* Boost up to +12 dB (approx 3.98x linear) */
    float t = (k - 0.5f) / 0.5f;
    return powf(10.0f, (t * 12.0f) / 20.0f);
}

void bt_preamp_set_input(bt_preamp_state_t *s, const float *in_l, const float *in_r) {
    s->in_l = in_l;
    s->in_r = in_r;
}

void bt_preamp_set_kill_mask(bt_preamp_state_t *s, uint8_t mask) {
    s->kill_mask = mask & 0x0Fu;
}

static void pre_reset(void *ptr) {
    bt_preamp_state_t *s = (bt_preamp_state_t *)ptr;
    s->lp90_l.z = s->lp90_r.z = 0.0f;
    s->lp280_l.z = s->lp280_r.z = 0.0f;
    s->lp3200_l.z = s->lp3200_r.z = 0.0f;
    s->dc_l.x1 = s->dc_l.y1 = 0.0f;
    s->dc_r.x1 = s->dc_r.y1 = 0.0f;
    s->kill_mask = 0;
}

static void pre_init(void *ptr, float sample_rate) {
    bt_preamp_state_t *s = (bt_preamp_state_t *)ptr;
    s->sample_rate = sample_rate;
    s->mode = PRE_MODE_ISOLATOR;
    s->in_l = NULL;
    s->in_r = NULL;

    /* Default: all 4 isolator bands at unity (0 dB) */
    s->params[PRE_PARAM_SUB]       = 0.50f;
    s->params[PRE_PARAM_BASS]      = 0.50f;
    s->params[PRE_PARAM_MID]       = 0.50f;
    s->params[PRE_PARAM_TOP]       = 0.50f;
    s->params[PRE_PARAM_PHONE_VOL] = 1.00f;
    s->params[PRE_PARAM_ECHO_SEND] = 0.00f;
    s->params[PRE_PARAM_REV_SEND]  = 0.00f;
    s->params[PRE_PARAM_MASTER]    = 0.70f; /* 0.70 * 1.8 = 1.26x (+2 dB), OCT+ reaches +5.1 dB */

    fulla_lp_set_cutoff(&s->lp90_l,   90.0f,   sample_rate);
    fulla_lp_set_cutoff(&s->lp90_r,   90.0f,   sample_rate);
    fulla_lp_set_cutoff(&s->lp280_l,  280.0f,  sample_rate);
    fulla_lp_set_cutoff(&s->lp280_r,  280.0f,  sample_rate);
    fulla_lp_set_cutoff(&s->lp3200_l, 3200.0f, sample_rate);
    fulla_lp_set_cutoff(&s->lp3200_r, 3200.0f, sample_rate);
    fulla_dc_blocker_init(&s->dc_l, sample_rate);
    fulla_dc_blocker_init(&s->dc_r, sample_rate);
    pre_reset(s);
}

static void pre_note_on(void *ptr, uint8_t midi_note, uint8_t velocity) {
    (void)velocity;
    bt_preamp_state_t *s = (bt_preamp_state_t *)ptr;
    /* Lower keys act as momentary dub band kills (C/D/E/F -> SUB/BASS/MID/TOP) */
    uint8_t idx = (uint8_t)(midi_note % 12u);
    if (idx < 4u) {
        s->kill_mask |= (uint8_t)(1u << idx);
    }
}

static void pre_note_off(void *ptr, uint8_t midi_note) {
    bt_preamp_state_t *s = (bt_preamp_state_t *)ptr;
    uint8_t idx = (uint8_t)(midi_note % 12u);
    if (idx < 4u) {
        s->kill_mask &= (uint8_t)~(1u << idx);
    }
}

static void pre_set_mode(void *ptr, uint8_t mode) {
    bt_preamp_state_t *s = (bt_preamp_state_t *)ptr;
    if (mode < PRE_MODE_COUNT) {
        s->mode = mode;
    }
}

static void pre_set_param(void *ptr, uint8_t param_id, float norm_0_1) {
    bt_preamp_state_t *s = (bt_preamp_state_t *)ptr;
    if (param_id < FULLA_NUM_PARAMS) {
        s->params[param_id] = fulla_clampf(norm_0_1, 0.0f, 1.0f);
    }
}

static void pre_set_hold(void *ptr, bool on) {
    (void)ptr;
    (void)on;
}

static float process_channel(
    float x,
    fulla_onepole_lp_t *lp90,
    fulla_onepole_lp_t *lp280,
    fulla_onepole_lp_t *lp3200,
    fulla_dc_blocker_t *dc,
    float g_sub, float g_bass, float g_mid, float g_top,
    bool bypass_iso
) {
    float y = x;
    if (!bypass_iso) {
        /* Perfect-reconstruction 4-band crossover */
        float sub  = fulla_lp_process(lp90, x);
        float rem1 = x - sub;
        float bass = fulla_lp_process(lp280, rem1);
        float rem2 = rem1 - bass;
        float mid  = fulla_lp_process(lp3200, rem2);
        float top  = rem2 - mid;
        y = sub * g_sub + bass * g_bass + mid * g_mid + top * g_top;
    }
    return fulla_dc_blocker_process(dc, fulla_tanhf(y));
}

static void pre_render(void *ptr, float *out_l, float *out_r, uint32_t num_frames) {
    bt_preamp_state_t *s = (bt_preamp_state_t *)ptr;
    const bool bypass_iso = (s->mode == PRE_MODE_FLAT);
    const float phone_gain = s->params[PRE_PARAM_PHONE_VOL];
    const float master_gain = s->params[PRE_PARAM_MASTER];

    float g_sub  = (s->kill_mask & 0x01u) ? 0.0f : bt_preamp_iso_gain(s->params[PRE_PARAM_SUB]);
    float g_bass = (s->kill_mask & 0x02u) ? 0.0f : bt_preamp_iso_gain(s->params[PRE_PARAM_BASS]);
    float g_mid  = (s->kill_mask & 0x04u) ? 0.0f : bt_preamp_iso_gain(s->params[PRE_PARAM_MID]);
    float g_top  = (s->kill_mask & 0x08u) ? 0.0f : bt_preamp_iso_gain(s->params[PRE_PARAM_TOP]);

    if (s->mode == PRE_MODE_DUB_CUT) {
        /* Harder dub-style cut curve: slightly tighter mid/top when sub is pushed */
        g_mid *= 0.85f;
    }

    const float pre_gain = phone_gain * (master_gain * 1.8f);
    for (uint32_t i = 0; i < num_frames; ++i) {
        float xl = s->in_l ? s->in_l[i] : 0.0f;
        float xr = s->in_r ? s->in_r[i] : 0.0f;

        out_l[i] = process_channel(xl, &s->lp90_l, &s->lp280_l, &s->lp3200_l,
                                   &s->dc_l, g_sub, g_bass, g_mid, g_top, bypass_iso) * pre_gain;
        out_r[i] = process_channel(xr, &s->lp90_r, &s->lp280_r, &s->lp3200_r,
                                   &s->dc_r, g_sub, g_bass, g_mid, g_top, bypass_iso) * pre_gain;
    }
}

const fulla_machine_vtable_t FULLA_MACHINE_PRE = {
    .meta      = &PRE_META,
    .init      = pre_init,
    .reset     = pre_reset,
    .note_on   = pre_note_on,
    .note_off  = pre_note_off,
    .set_mode  = pre_set_mode,
    .set_param = pre_set_param,
    .set_hold  = pre_set_hold,
    .render    = pre_render
};
