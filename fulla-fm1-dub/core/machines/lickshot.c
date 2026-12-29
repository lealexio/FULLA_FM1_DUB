#include "machines/lickshot.h"

static const fulla_machine_meta_t LICK_META = {
    .short_name = "LICK",
    .long_name  = "LICKSHOT",
    .mode_names = { "DROP", "RISE", "BOOM", "LONG" },
    .mode_count = LICK_MODE_COUNT,
    .knob_labels = {
        "PITCH", "DECAY", "SPAN", "DRIVE",
        "TONE",  "DIRT",  "MOD",  "LEVEL"
    }
};

static void lick_reset(void *ptr) {
    lickshot_state_t *s = (lickshot_state_t *)ptr;
    s->osc_phase = 0.0f;
    s->mod_phase = 0.0f;
    s->amp_env = 0.0f;
    s->sweep_pos = 1.0f;
    s->tone_lp.z = 0.0f;
    s->dc.x1 = 0.0f;
    s->dc.y1 = 0.0f;
}

static void lick_init(void *ptr, float sample_rate) {
    lickshot_state_t *s = (lickshot_state_t *)ptr;
    s->sample_rate = sample_rate;
    s->mode = LICK_MODE_DROP;
    s->hold = false;
    s->active_note = 60;
    s->base_freq = fulla_midi_to_hz(60.0f);
    s->velocity = 1.0f;

    s->params[LICK_PARAM_PITCH] = 0.50f;
    s->params[LICK_PARAM_DECAY] = 0.42f;
    s->params[LICK_PARAM_SPAN]  = 0.65f;
    s->params[LICK_PARAM_DRIVE] = 0.65f;
    s->params[LICK_PARAM_TONE]  = 0.52f;
    s->params[LICK_PARAM_DIRT]  = 0.30f;
    s->params[LICK_PARAM_MOD]   = 0.22f;
    s->params[LICK_PARAM_LEVEL] = 0.90f;

    fulla_lp_set_cutoff(&s->tone_lp, 1880.0f, sample_rate);
    fulla_dc_blocker_init(&s->dc, sample_rate);
    lick_reset(s);
}

static void lick_note_on(void *ptr, uint8_t midi_note, uint8_t velocity) {
    lickshot_state_t *s = (lickshot_state_t *)ptr;
    s->active_note = midi_note;
    s->base_freq = fulla_midi_to_hz((float)midi_note);
    s->velocity = fulla_clampf((float)velocity / 127.0f, 0.1f, 1.0f);
    s->amp_env = 1.0f;
    s->sweep_pos = 0.0f;
    s->osc_phase = 0.0f;
    s->mod_phase = 0.0f;
}

static void lick_note_off(void *ptr, uint8_t midi_note) {
    (void)ptr;
    (void)midi_note;
    /* One-shot laser / sound-system hit */
}

static void lick_set_mode(void *ptr, uint8_t mode) {
    lickshot_state_t *s = (lickshot_state_t *)ptr;
    if (mode < LICK_MODE_COUNT) {
        s->mode = mode;
    }
}

static void lick_set_param(void *ptr, uint8_t param_id, float norm_0_1) {
    lickshot_state_t *s = (lickshot_state_t *)ptr;
    if (param_id < FULLA_NUM_PARAMS) {
        s->params[param_id] = fulla_clampf(norm_0_1, 0.0f, 1.0f);
    }
}

static void lick_set_hold(void *ptr, bool on) {
    lickshot_state_t *s = (lickshot_state_t *)ptr;
    s->hold = on;
}

