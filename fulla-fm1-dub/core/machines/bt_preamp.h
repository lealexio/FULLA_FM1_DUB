#ifndef FULLA_BT_PREAMP_H
#define FULLA_BT_PREAMP_H

#include "dsp/dsp_common.h"
#include "machines/machine_api.h"

typedef enum {
    PRE_MODE_FLAT = 0,
    PRE_MODE_ISOLATOR,
    PRE_MODE_DUB_CUT,
    PRE_MODE_COUNT
} pre_mode_t;

typedef enum {
    PRE_PARAM_SUB = 0,
    PRE_PARAM_BASS,
    PRE_PARAM_MID,
    PRE_PARAM_TOP,
    PRE_PARAM_PHONE_VOL,
    PRE_PARAM_ECHO_SEND,
    PRE_PARAM_REV_SEND,
    PRE_PARAM_MASTER
} pre_param_t;

typedef struct {
    float sample_rate;
    uint8_t mode;
    float params[FULLA_NUM_PARAMS];

    /* Crossover filter states (L and R) */
    fulla_onepole_lp_t lp90_l,   lp90_r;
    fulla_onepole_lp_t lp280_l,  lp280_r;
    fulla_onepole_lp_t lp3200_l, lp3200_r;

    /* Momentary mute / dub-cut mask (bits 0..3: SUB, BASS, MID, TOP) */
    uint8_t kill_mask;

    /* Optional external stereo input buffer for current block */
    const float *in_l;
    const float *in_r;

    fulla_dc_blocker_t dc_l, dc_r;
} bt_preamp_state_t;

extern const fulla_machine_vtable_t FULLA_MACHINE_PRE;

/* Provide stereo audio block from BT A2DP ring buffer (or simulator input) */
void bt_preamp_set_input(bt_preamp_state_t *s, const float *in_l, const float *in_r);

/* Toggle momentary kill mask (bit 0: SUB, 1: BASS, 2: MID, 3: TOP) */
void bt_preamp_set_kill_mask(bt_preamp_state_t *s, uint8_t mask);

/* Compute current band gain from knob [0..1]: 0 = full kill (-inf), 0.5 = 0 dB, 1.0 = +12 dB */
float bt_preamp_iso_gain(float knob_0_1);

#endif /* FULLA_BT_PREAMP_H */
