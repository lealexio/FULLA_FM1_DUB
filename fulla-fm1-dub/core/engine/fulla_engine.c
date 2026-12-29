#include "engine/fulla_engine.h"
#include <math.h>
#include <string.h>

static const fulla_machine_vtable_t *machine_vtable(fulla_machine_id_t id) {
    switch (id) {
        case MACHINE_NJD:  return &FULLA_MACHINE_NJD;
        case MACHINE_SYN:  return &FULLA_MACHINE_SYN;
        case MACHINE_LICK: return &FULLA_MACHINE_LICK;
        case MACHINE_PRE:  return &FULLA_MACHINE_PRE;
        default:           return &FULLA_MACHINE_NJD;
    }
}

static void *machine_state(fulla_engine_t *eng, fulla_machine_id_t id) {
    switch (id) {
        case MACHINE_NJD:  return &eng->njd;
        case MACHINE_SYN:  return &eng->syn;
        case MACHINE_LICK: return &eng->lick;
        case MACHINE_PRE:  return &eng->pre;
        default:           return &eng->njd;
    }
}

static const float *machine_params_ro(const fulla_engine_t *eng, fulla_machine_id_t id) {
    switch (id) {
        case MACHINE_NJD:  return eng->njd.params;
        case MACHINE_SYN:  return eng->syn.params;
        case MACHINE_LICK: return eng->lick.params;
        case MACHINE_PRE:  return eng->pre.params;
        default:           return eng->njd.params;
    }
}

static uint8_t machine_mode_ro(const fulla_engine_t *eng, fulla_machine_id_t id) {
    switch (id) {
        case MACHINE_NJD:  return eng->njd.mode;
        case MACHINE_SYN:  return eng->syn.mode;
        case MACHINE_LICK: return eng->lick.mode;
        case MACHINE_PRE:  return eng->pre.mode;
        default:           return 0;
    }
}

void fulla_engine_init(fulla_engine_t *eng, float sample_rate,
                       int16_t *echo_stereo_buf, uint32_t echo_max_frames) {
    memset(eng, 0, sizeof(*eng));
    eng->sample_rate = sample_rate;
    eng->active_machine = MACHINE_NJD;

    FULLA_MACHINE_NJD.init(&eng->njd, sample_rate);
    FULLA_MACHINE_SYN.init(&eng->syn, sample_rate);
    FULLA_MACHINE_LICK.init(&eng->lick, sample_rate);
    FULLA_MACHINE_PRE.init(&eng->pre, sample_rate);

    fulla_seq_init(&eng->seq, sample_rate);
    fulla_echo_init(&eng->echo, sample_rate, echo_stereo_buf, echo_max_frames);
    fulla_reverb_init(&eng->rev, sample_rate);

    eng->echo_send = 0.35f;
    eng->rev_send = 0.25f;
    eng->echo_to_rev = 0.28f;
    eng->master_gain = 0.78f;
    eng->dry_only = (!echo_stereo_buf || echo_max_frames < 16u);
    eng->battery_pct = 92u;

    /* Default rapid-fire repeat trigger: 1-SHOT for NJD/PRE, 8 Hz for SYN/LICK */
    eng->repeat_mode[MACHINE_SYN]  = 2u; /* 8 Hz */
    eng->repeat_mode[MACHINE_LICK] = 2u; /* 8 Hz */
}

static uint32_t repeat_period_samples(uint8_t mode, float sample_rate) {
    static const float freqs[5] = { 0.0f, 4.0f, 8.0f, 12.0f, 18.0f };
    if (mode == 0u || mode >= 5u) return 0u;
    return (uint32_t)(sample_rate / freqs[mode]);
}

void fulla_engine_set_machine(fulla_engine_t *eng, fulla_machine_id_t id) {
    if (id < MACHINE_COUNT) {
        eng->active_machine = id;
        eng->rpt_key_held = false;
        eng->rpt_gate_on = false;
        eng->rpt_counter = 0u;
    }
}

