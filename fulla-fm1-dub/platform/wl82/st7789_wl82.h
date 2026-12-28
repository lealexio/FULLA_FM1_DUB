#ifndef FULLA_ST7789_WL82_H
#define FULLA_ST7789_WL82_H

#include <stdint.h>

int  fulla_st7789_init(void);
void fulla_st7789_set_backlight(int on);
void fulla_st7789_blit_strip(uint16_t y0, uint16_t h, const uint16_t *rgb565_be);

#endif /* FULLA_ST7789_WL82_H */
