#ifndef FULLA_DSP_COMMON_H
#define FULLA_DSP_COMMON_H

#include <math.h>
#include <stdint.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define FULLA_TWO_PI 6.28318530717958647692f

static inline float fulla_clampf(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

static inline float fulla_lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

/* Fast Padé tanh soft-clipper for drive, dirt, and output safety */
static inline float fulla_tanhf(float x) {
    if (x < -3.0f) return -1.0f;
    if (x > 3.0f)  return  1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/* Convert MIDI note number to frequency in Hz (A4 = 440 Hz) */
static inline float fulla_midi_to_hz(float note) {
    return 440.0f * powf(2.0f, (note - 69.0f) / 12.0f);
}

/* Simple 1-pole DC blocker */
typedef struct {
    float x1;
    float y1;
    float r;
} fulla_dc_blocker_t;

static inline void fulla_dc_blocker_init(fulla_dc_blocker_t *dc, float sample_rate) {
    dc->x1 = 0.0f;
    dc->y1 = 0.0f;
    dc->r = 1.0f - (FULLA_TWO_PI * 18.0f / sample_rate);
}

static inline float fulla_dc_blocker_process(fulla_dc_blocker_t *dc, float x) {
    float y = x - dc->x1 + dc->r * dc->y1;
    dc->x1 = x;
    dc->y1 = y;
    return y;
}

/* Simple 1-pole lowpass filter */
typedef struct {
    float z;
    float a;
} fulla_onepole_lp_t;

static inline void fulla_lp_set_cutoff(fulla_onepole_lp_t *lp, float fc, float sample_rate) {
    float w = fulla_clampf(FULLA_TWO_PI * fc / sample_rate, 0.0005f, 1.5f);
    lp->a = w / (1.0f + w);
}

static inline float fulla_lp_process(fulla_onepole_lp_t *lp, float x) {
    lp->z += lp->a * (x - lp->z);
    return lp->z;
}

/* Simple 1-pole highpass filter */
typedef struct {
    float x1;
    float y1;
    float a;
} fulla_onepole_hp_t;

static inline void fulla_hp_set_cutoff(fulla_onepole_hp_t *hp, float fc, float sample_rate) {
    float rc = 1.0f / (FULLA_TWO_PI * fulla_clampf(fc, 10.0f, sample_rate * 0.45f));
    float dt = 1.0f / sample_rate;
    hp->a = rc / (rc + dt);
}

static inline float fulla_hp_process(fulla_onepole_hp_t *hp, float x) {
    float y = hp->a * (hp->y1 + x - hp->x1);
    hp->x1 = x;
    hp->y1 = y;
    return y;
}

/* Fast deterministic xorshift32 PRNG (returns float in [-1, 1]) */
typedef struct {
    uint32_t state;
} fulla_rng_t;

static inline void fulla_rng_seed(fulla_rng_t *rng, uint32_t seed) {
    rng->state = seed ? seed : 0x6D2B79F5u;
}

static inline float fulla_rng_next_f(fulla_rng_t *rng) {
    uint32_t x = rng->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x;
    return ((float)(x & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
}

/* Fast float <-> int16 helpers for native 24 kHz int16 delay buffers */
static inline int16_t fulla_f32_to_i16(float x) {
    x = fulla_clampf(x, -1.0f, 1.0f);
    return (int16_t)(x * 32767.0f);
}

static inline float fulla_i16_to_f32(int16_t x) {
    return (float)x * (1.0f / 32768.0f);
}

#endif /* FULLA_DSP_COMMON_H */
