#ifndef FULLA_LICKSHOT_H
#define FULLA_LICKSHOT_H

#include "dsp/dsp_common.h"
#include "machines/machine_api.h"

typedef enum {
    LICK_MODE_DROP = 0,
    LICK_MODE_RISE,
    LICK_MODE_BOOM,
    LICK_MODE_LONG,
    LICK_MODE_COUNT
} lick_mode_t;

typedef enum {
    LICK_PARAM_PITCH = 0,
    LICK_PARAM_DECAY,
    LICK_PARAM_SPAN,
    LICK_PARAM_DRIVE,
    LICK_PARAM_TONE,
    LICK_PARAM_DIRT,
    LICK_PARAM_MOD,
    LICK_PARAM_LEVEL
} lick_param_t;

typedef struct {
    float sample_rate;
    uint8_t mode;
    float params[FULLA_NUM_PARAMS];

    bool hold;
    uint8_t active_note;
    float base_freq;
    float velocity;

    float osc_phase;
    float mod_phase;
    float amp_env;
    float sweep_pos; /* 0 -> 1 progress over shot */

    fulla_onepole_lp_t tone_lp;
    fulla_dc_blocker_t dc;
} lickshot_state_t;

extern const fulla_machine_vtable_t FULLA_MACHINE_LICK;

#endif /* FULLA_LICKSHOT_H */