void fulla_engine_set_mode(fulla_engine_t *eng, uint8_t mode) {
    const fulla_machine_vtable_t *vt = machine_vtable(eng->active_machine);
    vt->set_mode(machine_state(eng, eng->active_machine), mode);
}

void fulla_engine_set_param(fulla_engine_t *eng, uint8_t param_id, float norm_0_1) {
    const fulla_machine_vtable_t *vt = machine_vtable(eng->active_machine);
    vt->set_param(machine_state(eng, eng->active_machine), param_id, norm_0_1);
}

float fulla_engine_get_param(const fulla_engine_t *eng, uint8_t param_id) {
    if (param_id >= FULLA_NUM_PARAMS) return 0.0f;
    return machine_params_ro(eng, eng->active_machine)[param_id];
}

const char *fulla_engine_param_label(const fulla_engine_t *eng, uint8_t param_id) {
    if (param_id >= FULLA_NUM_PARAMS) return "PRM";
    const fulla_machine_vtable_t *vt = machine_vtable(eng->active_machine);
    return vt->meta->knob_labels[param_id];
}

void fulla_engine_set_hold(fulla_engine_t *eng, bool on) {
    eng->hold = on;
    const fulla_machine_vtable_t *vt = machine_vtable(eng->active_machine);
    vt->set_hold(machine_state(eng, eng->active_machine), on);
}

void fulla_engine_set_freeze(fulla_engine_t *eng, bool on) {
    eng->echo.freeze = on;
}

void fulla_engine_set_mono(fulla_engine_t *eng, bool mono) {
    eng->mono_out = mono;
    eng->echo.mono_out = mono;
}

void fulla_engine_set_bpm(fulla_engine_t *eng, float bpm) {
    fulla_seq_set_bpm(&eng->seq, bpm);
    fulla_echo_set_bpm(&eng->echo, bpm, eng->echo.sync_div);
}

void fulla_engine_note_on(fulla_engine_t *eng, uint8_t note, uint8_t velocity) {
    eng->rpt_key_held = true;
    eng->rpt_gate_on = true;
    eng->rpt_note = note;
    eng->rpt_vel = velocity;
    eng->rpt_counter = repeat_period_samples(eng->repeat_mode[eng->active_machine], eng->sample_rate);
    fulla_seq_key_on(&eng->seq, note, velocity);
    if (eng->seq.arp_mode == ARP_OFF) {
        const fulla_machine_vtable_t *vt = machine_vtable(eng->active_machine);
        vt->note_on(machine_state(eng, eng->active_machine), note, velocity);
    }
}

void fulla_engine_note_off(fulla_engine_t *eng, uint8_t note) {
    if (note == eng->rpt_note) {
        eng->rpt_key_held = false;
        eng->rpt_gate_on = false;
    }
    fulla_seq_key_off(&eng->seq, note);
    if (eng->seq.arp_mode == ARP_OFF) {
        const fulla_machine_vtable_t *vt = machine_vtable(eng->active_machine);
        vt->note_off(machine_state(eng, eng->active_machine), note);
    }
}