static void lick_render(void *ptr, float *out_l, float *out_r, uint32_t num_frames) {
    lickshot_state_t *s = (lickshot_state_t *)ptr;
    const float sr = s->sample_rate;

    /* Voiced 2 octaves lower for authentic Benidub Lickshot deep dub register on F3..G5 */
    const float pitch_mult = 0.25f * powf(2.0f, (s->params[LICK_PARAM_PITCH] - 0.5f) * 2.0f);
    const float span_oct = 0.5f + s->params[LICK_PARAM_SPAN] * 4.0f;

    float base_sec = 0.08f * powf(20.0f, s->params[LICK_PARAM_DECAY]);
    if (s->mode == LICK_MODE_LONG) base_sec *= 2.4f;
    if (s->mode == LICK_MODE_BOOM) base_sec *= 1.5f;

    const float sweep_inc = 1.0f / (base_sec * sr);
    const float amp_mul = expf(-2.4f / (base_sec * sr));

    const float fc = 320.0f * powf(30.0f, s->params[LICK_PARAM_TONE]);
    fulla_lp_set_cutoff(&s->tone_lp, fc, sr);

    const float drive = 1.0f + s->params[LICK_PARAM_DRIVE] * 6.5f;
    const float dirt  = s->params[LICK_PARAM_DIRT] * 0.5f;
    const float mod_amt = s->params[LICK_PARAM_MOD];
    const float mod_inc = (6.0f + mod_amt * 55.0f) / sr;
    const float level = s->params[LICK_PARAM_LEVEL] * 0.74f * s->velocity;

    for (uint32_t i = 0; i < num_frames; ++i) {
        if (s->amp_env < 1e-5f) {
            out_l[i] = 0.0f;
            out_r[i] = 0.0f;
            continue;
        }

        const float p = fulla_clampf(s->sweep_pos, 0.0f, 1.0f);
        const float inv = 1.0f - p;
        float oct_off = 0.0f;
        switch (s->mode) {
            case LICK_MODE_DROP:
                /* Snappy capacitor-discharge drop into thick low-end body */
                oct_off = span_oct * inv * inv * inv;
                break;
            case LICK_MODE_RISE:
                oct_off = span_oct * p * p - (span_oct * 0.35f);
                break;
            case LICK_MODE_BOOM:
                oct_off = (span_oct * 0.85f) * inv * inv * inv - 0.75f;
                break;
            default: /* LONG */
                oct_off = span_oct * inv * inv;
                break;
        }

        s->mod_phase += mod_inc;
        if (s->mod_phase >= 1.0f) s->mod_phase -= 1.0f;
        const float mod_val = sinf(s->mod_phase * FULLA_TWO_PI) * mod_amt * 0.6f;

        float freq = s->base_freq * pitch_mult * powf(2.0f, oct_off + mod_val);
        freq = fulla_clampf(freq, 28.0f, sr * 0.45f);

        s->osc_phase += freq / sr;
        if (s->osc_phase >= 1.0f) s->osc_phase -= 1.0f;

        /* Driven square + sine body for authentic Benidub Lickshot punch & weight */
        const float sn = sinf(s->osc_phase * FULLA_TWO_PI);
        const float sq = (s->osc_phase < 0.5f) ? 1.0f : -1.0f;
        const float shape_mix = (s->mode == LICK_MODE_BOOM) ? 0.45f : (0.70f + dirt * 0.30f);
        float sig = fulla_lerpf(sn, sq, shape_mix);

        sig = fulla_tanhf((sig + dirt * sig * sig) * drive);
        sig = fulla_lp_process(&s->tone_lp, sig);
        sig = fulla_dc_blocker_process(&s->dc, sig);

        const float sample = sig * s->amp_env * level;
        out_l[i] = sample;
        out_r[i] = sample;

        s->sweep_pos += sweep_inc;
        if (!s->hold) {
            s->amp_env *= amp_mul;
        }
    }
}

const fulla_machine_vtable_t FULLA_MACHINE_LICK = {
    .meta      = &LICK_META,
    .init      = lick_init,
    .reset     = lick_reset,
    .note_on   = lick_note_on,
    .note_off  = lick_note_off,
    .set_mode  = lick_set_mode,
    .set_param = lick_set_param,
    .set_hold  = lick_set_hold,
    .render    = lick_render
};
