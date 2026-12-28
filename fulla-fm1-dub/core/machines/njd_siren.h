#ifndef FULLA_NJD_SIREN_H
#define FULLA_NJD_SIREN_H

#include "dsp/dsp_common.h"
#include "machines/machine_api.h"

typedef enum {
    NJD_MODE_CLASSIC = 0,
    NJD_MODE_DEEP,
    NJD_MODE_HIGH_ALARM,
    NJD_MODE_GLIDER,
    NJD_MODE_COUNT
} njd_mode_t;

typedef enum {
    NJD_PARAM_PITCH = 0,
    NJD_PARAM_SPEED,
    NJD_PARAM_SPAN,
    NJD_PARAM_TONE,
    NJD_PARAM_DRIVE,
    NJD_PARAM_DIRT,
    NJD_PARAM_LFO_SHAPE,
    NJD_PARAM_LEVEL
} njd_param_t;

typedef struct {
    float sample_rate;
    uint8_t mode;
    float params[FULLA_NUM_PARAMS];

    bool gate;
    bool hold;
    uint8_t active_note;

    float osc_phase;
    float lfo_phase;
    float env;
    float current_freq;
    float target_freq;

    fulla_onepole_lp_t tone_lp;
    fulla_dc_blocker_t dc;
} njd_siren_state_t;

extern const fulla_machine_vtable_t FULLA_MACHINE_NJD;

#endif /* FULLA_NJD_SIREN_H */
