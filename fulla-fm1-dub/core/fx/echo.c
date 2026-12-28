#include "fx/echo.h"
#include <string.h>

static float read_interp_i16(const int16_t *buf, uint32_t max_frames, float read_pos, uint32_t ch) {
    while (read_pos < 0.0f) read_pos += (float)max_frames;
    while (read_pos >= (float)max_frames) read_pos -= (float)max_frames;

    uint32_t i0 = (uint32_t)read_pos;
    uint32_t i1 = i0 + 1u;
    if (i1 >= max_frames) i1 = 0u;
    float frac = read_pos - (float)i0;

    float s0 = fulla_i16_to_f32(buf[i0 * 2u + ch]);
    float s1 = fulla_i16_to_f32(buf[i1 * 2u + ch]);
    return s0 + (s1 - s0) * frac;
}

static float sync_div_to_beats(uint8_t div) {
    switch (div) {
        case 0:  return 1.0f;         /* 1/4 */
        case 1:  return 0.75f;        /* Dotted 1/8 (classic dub) */
        case 2:  return 0.5f;         /* 1/8 */
        case 3:  return 1.0f / 3.0f;  /* 1/8 triplet */
        default: return 0.25f;        /* 1/16 */
    }
}

void fulla_echo_init(fulla_echo_t *e, float sample_rate, int16_t *stereo_buf, uint32_t max_frames) {
    e->sample_rate = sample_rate;
    e->mode = ECHO_TAPE;
    e->buf = stereo_buf;
    e->max_frames = max_frames;
    e->write_idx = 0;

    e->time_ms = 375.0f; /* classic dub dotted 8th @ 120 BPM */
    e->bpm = 120.0f;
    e->sync_div = 1;
    e->feedback = 0.62f;
    e->color = 0.58f;
    e->wear = 0.22f;
    e->freeze = false;
    e->mono_out = false;

    e->cur_delay_frames = fulla_clampf((e->time_ms * 0.001f) * sample_rate, 64.0f, (float)(max_frames - 4u));
    e->lfo_phase = 0.0f;

    fulla_lp_set_cutoff(&e->lp_l, 2800.0f, sample_rate);
    fulla_lp_set_cutoff(&e->lp_r, 2800.0f, sample_rate);
    fulla_dc_blocker_init(&e->dc_l, sample_rate);
    fulla_dc_blocker_init(&e->dc_r, sample_rate);

    fulla_echo_clear(e);
}

void fulla_echo_clear(fulla_echo_t *e) {
    if (e->buf && e->max_frames > 0) {
        memset(e->buf, 0, e->max_frames * 2u * sizeof(int16_t));
    }
    e->write_idx = 0;
    e->lp_l.z = e->lp_r.z = 0.0f;
    e->dc_l.x1 = e->dc_l.y1 = 0.0f;
    e->dc_r.x1 = e->dc_r.y1 = 0.0f;
}

void fulla_echo_set_mode(fulla_echo_t *e, fulla_echo_mode_t mode) {
    if (mode < ECHO_MODE_COUNT) {
        e->mode = mode;
    }
}

void fulla_echo_set_time_ms(fulla_echo_t *e, float ms) {
    e->time_ms = fulla_clampf(ms, 20.0f, 2000.0f);
}

void fulla_echo_set_bpm(fulla_echo_t *e, float bpm, uint8_t sync_div) {
    e->bpm = fulla_clampf(bpm, 40.0f, 220.0f);
    e->sync_div = sync_div;
}

void fulla_echo_process_block(fulla_echo_t *e, const float *in_l, const float *in_r,
                              float *wet_l, float *wet_r, uint32_t num_frames) {
    if (!e->buf || e->max_frames < 16u) {
        for (uint32_t i = 0; i < num_frames; ++i) {
            wet_l[i] = 0.0f;
            wet_r[i] = 0.0f;
        }
        return;
    }

    const float sr = e->sample_rate;
    float target_ms = e->time_ms;
    if (e->mode == ECHO_SYNC) {
        float beat_ms = 60000.0f / fulla_clampf(e->bpm, 40.0f, 220.0f);
        target_ms = beat_ms * sync_div_to_beats(e->sync_div);
    }
    const float target_frames = fulla_clampf(target_ms * 0.001f * sr, 32.0f, (float)(e->max_frames - 4u));

    /* Loop filter cutoff: 450 Hz (dark dub tape) .. 9000 Hz */
    const float lp_fc = 450.0f * powf(20.0f, fulla_clampf(e->color, 0.0f, 1.0f));
    fulla_lp_set_cutoff(&e->lp_l, lp_fc, sr);
    fulla_lp_set_cutoff(&e->lp_r, lp_fc, sr);

    const float fb = e->freeze ? 1.0f : fulla_clampf(e->feedback, 0.0f, 1.08f);
    const float wear_depth = (e->mode == ECHO_TAPE) ? (e->wear * 42.0f) : 0.0f;
    const float lfo_inc = 0.85f / sr;

    for (uint32_t i = 0; i < num_frames; ++i) {
        /* Smooth delay time glide for authentic tape pitch warp */
        e->cur_delay_frames += 0.0015f * (target_frames - e->cur_delay_frames);

        e->lfo_phase += lfo_inc;
        if (e->lfo_phase >= 1.0f) e->lfo_phase -= 1.0f;
        const float wow = sinf(e->lfo_phase * FULLA_TWO_PI) * wear_depth;

        const float read_pos = (float)e->write_idx - (e->cur_delay_frames + wow);
        float dl = read_interp_i16(e->buf, e->max_frames, read_pos, 0);
        float dr = read_interp_i16(e->buf, e->max_frames, read_pos, 1);

        dl = fulla_dc_blocker_process(&e->dc_l, fulla_lp_process(&e->lp_l, dl));
        dr = fulla_dc_blocker_process(&e->dc_r, fulla_lp_process(&e->lp_r, dr));

        float out_l = dl;
        float out_r = dr;
        if (e->mono_out) {
            float m = 0.5f * (out_l + out_r);
            out_l = m;
            out_r = m;
        }
        wet_l[i] = out_l;
        wet_r[i] = out_r;

        float next_l, next_r;
        if (e->freeze) {
            next_l = dl;
            next_r = dr;
        } else if (e->mode == ECHO_PING_PONG) {
            float mono_in = 0.5f * (in_l[i] + in_r[i]);
            next_l = fulla_tanhf(mono_in + dr * fb);
            next_r = fulla_tanhf(dl * fb);
        } else {
            next_l = fulla_tanhf(in_l[i] + dl * fb);
            next_r = fulla_tanhf(in_r[i] + dr * fb);
        }

        e->buf[e->write_idx * 2u]      = fulla_f32_to_i16(next_l);
        e->buf[e->write_idx * 2u + 1u] = fulla_f32_to_i16(next_r);

        e->write_idx++;
        if (e->write_idx >= e->max_frames) e->write_idx = 0;
    }
}