void fulla_engine_process(fulla_engine_t *eng, float *out_l, float *out_r, uint32_t num_frames) {
    if (num_frames > FULLA_BLOCK_SIZE) {
        num_frames = FULLA_BLOCK_SIZE;
    }

    const fulla_machine_vtable_t *vt = machine_vtable(eng->active_machine);
    void *mstate = machine_state(eng, eng->active_machine);

    /* 1. Tick simple arp / 16-step loop */
    fulla_seq_event_t evts[4];
    uint32_t n_evts = fulla_seq_tick(&eng->seq, num_frames, evts, 4u);
    for (uint32_t i = 0; i < n_evts; ++i) {
        if (evts[i].type == SEQ_EVT_NOTE_ON) {
            vt->note_on(mstate, evts[i].note, evts[i].velocity);
        } else if (evts[i].type == SEQ_EVT_NOTE_OFF) {
            vt->note_off(mstate, evts[i].note);
        }
    }

    /* 1b. Tick rapid-fire / machine-gun repeat trigger (per-machine for NJD, SYN, LICK) */
    const uint8_t rmode = eng->repeat_mode[eng->active_machine];
    const bool rpt_active = eng->rpt_key_held || (eng->hold && eng->rpt_note > 0u);
    if (rmode > 0u && rpt_active &&
        eng->active_machine != MACHINE_PRE && eng->seq.arp_mode == ARP_OFF) {
        uint32_t period = repeat_period_samples(rmode, eng->sample_rate);
        if (period > num_frames) {
            if (eng->rpt_counter <= num_frames) {
                eng->rpt_counter = period;
                eng->rpt_gate_on = true;
                vt->note_on(mstate, eng->rpt_note, eng->rpt_vel);
            } else {
                eng->rpt_counter -= num_frames;
                /* Chop NJD siren gate halfway through each burst for crisp dub stutter */
                if (eng->active_machine == MACHINE_NJD &&
                    eng->rpt_gate_on && eng->rpt_counter <= (period / 2u)) {
                    eng->rpt_gate_on = false;
                    vt->note_off(mstate, eng->rpt_note);
                }
            }
        }
    }

    /* 2. Render active machine dry signal */
    vt->render(mstate, eng->scratch_dry_l, eng->scratch_dry_r, num_frames);

    /* 3. Compute FX sends: PRE (Bluetooth) is 100% dry by default unless ENV / throw is held */
    const bool is_pre = (eng->active_machine == MACHINE_PRE);
    const float e_send = is_pre
        ? ((eng->bt_echo_throw || eng->echo_throw)
           ? 0.90f : fulla_clampf(eng->pre.params[PRE_PARAM_ECHO_SEND], 0.0f, 1.0f))
        : (eng->echo_throw ? 1.0f : fulla_clampf(eng->echo_send, 0.0f, 1.0f));
    const float r_send = is_pre
        ? (eng->rev_throw ? 1.0f : fulla_clampf(eng->pre.params[PRE_PARAM_REV_SEND], 0.0f, 1.0f))
        : (eng->rev_throw ? 1.0f : fulla_clampf(eng->rev_send, 0.0f, 1.0f));
    const float e_to_r = is_pre ? 0.15f : fulla_clampf(eng->echo_to_rev, 0.0f, 1.0f);

    /* If playing another machine over active BT audio, render BT isolator separately */
    const bool mix_bt_under = (!is_pre && eng->bt_audio_active);
    if (mix_bt_under) {
        FULLA_MACHINE_PRE.render(&eng->pre, eng->scratch_bt_l, eng->scratch_bt_r, num_frames);
    }

    if (!eng->dry_only) {
        const float bt_e_send = eng->bt_echo_throw
                              ? 0.90f
                              : fulla_clampf(eng->pre.params[PRE_PARAM_ECHO_SEND], 0.0f, 1.0f);
        for (uint32_t i = 0; i < num_frames; ++i) {
            eng->scratch_ei_l[i] = eng->scratch_dry_l[i] * e_send;
            eng->scratch_ei_r[i] = eng->scratch_dry_r[i] * e_send;
            if (mix_bt_under) {
                eng->scratch_ei_l[i] += eng->scratch_bt_l[i] * bt_e_send;
                eng->scratch_ei_r[i] += eng->scratch_bt_r[i] * bt_e_send;
            }
        }
        fulla_echo_process_block(&eng->echo, eng->scratch_ei_l, eng->scratch_ei_r,
                                 eng->scratch_ew_l, eng->scratch_ew_r, num_frames);

        for (uint32_t i = 0; i < num_frames; ++i) {
            eng->scratch_ri_l[i] = eng->scratch_dry_l[i] * r_send + eng->scratch_ew_l[i] * e_to_r;
            eng->scratch_ri_r[i] = eng->scratch_dry_r[i] * r_send + eng->scratch_ew_r[i] * e_to_r;
        }
        fulla_reverb_process_block(&eng->rev, eng->scratch_ri_l, eng->scratch_ri_r,
                                   eng->scratch_rw_l, eng->scratch_rw_r, num_frames);
    } else {
        memset(eng->scratch_ew_l, 0, num_frames * sizeof(float));
        memset(eng->scratch_ew_r, 0, num_frames * sizeof(float));
        memset(eng->scratch_rw_l, 0, num_frames * sizeof(float));
        memset(eng->scratch_rw_r, 0, num_frames * sizeof(float));
    }

    /* 4. Sum dry + echo + reverb (pre-master for UI scope/VU, then MASTER + limiter) */
    float peak_l = 0.0f;
    float peak_r = 0.0f;
    uint32_t wr = eng->scope_wr % FULLA_SCOPE_RING;
    for (uint32_t i = 0; i < num_frames; ++i) {
        float pre_l = eng->scratch_dry_l[i] + eng->scratch_ew_l[i] * 0.72f + eng->scratch_rw_l[i] * 0.58f;
        float pre_r = eng->scratch_dry_r[i] + eng->scratch_ew_r[i] * 0.72f + eng->scratch_rw_r[i] * 0.58f;
        if (mix_bt_under) {
            pre_l += eng->scratch_bt_l[i];
            pre_r += eng->scratch_bt_r[i];
        }

        /* Monitor pre-master waveform & level so CRT scope and VU stay alive at any speaker volume */
        float pre_ml = fulla_tanhf(pre_l);
        float pre_mr = fulla_tanhf(pre_r);
        eng->scope_ring[wr] = 0.5f * (pre_ml + pre_mr);
        if (++wr >= FULLA_SCOPE_RING) wr = 0u;

        float ap_l = fabsf(pre_ml);
        float ap_r = fabsf(pre_mr);
        if (ap_l > peak_l) peak_l = ap_l;
        if (ap_r > peak_r) peak_r = ap_r;

        float l = pre_l * eng->master_gain;
        float r = pre_r * eng->master_gain;

        if (eng->mono_out) {
            float m = 0.5f * (l + r);
            l = m;
            r = m;
        }

        if (fabsf(l) > 0.99f || fabsf(r) > 0.99f) {
            eng->clips++;
        }

        out_l[i] = fulla_tanhf(l);
        out_r[i] = fulla_tanhf(r);
    }
    eng->scope_wr = wr;

    /* Smooth peak decay for UI meters */
    eng->vu_l = (peak_l > eng->vu_l) ? peak_l : (eng->vu_l * 0.88f + peak_l * 0.12f);
    eng->vu_r = (peak_r > eng->vu_r) ? peak_r : (eng->vu_r * 0.88f + peak_r * 0.12f);

    /* Advance UI animation phase (~1.2 Hz base rate) */
    eng->anim_phase += (float)num_frames / eng->sample_rate;
    if (eng->anim_phase >= 1.0f) eng->anim_phase -= 1.0f;
}

