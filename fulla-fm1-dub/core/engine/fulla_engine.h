#ifndef FULLA_ENGINE_H
#define FULLA_ENGINE_H

#include "fulla_types.h"
#include "fx/echo.h"
#include "fx/reverb.h"
#include "machines/bt_preamp.h"
#include "machines/lickshot.h"
#include "machines/machine_api.h"
#include "machines/njd_siren.h"
#include "machines/synare.h"
#include "seq/seq.h"

#define FULLA_SCOPE_SAMPLES 96u
#define FULLA_SCOPE_RING    384u /* 16 ms circular history @ 24 kHz */

typedef struct {
    uint8_t  machine_id;
    uint8_t  machine_mode;
    uint8_t  preset_index;
    uint8_t  shift_page;      /* 0: page 1 knobs, 1: SHIFT page 2 knobs */
    uint8_t  fx_page;         /* 1: KNOB 1..4 mapped to ECHO/REVERB */
    float    bpm;
    bool     bt_connected;
    bool     dry_only;
    bool     clip_flag;
    bool     hold;
    bool     freeze;
    bool     echo_throw;
    bool     rev_throw;
    bool     mono_out;
    uint8_t  arp_mode;
    bool     seq_playing;
    bool     seq_recording;
    uint8_t  battery_pct;

    const char *machine_short;
    const char *mode_name;
    const char *knob_labels[4];
    float    knob_values[4];

    fulla_echo_mode_t echo_mode;
    float    echo_time_ms;
    float    echo_feedback;
    float    echo_send;
    fulla_rev_mode_t rev_mode;
    float    rev_send;
    float    rev_size;

    float    vu_l;
    float    vu_r;
    float    anim_phase;      /* 0..1 continuous animation phase */
    float    scope[FULLA_SCOPE_SAMPLES];
    float    iso_bands[4];    /* SUB, BASS, MID, TOP normalized levels/gains */

    /* Optional knob-turn overlay */
    int8_t   popup_knob;      /* -1 if hidden, 0..3 if active */
    char     popup_label[12];
    float    popup_value;

    /* Optional hardware bring-up diagnostic line (NULL in normal mode) */
    const char *diag_text;
    /* Optional top-bar live value readout (drawn next to battery icon) */
    const char *top_popup;
} fulla_ui_snapshot_t;

typedef struct {
    float sample_rate;
    fulla_machine_id_t active_machine;

    njd_siren_state_t  njd;
    synare_state_t     syn;
    lickshot_state_t   lick;
    bt_preamp_state_t  pre;

    fulla_seq_t        seq;
    fulla_echo_t       echo;
    fulla_reverb_t     rev;

    /* FX send / mix / safety */
    float echo_send;
    float rev_send;
    float echo_to_rev;
    float master_gain;
    bool  echo_throw;   /* momentary ECHO! dub throw */
    bool  bt_echo_throw;/* momentary ENV button BT->Echo dub throw */
    bool  bt_audio_active;/* true when BT PCM stream is supplying PRE input */
    bool  rev_throw;    /* momentary REV! dub throw */
    bool  mono_out;
    bool  hold;
    bool  shift_page;
    bool  fx_page;
    bool  dry_only;
    uint8_t preset_index;

    /* Per-machine rapid-fire repeat trigger (0=1-SHOT, 1=4Hz, 2=8Hz, 3=12Hz, 4=18Hz) */
    uint8_t  repeat_mode[MACHINE_COUNT];
    bool     rpt_key_held;
    bool     rpt_gate_on;
    uint8_t  rpt_note;
    uint8_t  rpt_vel;
    uint32_t rpt_counter;

    /* Diagnostics & UI snapshot data */
    float vu_l;
    float vu_r;
    uint32_t clips;
    float anim_phase;
    float scope_ring[FULLA_SCOPE_RING];
    volatile uint32_t scope_wr;
    bool  bt_connected;
    uint8_t battery_pct;

    /* Scratch block buffers (zero malloc on audio thread) */
    float scratch_dry_l[FULLA_BLOCK_SIZE];
    float scratch_dry_r[FULLA_BLOCK_SIZE];
    float scratch_ei_l[FULLA_BLOCK_SIZE];
    float scratch_ei_r[FULLA_BLOCK_SIZE];
    float scratch_ew_l[FULLA_BLOCK_SIZE];
    float scratch_ew_r[FULLA_BLOCK_SIZE];
    float scratch_ri_l[FULLA_BLOCK_SIZE];
    float scratch_ri_r[FULLA_BLOCK_SIZE];
    float scratch_rw_l[FULLA_BLOCK_SIZE];
    float scratch_rw_r[FULLA_BLOCK_SIZE];
    float scratch_bt_l[FULLA_BLOCK_SIZE];
    float scratch_bt_r[FULLA_BLOCK_SIZE];
} fulla_engine_t;

void fulla_engine_init(fulla_engine_t *eng, float sample_rate,
                       int16_t *echo_stereo_buf, uint32_t echo_max_frames);
void fulla_engine_set_machine(fulla_engine_t *eng, fulla_machine_id_t id);
void fulla_engine_set_mode(fulla_engine_t *eng, uint8_t mode);
void fulla_engine_set_param(fulla_engine_t *eng, uint8_t param_id, float norm_0_1);
float fulla_engine_get_param(const fulla_engine_t *eng, uint8_t param_id);
const char *fulla_engine_param_label(const fulla_engine_t *eng, uint8_t param_id);
void fulla_engine_set_hold(fulla_engine_t *eng, bool on);
void fulla_engine_set_freeze(fulla_engine_t *eng, bool on);
void fulla_engine_set_mono(fulla_engine_t *eng, bool mono);
void fulla_engine_set_bpm(fulla_engine_t *eng, float bpm);
void fulla_engine_note_on(fulla_engine_t *eng, uint8_t note, uint8_t velocity);
void fulla_engine_note_off(fulla_engine_t *eng, uint8_t note);

/* Render stereo block (num_frames <= FULLA_BLOCK_SIZE) through machine -> ECHO -> REVERB -> limiter */
void fulla_engine_process(fulla_engine_t *eng, float *out_l, float *out_r, uint32_t num_frames);

/* Capture read-only state snapshot for UI compositor */
void fulla_engine_snapshot_ui(const fulla_engine_t *eng, fulla_ui_snapshot_t *snap);

#endif /* FULLA_ENGINE_H */
