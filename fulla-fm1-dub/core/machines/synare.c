#include "machines/synare.h"

static const fulla_machine_meta_t SYN_META = {
    .short_name = "SYN",
    .long_name  = "SYNARE",
    .mode_names = { "SYN DRUM", "UFO", "SYN SNARE", "NOISE" },
    .mode_count = SYN_MODE_COUNT,
    .knob_labels = {
        "TUNE",  "SWEEP", "DECAY", "MOD",
        "NOISE", "TONE",  "DRIVE", "LEVEL"
    }
};

static void syn_reset(void *ptr) {
    synare_state_t *s = (synare_state_t *)ptr;
    s->osc_phase = 0.0f;
    s->lfo_phase = 0.0f;
    s->amp_env = 0.0f;
    s->pitch_env = 0.0f;
    s->tone_lp.z = 0.0f;
    s->noise_hp.x1 = 0.0f;
    s->noise_hp.y1 = 0.0f;
    s->dc.x1 = 0.0f;
    s->dc.y1 = 0.0f;
}

static void syn_init(void *ptr, float sample_rate) {
    synare_state_t *s = (synare_state_t *)ptr;
    s->sample_rate = sample_rate;
    s->mode = SYN_MODE_DRUM;
    s->hold = false;
    s->active_note = 48; /* C3 */
    s->note_freq = fulla_midi_to_hz(48.0f);
    s->velocity = 1.0f;

    s->params[SYN_PARAM_TUNE]  = 0.45f;
    s->params[SYN_PARAM_SWEEP] = 0.68f;
    s->params[SYN_PARAM_DECAY] = 0.50f;
    s->params[SYN_PARAM_MOD]   = 0.30f;
    s->params[SYN_PARAM_NOISE] = 0.25f;
    s->params[SYN_PARAM_TONE]  = 0.72f;
    s->params[SYN_PARAM_DRIVE] = 0.35f;
    s->params[SYN_PARAM_LEVEL] = 0.85f;

    fulla_rng_seed(&s->rng, 0x594E4152u);
    fulla_lp_set_cutoff(&s->tone_lp, 4200.0f, sample_rate);
    fulla_hp_set_cutoff(&s->noise_hp, 900.0f, sample_rate);
    fulla_dc_blocker_init(&s->dc, sample_rate);
    syn_reset(s);
}

static void syn_note_on(void *ptr, uint8_t midi_note, uint8_t velocity) {
    synare_state_t *s = (synare_state_t *)ptr;
    s->active_note = midi_note;
    s->note_freq = fulla_midi_to_hz((float)midi_note);
    s->velocity = fulla_clampf((float)velocity / 127.0f, 0.1f, 1.0f);
    s->amp_env = 1.0f;
    s->pitch_env = 1.0f;
    s->osc_phase = 0.0f;
}

static void syn_note_off(void *ptr, uint8_t midi_note) {
    (void)ptr;
    (void)midi_note;
    /* One-shot percussion decay; hold keeps UFO/drone running */
}

static void syn_set_mode(void *ptr, uint8_t mode) {
    synare_state_t *s = (synare_state_t *)ptr;
    if (mode < SYN_MODE_COUNT) {
        s->mode = mode;
    }
}

static void syn_set_param(void *ptr, uint8_t param_id, float norm_0_1) {
    synare_state_t *s = (synare_state_t *)ptr;
    if (param_id < FULLA_NUM_PARAMS) {
        s->params[param_id] = fulla_clampf(norm_0_1, 0.0f, 1.0f);
    }
}

static void syn_set_hold(void *ptr, bool on) {
    synare_state_t *s = (synare_state_t *)ptr;
    s->hold = on;
    if (on && s->amp_env < 0.5f) {
        s->amp_env = 1.0f;
        s->pitch_env = 1.0f;
    }
}

