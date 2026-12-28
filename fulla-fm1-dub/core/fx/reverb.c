#include "fx/reverb.h"
#include <string.h>

static float allpass_process(int16_t *buf, uint32_t len, uint32_t *idx, float x, float g) {
    uint32_t i = *idx;
    float d = fulla_i16_to_f32(buf[i]);
    float v = x + g * d;
    buf[i] = fulla_f32_to_i16(v);
    i++;
    if (i >= len) i = 0;
    *idx = i;
    return d - g * v;
}

void fulla_reverb_init(fulla_reverb_t *r, float sample_rate) {
    r->sample_rate = sample_rate;
    r->mode = REV_SPRING;
    r->size = 0.65f;
    r->damp = 0.45f;

    fulla_lp_set_cutoff(&r->lp0, 3200.0f, sample_rate);
    fulla_lp_set_cutoff(&r->lp1, 3200.0f, sample_rate);
    fulla_lp_set_cutoff(&r->lp2, 3200.0f, sample_rate);
    fulla_lp_set_cutoff(&r->lp3, 3200.0f, sample_rate);
    fulla_dc_blocker_init(&r->dc_l, sample_rate);
    fulla_dc_blocker_init(&r->dc_r, sample_rate);

    fulla_reverb_clear(r);
}

void fulla_reverb_clear(fulla_reverb_t *r) {
    memset(r->fdn0, 0, sizeof(r->fdn0));
    memset(r->fdn1, 0, sizeof(r->fdn1));
    memset(r->fdn2, 0, sizeof(r->fdn2));
    memset(r->fdn3, 0, sizeof(r->fdn3));
    memset(r->ap0, 0, sizeof(r->ap0));
    memset(r->ap1, 0, sizeof(r->ap1));
    memset(r->ap2, 0, sizeof(r->ap2));
    r->idx0 = r->idx1 = r->idx2 = r->idx3 = 0;
    r->ap_idx0 = r->ap_idx1 = r->ap_idx2 = 0;
    r->lp0.z = r->lp1.z = r->lp2.z = r->lp3.z = 0.0f;
    r->dc_l.x1 = r->dc_l.y1 = 0.0f;
    r->dc_r.x1 = r->dc_r.y1 = 0.0f;
}

void fulla_reverb_set_mode(fulla_reverb_t *r, fulla_rev_mode_t mode) {
    if (mode < REV_MODE_COUNT) {
        r->mode = mode;
    }
}

void fulla_reverb_process_block(fulla_reverb_t *r, const float *in_l, const float *in_r,
                                float *wet_l, float *wet_r, uint32_t num_frames) {
    const float sr = r->sample_rate;
    const float fb = (r->mode == REV_SPRING)
        ? (0.58f + fulla_clampf(r->size, 0.0f, 1.0f) * 0.34f)
        : (0.64f + fulla_clampf(r->size, 0.0f, 1.0f) * 0.30f);

    const float damp_fc = 6500.0f * powf(0.12f, fulla_clampf(r->damp, 0.0f, 1.0f));
    fulla_lp_set_cutoff(&r->lp0, damp_fc, sr);
    fulla_lp_set_cutoff(&r->lp1, damp_fc, sr);
    fulla_lp_set_cutoff(&r->lp2, damp_fc, sr);
    fulla_lp_set_cutoff(&r->lp3, damp_fc, sr);

    const float ap_g = (r->mode == REV_SPRING) ? 0.68f : 0.45f;

    for (uint32_t i = 0; i < num_frames; ++i) {
        float x = 0.5f * (in_l[i] + in_r[i]);

        /* Dispersive allpass chain creates metallic dub spring boing */
        x = allpass_process(r->ap0, FULLA_REV_AP0, &r->ap_idx0, x, ap_g);
        x = allpass_process(r->ap1, FULLA_REV_AP1, &r->ap_idx1, x, ap_g);
        if (r->mode == REV_SPRING) {
            x = allpass_process(r->ap2, FULLA_REV_AP2, &r->ap_idx2, x, 0.58f);
        }

        /* 4-line Hadamard FDN tank */
        float y0 = fulla_lp_process(&r->lp0, fulla_i16_to_f32(r->fdn0[r->idx0]));
        float y1 = fulla_lp_process(&r->lp1, fulla_i16_to_f32(r->fdn1[r->idx1]));
        float y2 = fulla_lp_process(&r->lp2, fulla_i16_to_f32(r->fdn2[r->idx2]));
        float y3 = fulla_lp_process(&r->lp3, fulla_i16_to_f32(r->fdn3[r->idx3]));

        float s0 = y0 + y1 + y2 + y3;
        float s1 = y0 - y1 + y2 - y3;
        float s2 = y0 + y1 - y2 - y3;
        float s3 = y0 - y1 - y2 + y3;

        const float norm = 0.5f * fb;
        r->fdn0[r->idx0] = fulla_f32_to_i16(fulla_tanhf(x + s0 * norm));
        r->fdn1[r->idx1] = fulla_f32_to_i16(fulla_tanhf(x * 0.8f + s1 * norm));
        r->fdn2[r->idx2] = fulla_f32_to_i16(fulla_tanhf(x * -0.7f + s2 * norm));
        r->fdn3[r->idx3] = fulla_f32_to_i16(fulla_tanhf(x * 0.6f + s3 * norm));

        if (++r->idx0 >= FULLA_REV_FDN_L0) r->idx0 = 0;
        if (++r->idx1 >= FULLA_REV_FDN_L1) r->idx1 = 0;
        if (++r->idx2 >= FULLA_REV_FDN_L2) r->idx2 = 0;
        if (++r->idx3 >= FULLA_REV_FDN_L3) r->idx3 = 0;

        float l = fulla_dc_blocker_process(&r->dc_l, (y0 + y2) * 0.5f);
        float rr = fulla_dc_blocker_process(&r->dc_r, (y1 + y3) * 0.5f);
        wet_l[i] = l;
        wet_r[i] = rr;
    }
}