void fulla_engine_snapshot_ui(const fulla_engine_t *eng, fulla_ui_snapshot_t *snap) {
    memset(snap, 0, sizeof(*snap));
    const fulla_machine_vtable_t *vt = machine_vtable(eng->active_machine);
    const float *params = machine_params_ro(eng, eng->active_machine);
    const uint8_t mode = machine_mode_ro(eng, eng->active_machine);

    snap->machine_id = (uint8_t)eng->active_machine;
    snap->machine_mode = mode;
    snap->preset_index = eng->preset_index;
    snap->shift_page = eng->shift_page ? 1u : 0u;
    snap->fx_page = eng->fx_page ? 1u : 0u;
    snap->bpm = eng->seq.bpm;
    snap->bt_connected = eng->bt_connected;
    snap->dry_only = eng->dry_only;
    snap->clip_flag = (eng->vu_l > 0.92f || eng->vu_r > 0.92f);
    snap->hold = eng->hold;
    snap->freeze = eng->echo.freeze;
    snap->echo_throw = eng->echo_throw || eng->bt_echo_throw;
    snap->rev_throw = eng->rev_throw;
    snap->mono_out = eng->mono_out;
    snap->arp_mode = (uint8_t)eng->seq.arp_mode;
    snap->seq_playing = eng->seq.seq_playing;
    snap->seq_recording = eng->seq.seq_recording;
    snap->battery_pct = eng->battery_pct;

    snap->machine_short = vt->meta->short_name;
    snap->mode_name = vt->meta->mode_names[mode % vt->meta->mode_count];

    if (eng->fx_page) {
        snap->knob_labels[0] = "TIME";
        snap->knob_values[0] = fulla_clampf((eng->echo.time_ms - 20.0f) / 980.0f, 0.0f, 1.0f);
        snap->knob_labels[1] = "FDBK";
        snap->knob_values[1] = fulla_clampf(eng->echo.feedback / 1.02f, 0.0f, 1.0f);
        snap->knob_labels[2] = "ECHO";
        snap->knob_values[2] = fulla_clampf(eng->echo_send, 0.0f, 1.0f);
        snap->knob_labels[3] = "REV";
        snap->knob_values[3] = fulla_clampf(eng->rev_send, 0.0f, 1.0f);
    } else {
        const uint8_t base = eng->shift_page ? 4u : 0u;
        for (uint8_t i = 0; i < 4u; ++i) {
            snap->knob_labels[i] = vt->meta->knob_labels[base + i];
            snap->knob_values[i] = params[base + i];
        }
    }

    snap->echo_mode = eng->echo.mode;
    snap->echo_time_ms = eng->echo.time_ms;
    snap->echo_feedback = eng->echo.feedback;
    snap->echo_send = eng->echo_send;
    snap->rev_mode = eng->rev.mode;
    snap->rev_send = eng->rev_send;
    snap->rev_size = eng->rev.size;

    snap->vu_l = eng->vu_l;
    snap->vu_r = eng->vu_r;
    snap->anim_phase = eng->anim_phase;

    /* Extract 8 ms (96 pts @ stride 2) triggered on a rising zero-crossing with capped auto-gain */
    const uint32_t lookback = 320u; /* Leave 64-frame guard behind Core 1 write cursor */
    const uint32_t stride = 2u;
    const uint32_t scope_base = (eng->scope_wr + FULLA_SCOPE_RING - lookback) % FULLA_SCOPE_RING;
    uint32_t trig = 0u;
    for (uint32_t k = 1u; k < (lookback - FULLA_SCOPE_SAMPLES * stride); ++k) {
        float prev = eng->scope_ring[(scope_base + k - 1u) % FULLA_SCOPE_RING];
        float cur  = eng->scope_ring[(scope_base + k) % FULLA_SCOPE_RING];
        if (prev <= 0.0f && cur > 0.0f) {
            trig = k;
            break;
        }
    }

    float scope_peak = 0.0f;
    for (uint32_t i = 0; i < FULLA_SCOPE_SAMPLES; ++i) {
        float v = eng->scope_ring[(scope_base + trig + i * stride) % FULLA_SCOPE_RING];
        snap->scope[i] = v;
        float av = fabsf(v);
        if (av > scope_peak) scope_peak = av;
    }
    if (scope_peak > 0.004f) {
        float gain = 0.85f / scope_peak;
        if (gain > 4.5f) gain = 4.5f;
        if (gain < 1.0f) gain = 1.0f;
        for (uint32_t i = 0; i < FULLA_SCOPE_SAMPLES; ++i) {
            snap->scope[i] = fulla_clampf(snap->scope[i] * gain, -1.0f, 1.0f);
        }
    }

    for (uint8_t i = 0; i < 4u; ++i) {
        snap->iso_bands[i] = eng->pre.params[i];
    }
    snap->popup_knob = -1;
}
