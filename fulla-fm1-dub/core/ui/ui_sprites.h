#ifndef FULLA_UI_SPRITES_H
#define FULLA_UI_SPRITES_H

#include <stdint.h>

typedef struct {
    uint16_t width;
    uint16_t height;
    uint8_t  pal_len;
    const uint16_t *palette; /* RGB565, index 0 = transparent */
    const uint8_t  *pixels;  /* row-major palette indices */
} fulla_sprite_t;

extern const fulla_sprite_t FULLA_SPRITE_NJD;
extern const fulla_sprite_t FULLA_SPRITE_SYN;
extern const fulla_sprite_t FULLA_SPRITE_LICK;
extern const fulla_sprite_t FULLA_SPRITE_PRE;

#endif /* FULLA_UI_SPRITES_H */
