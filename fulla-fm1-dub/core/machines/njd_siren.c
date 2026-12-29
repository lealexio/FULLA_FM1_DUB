#include "machines/njd_siren.h"

static const fulla_machine_meta_t NJD_META = {
    .short_name = "NJD",
    .long_name  = "NJD SIREN",
    .mode_names = { "CLASSIC", "DEEP", "HIGH ALARM", "GLIDER" },
    .mode_count = NJD_MODE_COUNT,
    .knob_labels = {
        "PITCH", "SPEED", "SPAN", "TONE",
        "DRIVE", "DIRT",  "SHAPE", "LEVEL"
    }
};

static float lfo_value(float phase, uint8_t shape_idx) {
    /* 0: triangle, 1: square, 2: ramp up, 3: ramp down */
    switch (shape_idx & 3u) {
        case 0:
            return (phase < 0.5f) ? (phase * 4.0f - 1.0f) : (3.0f - phase * 4.0f);
        case 1:
            return (phase < 0.5f) ? 1.0f : -1.0f;
        case 2:
            return phase * 2.0f - 1.0f;
        default:
            return 1.0f - phase * 2.0f;
    }
}

static void njd_reset(void *ptr) {
    njd_siren_state_t *s = (njd_siren_state_t *)ptr;
    s->gate = false;
    s->osc_phase = 0.0f;
    s->lfo_phase = 0.0f;
    s->env = 0.0f;
    s->tone_lp.z = 0.0f;
    s->dc.x1 = 0.0f;
    s->dc.y1 = 0.0f;
}

static void njd_init(void *ptr, float sample_rate) {
    njd_siren_state_t *s = (njd_siren_state_t *)ptr;
    s->sample_rate = sample_rate;
    s->mode = NJD_MODE_CLASSIC;
    s->active_note = 60;
    s->hold = false;

    s->params[NJD_PARAM_PITCH]     = 0.50f;
    s->params[NJD_PARAM_SPEED]     = 0.42f;
    s->params[NJD_PARAM_SPAN]      = 0.65f;
    s->params[NJD_PARAM_TONE]      = 0.72f;
    s->params[NJD_PARAM_DRIVE]     = 0.35f;
    s->params[NJD_PARAM_DIRT]      = 0.15f;
    s->params[NJD_PARAM_LFO_SHAPE] = 0.00f;
    s->params[NJD_PARAM_LEVEL]     = 0.80f;

    s->current_freq = fulla_midi_to_hz(60.0f);
    s->target_freq  = s->current_freq;

    fulla_dc_blocker_init(&s->dc, sample_rate);
    fulla_lp_set_cutoff(&s->tone_lp, 3200.0f, sample_rate);
    njd_reset(s);
}

static void njd_note_on(void *ptr, uint8_t midi_note, uint8_t velocity) {
    (void)velocity;
    njd_siren_state_t *s = (njd_siren_state_t *)ptr;
    s->active_note = midi_note;
    s->target_freq = fulla_midi_to_hz((float)midi_note);
    if (s->mode != NJD_MODE_GLIDER) {
        s->current_freq = s->target_freq;
    }
    s->gate = true;
}

static void njd_note_off(void *ptr, uint8_t midi_note) {
    njd_siren_state_t *s = (njd_siren_state_t *)ptr;
    if (!s->hold && midi_note == s->active_note) {
        s->gate = false;
    }
}

static void njd_set_mode(void *ptr, uint8_t mode) {
    njd_siren_state_t *s = (njd_siren_state_t *)ptr;
    if (mode < NJD_MODE_COUNT) {
        s->mode = mode;
    }
}

static void njd_set_param(void *ptr, uint8_t param_id, float norm_0_1) {
    njd_siren_state_t *s = (njd_siren_state_t *)ptr;
    if (param_id < FULLA_NUM_PARAMS) {
        s->params[param_id] = fulla_clampf(norm_0_1, 0.0f, 1.0f);
    }
}

