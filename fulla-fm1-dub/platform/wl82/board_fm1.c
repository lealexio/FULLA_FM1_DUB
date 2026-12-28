#include "app_config.h"
#include "system/includes.h"
#include "device/includes.h"
#include "asm/includes.h"
#include "server/audio_dev.h"
#include "wifi/wifi_connect.h"
#include "fm1_pins.h"

/* ST7789 240x240 TFT on SPI1 port 'B' (PC9=SCK, PC10=MOSI) at 12 MHz safe clock */
SPI1_PLATFORM_DATA_BEGIN(spi1_data)
    .clk    = FM1_LCD_SPI_HZ_SAFE,
    .mode   = SPI_1WIRE_MODE,
    .attr   = SPI_UNIDIR_MODE | SPI_SCLK_L_UPL_SMPH,
    .port   = 'B',
SPI1_PLATFORM_DATA_END()

/* Placeholder audio device for audio_server SBC "virtual" output (CS4344 owns ALNK0!) */
static const struct dac_platform_data dac_data = {
    .pa_mute_port      = 0xff,
    .pa_mute_value     = 0,
    .differ_output     = 1,
    .hw_channel        = 0x03,
    .ch_num            = 1,
    .vcm_init_delay_ms = 0,
};
static const struct adc_platform_data adc_data = {
    .mic_channel      = 0,
    .mic_ch_num       = 0,
    .all_channel_open = 0,
    .isel             = 2,
};
static const struct audio_pf_data audio_pf_d = {
    .adc_pf_data = &adc_data,
    .dac_pf_data = &dac_data,
};
static const struct audio_platform_data audio_data = {
    .private_data = (void *)&audio_pf_d,
};

/* RF crystal & PA trim defaults (overridden by cfg_tool.bin / VM if present) */
const struct wifi_calibration_param wifi_calibration_param = {
    .xosc_l       = 0xb,
    .xosc_r       = 0xb,
    .pa_trim_data = { 1, 7, 4, 7, 11, 1, 7 },
};

static const struct low_power_param power_param = {
    .config        = TCFG_LOWPOWER_LOWPOWER_SEL,
    .btosc_disable = TCFG_LOWPOWER_BTOSC_DISABLE,
    .vddiom_lev    = TCFG_LOWPOWER_VDDIOM_LEVEL,
    .vddiow_lev    = TCFG_LOWPOWER_VDDIOW_LEVEL,
    .vdc14_dcdc    = TRUE,
    .vdc14_lev     = VDC14_VOL_SEL_LEVEL,
    .sysvdd_lev    = SYSVDD_VOL_SEL_LEVEL,
    .vlvd_enable   = TRUE,
    .vlvd_value    = VLVD_SEL_25V,
};

REGISTER_DEVICES(device_table) = {
    { "spi1",  &spi_dev_ops,   (void *)&spi1_data },
    { "audio", &audio_dev_ops, (void *)&audio_data },
    { "rtc",   &rtc_dev_ops,   NULL },
};

void board_early_init(void) {
    /* Do NOT call dac_early_init(): external CS4344 on ALNK0 handles all audio output */
    devices_init();
}

void board_init(void) {
    power_init(&power_param);
    void cfg_file_parse(void);
    cfg_file_parse();
}
