#include "cs4344_wl82.h"
#include "asm/iis.h"
#include "asm/hwi.h"
#include "device/gpio.h"
#include "fm1_pins.h"
#include "fulla_types.h"
#include "dsp/dsp_common.h"
#include <string.h>

extern void fulla_wl82_audio_tick(float *out_l, float *out_r, uint32_t num_frames);

static float g_out_l[FULLA_BLOCK_SIZE];
static float g_out_r[FULLA_BLOCK_SIZE];
static uint32_t g_warmup_frames = 0;
static volatile uint32_t g_cb_count = 0;

uint32_t fulla_cs4344_get_cb_count(void) {
    return g_cb_count;
}

static ___interrupt void alnk0_isr(void) {
    iis_irq_handler(0);
}

#define CS4344_SILENT_SETTLE_FRAMES 9600u /* 400 ms @ 24 kHz strict zeros for Popguard */
#define CS4344_FADE_IN_FRAMES       2400u /* 100 ms @ 24 kHz smooth quadratic fade-in */

static void cs4344_tx_cb(void *priv, u8 *data, int len, u8 ch) {
    (void)priv;
    (void)ch;
    g_cb_count++;
    int16_t *pcm = (int16_t *)data;
    uint32_t total_frames = (uint32_t)len / (2u * sizeof(int16_t));
    if (g_warmup_frames < CS4344_SILENT_SETTLE_FRAMES) {
        /* Strict zero-fill of entire DMA buffer while CS4344 clocks and VQ settle */
        memset(data, 0, (size_t)len);
        g_warmup_frames += total_frames;
        return;
    }

    uint32_t pos = 0;
    while (pos < total_frames) {
        uint32_t n = total_frames - pos;
        if (n > FULLA_BLOCK_SIZE) n = FULLA_BLOCK_SIZE;

        fulla_wl82_audio_tick(g_out_l, g_out_r, n);
        for (uint32_t i = 0; i < n; ++i) {
            float gain = 1.0f;
            if (g_warmup_frames < CS4344_SILENT_SETTLE_FRAMES + CS4344_FADE_IN_FRAMES) {
                float t = (float)(g_warmup_frames - CS4344_SILENT_SETTLE_FRAMES)
                        / (float)CS4344_FADE_IN_FRAMES;
                gain = t * t;
                g_warmup_frames++;
            }
            pcm[(pos + i) * 2u]      = fulla_f32_to_i16(g_out_l[i] * gain);
            pcm[(pos + i) * 2u + 1u] = fulla_f32_to_i16(g_out_r[i] * gain);
        }
        pos += n;
    }
}

int fulla_cs4344_init(void) {
    g_warmup_frames = 0;
    /* Hold SDOUT (PC6) LOW before ALNK0 enables so pin never floats HIGH at clock start */
    gpio_direction_output(FM1_I2S_PIN_SDOUT, 0);
    struct iis_platform_data pd = {
        .channel_in      = 0,
        .channel_out     = BIT(3),       /* PC6 = ALNK0 DAT3 on M-VAVE FM-1! */
        .port_sel        = IIS_PORTC,    /* PC0=MCLK, PC1=BCLK, PC2=LRCK, PC6=SDOUT */
        .data_width      = 0,            /* 16-bit stereo */
        .mclk_output     = 1,            /* CS4344 requires MCLK */
        .slave_mode      = 0,            /* WL82 is I2S master */
        .update_edge     = 0,
        .f32e            = 1,            /* 32 BCLKs per frame (16-bit stereo) */
        .keep_alive      = 1,
        .sel             = 0,
        .width_16_to_24  = 0,
        .dump_points_num = 256,
        .sr_points       = FULLA_BLOCK_SIZE,
    };

    if (iis_open(&pd, 0) != 0) {
        return -1;
    }
    iis_set_sample_rate((int)FULLA_SAMPLE_RATE, 0);
    iis_set_dec_data_handler(NULL, cs4344_tx_cb, 0);
    /* Register ALNK0 DMA interrupt on Core 1 (real-time audio core) */
    request_irq(IRQ_ALNK_IDX, 3, alnk0_isr, 1);
    iis_channel_on(BIT(3), 0);
    return 0;
}

void fulla_cs4344_close(void) {
    iis_channel_off(BIT(3), 0);
    unrequest_irq(IRQ_ALNK_IDX, 1);
    iis_close(0);
}
