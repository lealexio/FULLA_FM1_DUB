#ifndef FULLA_MACHINE_API_H
#define FULLA_MACHINE_API_H

#include "fulla_types.h"

#define FULLA_NUM_PAGE_KNOBS 4u
#define FULLA_NUM_PARAMS     8u

typedef struct {
    const char *short_name;
    const char *long_name;
    const char *mode_names[4];
    uint8_t     mode_count;
    const char *knob_labels[FULLA_NUM_PARAMS]; /* 0..3: page 1, 4..7: SHIFT page 2 */
} fulla_machine_meta_t;

typedef struct fulla_machine_vtable {
    const fulla_machine_meta_t *meta;
    void (*init)(void *state, float sample_rate);
    void (*reset)(void *state);
    void (*note_on)(void *state, uint8_t midi_note, uint8_t velocity);
    void (*note_off)(void *state, uint8_t midi_note);
    void (*set_mode)(void *state, uint8_t mode);
    void (*set_param)(void *state, uint8_t param_id, float norm_0_1);
    void (*set_hold)(void *state, bool on);
    void (*render)(void *state, float *out_l, float *out_r, uint32_t num_frames);
} fulla_machine_vtable_t;

#endif /* FULLA_MACHINE_API_H */
