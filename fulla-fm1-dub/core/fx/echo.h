#ifndef FULLA_ECHO_H
#define FULLA_ECHO_H

#include "dsp/dsp_common.h"
#include "fulla_types.h"

/* Native 24 kHz int16 stereo delay processor (TAPE, SYNC, PING PONG) */
typedef struct {
    float sample_rate;
    fulla_echo_mode_t mode;

    /* External interleaved stereo int16 delay buffer (zero malloc) */
    int16_t *buf;
    uint32_t max_frames;
    uint32_t write_idx;

    /* Parameters */
    float time_ms;       /* Delay time in ms (for TAPE / PING PONG) */
    float bpm;           /* Tempo for SYNC mode */
    uint8_t sync_div;    /* 0: 1/4, 1: 3/16 (dotted 8th), 2: 1/8, 3: 1/8T, 4: 1/16 */
    float feedback;      /* 0..1.08 (controlled dub self-oscillation above 0.95) */
    float color;         /* 0..1 loop lowpass cutoff */
    float wear;          /* 0..1 tape wow/flutter depth */
    bool freeze;         /* Lock delay tail */
    bool mono_out;       /* Fold ping-pong cleanly to mono */

    float cur_delay_frames;
    float lfo_phase;

    fulla_onepole_lp_t lp_l;
    fulla_onepole_lp_t lp_r;
    fulla_dc_blocker_t dc_l;
    fulla_dc_blocker_t dc_r;
} fulla_echo_t;

void fulla_echo_init(fulla_echo_t *e, float sample_rate, int16_t *stereo_buf, uint32_t max_frames);
void fulla_echo_clear(fulla_echo_t *e);
void fulla_echo_set_mode(fulla_echo_t *e, fulla_echo_mode_t mode);
void fulla_echo_set_time_ms(fulla_echo_t *e, float ms);
void fulla_echo_set_bpm(fulla_echo_t *e, float bpm, uint8_t sync_div);
void fulla_echo_process_block(fulla_echo_t *e, const float *in_l, const float *in_r,
                              float *wet_l, float *wet_r, uint32_t num_frames);

#endif /* FULLA_ECHO_H */
