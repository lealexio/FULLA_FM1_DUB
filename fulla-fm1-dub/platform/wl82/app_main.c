#include "app_config.h"
#include "system/includes.h"
#include "os/os_api.h"
#include "engine/fulla_engine.h"
#include "st7789_wl82.h"
#include "cs4344_wl82.h"
#include "matrix_wl82.h"
#include "adc_wl82.h"
#include "bt_wl82.h"

extern void fulla_wl82_init(void);
extern void fulla_wl82_set_master_norm(float norm_0_1);
extern void fulla_wl82_ui_splash(uint8_t progress_0_100);
extern void fulla_wl82_ui_top_if_dirty(void);
extern void fulla_wl82_ui_tick(void);

/* Interrupt affinity table: Core 0 system/UI/BT, Core 1 real-time CS4344 audio */
const struct irq_info irq_info_table[] = {
#ifdef CONFIG_IPMASK_ENABLE
    { IRQ_SOFT5_IDX, 6, 0 },
    { IRQ_SOFT4_IDX, 6, 1 },
#endif
#if CPU_CORE_NUM == 1
    { IRQ_SOFT5_IDX, 7, 0 },
    { IRQ_SOFT4_IDX, 7, 1 },
    { -2, -2, -2 },
#endif
    { -1, -1, -1 },
};

const struct task_info task_info_table[] = {
    { "app_core",      15, 2048, 1024 },
    { "sys_event",     29,  512,    0 },
    { "systimer",      14,  256,    0 },
    { "sys_timer",      9,  512,  128 },
    { "audio_server",  16,  512,   64 },
    { "audio_mix",     28,  512,    0 },
#if CPU_CORE_NUM > 1
    { "#C0btencry",    16,  512,  128 },
    { "#C0btctrler",   19,  512,  384 },
    { "#C0btstack",    18, 1024,  384 },
#else
    { "btencry",       14,  512,  128 },
    { "btctrler",      19,  512,  384 },
    { "btstack",       18,  768,  384 },
#endif
    { 0, 0, 0, 0 },
};

void app_default_event_handler(struct sys_event *event) {
    if (!event) {
        return;
    }
    if (event->type == SYS_BT_EVENT) {
        fulla_bt_event_handler(event);
    }
}

static void fulla_bringup_task(void *p) {
    (void)p;
    fulla_wl82_init();
    fulla_adc_init();      /* Read MASTER pot (PB6) immediately before DAC starts */
    fulla_wl82_set_master_norm(fulla_adc_get_master());
    fulla_cs4344_init();   /* Start I2S clocks early with 400 ms strict silence + fade-in */
    fulla_st7789_init();   /* Fast direct-DMA SPI1, clears GRAM dark BEFORE BL ON */
    fulla_wl82_ui_splash(10u);
    fulla_matrix_init();   /* Starts 10 kHz TIMER5 ISR */
    fulla_wl82_ui_splash(40u);
    fulla_bt_init();       /* Start Classic BT A2DP Sink (SBC) + AVRCP on Core 0 */

    /* Show FULLA AUDIO boot splash (~1 second total) while CS4344 & BT settle */
    for (uint8_t p = 60u; p <= 100u; p = (uint8_t)(p + 20u)) {
        fulla_wl82_ui_splash(p);
        os_time_dly(15);
    }
    fulla_wl82_ui_tick();

    uint32_t tick = 0;
    while (1) {
        fulla_matrix_dispatch();
        fulla_adc_poll();
        fulla_wl82_set_master_norm(fulla_adc_get_master());

        if ((tick % 5u) == 0u) {
            fulla_wl82_ui_tick();
        } else {
            fulla_wl82_ui_top_if_dirty();
        }
        tick++;
        os_time_dly(1); /* ~10 ms loop */
    }
}

void app_main(void) {
#ifdef CONFIG_CXX_SUPPORT
    void cpp_run_init(void);
    cpp_run_init();
#endif
    os_task_create(fulla_bringup_task, NULL, 10, 2048, 0, "fulla_bringup");
}
