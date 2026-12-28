#ifndef FULLA_SEQ_H
#define FULLA_SEQ_H

#include "dsp/dsp_common.h"
#include "fulla_types.h"

#define FULLA_SEQ_STEPS      16u
#define FULLA_ARP_MAX_NOTES  16u

typedef enum {
    ARP_OFF = 0,
    ARP_UP,
    ARP_DOWN,
    ARP_RANDOM,
    ARP_MODE_COUNT
} fulla_arp_mode_t;

typedef struct {
    uint8_t note;
    uint8_t velocity;
    bool    active;
} fulla_seq_step_t;

typedef enum {
    SEQ_EVT_NONE = 0,
    SEQ_EVT_NOTE_ON,
    SEQ_EVT_NOTE_OFF
} fulla_seq_evt_type_t;

typedef struct {
    fulla_seq_evt_type_t type;
    uint8_t note;
    uint8_t velocity;
} fulla_seq_event_t;

typedef struct {
    float sample_rate;
    float bpm;
    uint32_t samples_per_step;
    uint32_t step_counter;

    /* Simple arpeggiator */
    fulla_arp_mode_t arp_mode;
    uint8_t arp_notes[FULLA_ARP_MAX_NOTES];
    uint8_t arp_count;
    uint8_t arp_idx;
    fulla_rng_t rng;

    /* Simple 16-step loop */
    bool seq_playing;
    bool seq_recording;
    uint8_t seq_step;
    fulla_seq_step_t steps[FULLA_SEQ_STEPS];

    /* Gate tracking */
    bool note_active;
    uint8_t active_note;
    uint32_t gate_remaining;
} fulla_seq_t;

void fulla_seq_init(fulla_seq_t *s, float sample_rate);
void fulla_seq_set_bpm(fulla_seq_t *s, float bpm);
void fulla_seq_set_arp_mode(fulla_seq_t *s, fulla_arp_mode_t mode);
void fulla_seq_clear(fulla_seq_t *s);

/* Feed keyboard note presses into arp pool / step recorder */
void fulla_seq_key_on(fulla_seq_t *s, uint8_t note, uint8_t velocity);
void fulla_seq_key_off(fulla_seq_t *s, uint8_t note);

/* Transport & step edit */
void fulla_seq_set_playing(fulla_seq_t *s, bool playing);
void fulla_seq_set_recording(fulla_seq_t *s, bool recording);
void fulla_seq_set_step(fulla_seq_t *s, uint8_t idx, uint8_t note, uint8_t velocity, bool active);

/* Advance clock by num_frames; writes up to max_events events and returns count */
uint32_t fulla_seq_tick(fulla_seq_t *s, uint32_t num_frames,
                        fulla_seq_event_t *events, uint32_t max_events);

#endif /* FULLA_SEQ_H */
