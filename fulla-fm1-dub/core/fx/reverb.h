#ifndef FULLA_REVERB_H
#define FULLA_REVERB_H

#include "dsp/dsp_common.h"
#include "fulla_types.h"

/* Compact static delay lengths @ 24 kHz for low-SRAM dub SPRING & HALL reverb */
#define FULLA_REV_FDN_L0 899u
#define FULLA_REV_FDN_L1 1163u
#define FULLA_REV_FDN_L2 1451u
#define FULLA_REV_FDN_L3 1787u

#define FULLA_REV_AP0 113u
#define FULLA_REV_AP1 197u
#define FULLA_REV_AP2 311u

typedef struct {
    float sample_rate;
    fulla_rev_mode_t mode;

    float size; /* 0..1 */
    float damp; /* 0..1 */

    int16_t fdn0[FULLA_REV_FDN_L0];
    int16_t fdn1[FULLA_REV_FDN_L1];
    int16_t fdn2[FULLA_REV_FDN_L2];
    int16_t fdn3[FULLA_REV_FDN_L3];
    uint32_t idx0, idx1, idx2, idx3;

    int16_t ap0[FULLA_REV_AP0];
    int16_t ap1[FULLA_REV_AP1];
    int16_t ap2[FULLA_REV_AP2];
    uint32_t ap_idx0, ap_idx1, ap_idx2;

    fulla_onepole_lp_t lp0, lp1, lp2, lp3;
    fulla_dc_blocker_t dc_l, dc_r;
} fulla_reverb_t;

void fulla_reverb_init(fulla_reverb_t *r, float sample_rate);
void fulla_reverb_clear(fulla_reverb_t *r);
void fulla_reverb_set_mode(fulla_reverb_t *r, fulla_rev_mode_t mode);
void fulla_reverb_process_block(fulla_reverb_t *r, const float *in_l, const float *in_r,
                                float *wet_l, float *wet_r, uint32_t num_frames);

#endif /* FULLA_REVERB_H */