static void syn_render(void *ptr, float *out_l, float *out_r, uint32_t num_frames) {
    synare_state_t *s = (synare_state_t *)ptr;
    const float sr = s->sample_rate;

    /* TUNE knob: +/- 12 semitones around MIDI key */
    const float tune_mult = powf(2.0f, (s->params[SYN_PARAM_TUNE] - 0.5f) * 2.0f);
    const float sweep_oct = s->params[SYN_PARAM_SWEEP] * 3.5f;

    /* Exponential decay times: amp 40 ms .. 1.8 s, pitch 25 ms .. 0.6 s */
    const float amp_sec = 0.04f * powf(45.0f, s->params[SYN_PARAM_DECAY]);
    const float pitch_sec = 0.025f * powf(24.0f, s->params[SYN_PARAM_DECAY] * 0.7f);
    const float amp_mul = expf(-1.0f / (amp_sec * sr));
    const float pitch_mul = expf(-1.0f / (pitch_sec * sr));

    /* LFO rate for UFO / snare buzz mod: 1.5 Hz .. 28 Hz */
    const float mod_amt = s->params[SYN_PARAM_MOD];
    const float lfo_inc = (1.5f + mod_amt * 26.5f) / sr;

    float noise_mix = s->params[SYN_PARAM_NOISE];
    if (s->mode == SYN_MODE_SNARE) noise_mix = fulla_clampf(noise_mix + 0.45f, 0.0f, 1.0f);
    if (s->mode == SYN_MODE_NOISE) noise_mix = 1.0f;

    const float fc = 280.0f * powf(32.0f, s->params[SYN_PARAM_TONE]);
    fulla_lp_set_cutoff(&s->tone_lp, fc, sr);

    const float drive = 1.0f + s->params[SYN_PARAM_DRIVE] * 5.0f;
    const float level = s->params[SYN_PARAM_LEVEL] * 0.75f * s->velocity;

    for (uint32_t i = 0; i < num_frames; ++i) {
        s->lfo_phase += lfo_inc;
        if (s->lfo_phase >= 1.0f) s->lfo_phase -= 1.0f;

        const float lfo = sinf(s->lfo_phase * FULLA_TWO_PI);
        float pitch_mod = s->pitch_env * sweep_oct;
        if (s->mode == SYN_MODE_UFO) {
            pitch_mod += lfo * mod_amt * 1.5f;
        } else {
            pitch_mod += lfo * mod_amt * 0.25f * s->amp_env;
        }

        float freq = s->note_freq * tune_mult * powf(2.0f, pitch_mod);
        freq = fulla_clampf(freq, 28.0f, sr * 0.45f);

        s->osc_phase += freq / sr;
        if (s->osc_phase >= 1.0f) s->osc_phase -= 1.0f;

        const float tone = sinf(s->osc_phase * FULLA_TWO_PI);
        const float noise = fulla_hp_process(&s->noise_hp, fulla_rng_next_f(&s->rng));

        float sig = fulla_lerpf(tone, noise, noise_mix);
        sig = fulla_tanhf(sig * drive);
        sig = fulla_lp_process(&s->tone_lp, sig);
        sig = fulla_dc_blocker_process(&s->dc, sig);

        const float sample = sig * s->amp_env * level;
        out_l[i] = sample;
        out_r[i] = sample;

        if (!s->hold || s->mode != SYN_MODE_UFO) {
            s->amp_env *= amp_mul;
        }
        s->pitch_env *= pitch_mul;
        if (s->amp_env < 1e-5f) s->amp_env = 0.0f;
    }
}

const fulla_machine_vtable_t FULLA_MACHINE_SYN = {
    .meta      = &SYN_META,
    .init      = syn_init,
    .reset     = syn_reset,
    .note_on   = syn_note_on,
    .note_off  = syn_note_off,
    .set_mode  = syn_set_mode,
    .set_param = syn_set_param,
    .set_hold  = syn_set_hold,
    .render    = syn_render
};
