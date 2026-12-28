#ifndef FULLA_UI_COMPOSITOR_H
#define FULLA_UI_COMPOSITOR_H

#include "engine/fulla_engine.h"
#include "fulla_types.h"

/* RGB565 color helper */
#define FULLA_RGB565(r, g, b) \
    ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | (((b) & 0xF8u) >> 3)))

/* Render a horizontal strip [y0, y0 + strip_h) of the 240x240 UI into RGB565 buffer.
 * On WL82 use strip_h = 32 (15 KiB DMA buffer); on PC simulator pass y0 = 0, strip_h = 240. */
void fulla_ui_render_strip(const fulla_ui_snapshot_t *s, uint16_t *dst_rgb565,
                           uint16_t y0, uint16_t strip_h);

/* Convenience wrapper for full 240x240 RGB565 framebuffers (simulator / screenshots). */
void fulla_ui_render_full(const fulla_ui_snapshot_t *s, uint16_t *dst_rgb565);

/* Render a horizontal strip of the FULLA AUDIO 1-bit boot splash screen (progress 0..100). */
void fulla_ui_render_splash(uint16_t *dst_rgb565, uint16_t y0, uint16_t strip_h,
                            uint8_t progress_0_100);

#endif /* FULLA_UI_COMPOSITOR_H */
