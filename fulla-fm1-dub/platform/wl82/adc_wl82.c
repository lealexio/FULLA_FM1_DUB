#include "adc_wl82.h"
#include "system/includes.h"
#include "device/gpio.h"
#include "asm/adc_api.h"
#include "fm1_pins.h"

static uint16_t g_master_raw = 0;
static float    g_master_smooth = 0.0f;

void fulla_adc_init(void) {
    /* Configure PB6 as pure analog input for the MASTER potentiometer */
    gpio_set_die(FM1_ADC_PIN_MASTER, 0);
    gpio_set_dieh(FM1_ADC_PIN_MASTER, 0);
    gpio_direction_input(FM1_ADC_PIN_MASTER);
    gpio_set_pull_up(FM1_ADC_PIN_MASTER, 0);
    gpio_set_pull_down(FM1_ADC_PIN_MASTER, 0);

    adc_init();
    adc_add_sample_ch(AD_CH_PB06);

    /* Initial sample so boot volume immediately matches the physical knob */
    g_master_raw = (uint16_t)adc_get_value(AD_CH_PB06);
    if (g_master_raw > 1023u) g_master_raw = 1023u;
    g_master_smooth = (float)g_master_raw / 1023.0f;
}

void fulla_adc_poll(void) {
    uint32_t raw = adc_get_value(AD_CH_PB06);
    if (raw > 1023u) raw = 1023u;
    g_master_raw = (uint16_t)raw;
    float target = (float)raw / 1023.0f;
    g_master_smooth += 0.55f * (target - g_master_smooth);
    if (g_master_smooth < 0.015f) g_master_smooth = 0.0f;
    if (g_master_smooth > 0.99f)  g_master_smooth = 1.0f;
}

float fulla_adc_get_master(void) {
    return g_master_smooth;
}

uint16_t fulla_adc_get_master_raw(void) {
    return g_master_raw;
}
