#ifndef FULLA_SYNARE_H
#define FULLA_SYNARE_H

#include "dsp/dsp_common.h"
#include "machines/machine_api.h"

typedef enum {
    SYN_MODE_DRUM = 0,
    SYN_MODE_UFO,
    SYN_MODE_SNARE,
    SYN_MODE_NOISE,
    SYN_MODE_COUNT
} syn_mode_t;

typedef enum {
    SYN_PARAM_TUNE = 0,
    SYN_PARAM_SWEEP,
    SYN_PARAM_DECAY,
    SYN_PARAM_MOD,
    SYN_PARAM_NOISE,
    SYN_PARAM_TONE,
    SYN_PARAM_DRIVE,
    SYN_PARAM_LEVEL
} syn_param_t;

typedef struct {
    float sample_rate;
    uint8_t mode;
    float params[FULLA_NUM_PARAMS];

    bool hold;
    uint8_t active_note;
    float note_freq;
    float velocity;

    float osc_phase;
    float lfo_phase;
    float amp_env;
    float pitch_env;

    fulla_rng_t rng;
    fulla_onepole_lp_t tone_lp;
    fulla_onepole_hp_t noise_hp;
    fulla_dc_blocker_t dc;
} synare_state_t;

extern const fulla_machine_vtable_t FULLA_MACHINE_SYN;

#endif /* FULLA_SYNARE_H */