static void njd_set_hold(void *ptr, bool on) {
    njd_siren_state_t *s = (njd_siren_state_t *)ptr;
    s->hold = on;
    if (on) {
        s->gate = true;
    }
}

static void njd_render(void *ptr, float *out_l, float *out_r, uint32_t num_frames) {
    njd_siren_state_t *s = (njd_siren_state_t *)ptr;
    const float sr = s->sample_rate;

    /* Base tuning offset from PITCH knob (+/- 12 semitones) */
    const float pitch_semi = (s->params[NJD_PARAM_PITCH] - 0.5f) * 24.0f;
    const float mode_oct = (s->mode == NJD_MODE_DEEP) ? -12.0f
                         : (s->mode == NJD_MODE_HIGH_ALARM) ? 12.0f : 0.0f;
    const float pitch_mult = powf(2.0f, (pitch_semi + mode_oct) / 12.0f);

    /* Exponential LFO rate: 0.3 Hz .. 18 Hz */
    const float lfo_hz = 0.3f * powf(60.0f, s->params[NJD_PARAM_SPEED]);
    const float lfo_inc = lfo_hz / sr;
    const float span_oct = s->params[NJD_PARAM_SPAN] * 2.0f;
    const uint8_t shape = (uint8_t)(s->params[NJD_PARAM_LFO_SHAPE] * 3.99f);

    /* Tone filter cutoff: 350 Hz .. 9500 Hz */
    const float fc = 350.0f * powf(27.0f, s->params[NJD_PARAM_TONE]);
    fulla_lp_set_cutoff(&s->tone_lp, fc, sr);

    const float drive = 1.0f + s->params[NJD_PARAM_DRIVE] * 6.0f;
    const float dirt  = s->params[NJD_PARAM_DIRT] * 0.45f;
    const float level = s->params[NJD_PARAM_LEVEL] * 0.70f;
    const float glide_coeff = (s->mode == NJD_MODE_GLIDER)
                            ? (1.0f - expf(-1.0f / (0.12f * sr))) /* ~360 ms 95% glide */
                            : 0.08f;

    for (uint32_t i = 0; i < num_frames; ++i) {
        const float target_env = (s->gate || s->hold) ? 1.0f : 0.0f;
        const float env_coeff = (target_env > s->env) ? 0.03f : 0.003f;
        s->env += env_coeff * (target_env - s->env);

        s->current_freq += glide_coeff * (s->target_freq - s->current_freq);

        s->lfo_phase += lfo_inc;
        if (s->lfo_phase >= 1.0f) s->lfo_phase -= 1.0f;

        const float mod = lfo_value(s->lfo_phase, shape);
        float freq = s->current_freq * pitch_mult * powf(2.0f, mod * span_oct * 0.5f);
        freq = fulla_clampf(freq, 25.0f, sr * 0.45f);

        s->osc_phase += freq / sr;
        if (s->osc_phase >= 1.0f) s->osc_phase -= 1.0f;

        /* Blend square + sine for classic dub siren weight */
        const float sq = (s->osc_phase < 0.5f) ? 1.0f : -1.0f;
        const float sn = sinf(s->osc_phase * FULLA_TWO_PI);
        float sig = fulla_lerpf(sn, sq, 0.55f + dirt * 0.45f);

        /* Soft asymmetric drive + tone filter + DC block */
        sig = fulla_tanhf((sig + dirt * sig * sig) * drive);
        sig = fulla_lp_process(&s->tone_lp, sig);
        sig = fulla_dc_blocker_process(&s->dc, sig);

        const float sample = sig * s->env * level;
        out_l[i] = sample;
        out_r[i] = sample;
    }
}

const fulla_machine_vtable_t FULLA_MACHINE_NJD = {
    .meta      = &NJD_META,
    .init      = njd_init,
    .reset     = njd_reset,
    .note_on   = njd_note_on,
    .note_off  = njd_note_off,
    .set_mode  = njd_set_mode,
    .set_param = njd_set_param,
    .set_hold  = njd_set_hold,
    .render    = njd_render
};
