#include "seq/seq.h"
#include <string.h>

static void update_step_period(fulla_seq_t *s) {
    float bpm = fulla_clampf(s->bpm, 40.0f, 220.0f);
    /* 16th note duration in samples */
    float samples = (s->sample_rate * 60.0f) / (bpm * 4.0f);
    if (samples < 64.0f) samples = 64.0f;
    s->samples_per_step = (uint32_t)samples;
}

static void sort_arp_notes(fulla_seq_t *s) {
    for (uint8_t i = 0; i < s->arp_count; ++i) {
        for (uint8_t j = (uint8_t)(i + 1u); j < s->arp_count; ++j) {
            if (s->arp_notes[j] < s->arp_notes[i]) {
                uint8_t tmp = s->arp_notes[i];
                s->arp_notes[i] = s->arp_notes[j];
                s->arp_notes[j] = tmp;
            }
        }
    }
}

void fulla_seq_init(fulla_seq_t *s, float sample_rate) {
    memset(s, 0, sizeof(*s));
    s->sample_rate = sample_rate;
    s->bpm = 128.0f;
    s->arp_mode = ARP_OFF;
    fulla_rng_seed(&s->rng, 0x46554C4Cu);
    update_step_period(s);
}

void fulla_seq_set_bpm(fulla_seq_t *s, float bpm) {
    s->bpm = fulla_clampf(bpm, 40.0f, 220.0f);
    update_step_period(s);
}

void fulla_seq_set_arp_mode(fulla_seq_t *s, fulla_arp_mode_t mode) {
    if (mode < ARP_MODE_COUNT) {
        s->arp_mode = mode;
        s->arp_idx = 0;
    }
}

void fulla_seq_clear(fulla_seq_t *s) {
    memset(s->steps, 0, sizeof(s->steps));
    s->arp_count = 0;
    s->arp_idx = 0;
    s->seq_step = 0;
    s->step_counter = 0;
    s->note_active = false;
    s->gate_remaining = 0;
}

void fulla_seq_key_on(fulla_seq_t *s, uint8_t note, uint8_t velocity) {
    /* Add note to arp pool if not present */
    bool exists = false;
    for (uint8_t i = 0; i < s->arp_count; ++i) {
        if (s->arp_notes[i] == note) {
            exists = true;
            break;
        }
    }
    if (!exists && s->arp_count < FULLA_ARP_MAX_NOTES) {
        s->arp_notes[s->arp_count++] = note;
        sort_arp_notes(s);
    }

    /* Record into current step if recording */
    if (s->seq_recording) {
        uint8_t idx = (uint8_t)(s->seq_step % FULLA_SEQ_STEPS);
        s->steps[idx].note = note;
        s->steps[idx].velocity = velocity ? velocity : 100u;
        s->steps[idx].active = true;
        if (!s->seq_playing) {
            s->seq_step = (uint8_t)((idx + 1u) % FULLA_SEQ_STEPS);
        }
    }
}

void fulla_seq_key_off(fulla_seq_t *s, uint8_t note) {
    for (uint8_t i = 0; i < s->arp_count; ++i) {
        if (s->arp_notes[i] == note) {
            for (uint8_t j = i; j + 1u < s->arp_count; ++j) {
                s->arp_notes[j] = s->arp_notes[j + 1u];
            }
            s->arp_count--;
            if (s->arp_idx >= s->arp_count) {
                s->arp_idx = 0;
            }
            break;
        }
    }
}

void fulla_seq_set_playing(fulla_seq_t *s, bool playing) {
    if (playing && !s->seq_playing) {
        s->step_counter = s->samples_per_step; /* trigger immediately */
        s->seq_step = 0;
    }
    s->seq_playing = playing;
}

void fulla_seq_set_recording(fulla_seq_t *s, bool recording) {
    s->seq_recording = recording;
}

void fulla_seq_set_step(fulla_seq_t *s, uint8_t idx, uint8_t note, uint8_t velocity, bool active) {
    if (idx < FULLA_SEQ_STEPS) {
        s->steps[idx].note = note;
        s->steps[idx].velocity = velocity;
        s->steps[idx].active = active;
    }
}

static void push_evt(fulla_seq_event_t *events, uint32_t *count, uint32_t max_events,
                     fulla_seq_evt_type_t type, uint8_t note, uint8_t velocity) {
    if (*count < max_events) {
        events[*count].type = type;
        events[*count].note = note;
        events[*count].velocity = velocity;
        (*count)++;
    }
}

uint32_t fulla_seq_tick(fulla_seq_t *s, uint32_t num_frames,
                        fulla_seq_event_t *events, uint32_t max_events) {
    uint32_t count = 0;

    if (s->note_active) {
        if (num_frames >= s->gate_remaining) {
            push_evt(events, &count, max_events, SEQ_EVT_NOTE_OFF, s->active_note, 0);
            s->note_active = false;
            s->gate_remaining = 0;
        } else {
            s->gate_remaining -= num_frames;
        }
    }

    const bool arp_running = (s->arp_mode != ARP_OFF && s->arp_count > 0);
    if (!arp_running && !s->seq_playing) {
        return count;
    }

    s->step_counter += num_frames;
    if (s->step_counter < s->samples_per_step) {
        return count;
    }
    s->step_counter -= s->samples_per_step;

    if (s->note_active) {
        push_evt(events, &count, max_events, SEQ_EVT_NOTE_OFF, s->active_note, 0);
        s->note_active = false;
    }

    if (arp_running) {
        uint8_t n_idx = 0;
        if (s->arp_mode == ARP_UP) {
            n_idx = (uint8_t)(s->arp_idx % s->arp_count);
            s->arp_idx = (uint8_t)((s->arp_idx + 1u) % s->arp_count);
        } else if (s->arp_mode == ARP_DOWN) {
            n_idx = (uint8_t)((s->arp_count - 1u) - (s->arp_idx % s->arp_count));
            s->arp_idx = (uint8_t)((s->arp_idx + 1u) % s->arp_count);
        } else { /* ARP_RANDOM */
            float r = (fulla_rng_next_f(&s->rng) + 1.0f) * 0.5f;
            n_idx = (uint8_t)(r * (float)s->arp_count);
            if (n_idx >= s->arp_count) n_idx = (uint8_t)(s->arp_count - 1u);
        }
        uint8_t note = s->arp_notes[n_idx];
        push_evt(events, &count, max_events, SEQ_EVT_NOTE_ON, note, 112);
        s->active_note = note;
        s->note_active = true;
        s->gate_remaining = s->samples_per_step / 2u;
    } else if (s->seq_playing) {
        const fulla_seq_step_t *st = &s->steps[s->seq_step];
        if (st->active) {
            push_evt(events, &count, max_events, SEQ_EVT_NOTE_ON, st->note, st->velocity);
            s->active_note = st->note;
            s->note_active = true;
            s->gate_remaining = (s->samples_per_step * 3u) / 4u;
        }
        s->seq_step = (uint8_t)((s->seq_step + 1u) % FULLA_SEQ_STEPS);
    }

    return count;
}
