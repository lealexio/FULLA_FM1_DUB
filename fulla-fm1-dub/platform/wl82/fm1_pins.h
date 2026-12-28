#ifndef FULLA_FM1_PINS_H
#define FULLA_FM1_PINS_H

/*
 * M-VAVE FM-1 Hardware Pinout (JieLi AC7911B / WL82, QFN-48)
 * Verified against community hardware docs (fm1-dev/wiki, FM-1-RE, fm1-custom-fw)
 * and backed-up flash layout (m-flasher 0.13.0, unit chip key 0x980F).
 */

/* Internal SiP Flash (Puya P25Q80H, 1 MiB) */
#define FM1_FLASH_TOTAL_BYTES     0x100000u
#define FM1_BOOT_ADDR             0x000000u /* m-bootloader 3.1 (protected!) */
#define FM1_BOOT_SIZE             0x004000u /* 16 KiB */
#define FM1_APP_AREA_HEAD_ADDR    0x004000u /* app_area_head + app.bin table */
#define FM1_APP_BIN_ADDR          0x004120u /* Verified from decrypted backup */

/* ST7789 240x240 SPI1 TFT Display (RGB565 big-endian / high byte first) */
#define FM1_LCD_SPI_BASE          0x11D00u  /* SPI1 peripheral */
#define FM1_LCD_SPI_HZ_SAFE       12000000u /* 12 MHz avoids washed-out newer panels */
#define FM1_LCD_PIN_CS            IO_PORTC_07
#define FM1_LCD_PIN_DC            IO_PORTC_08
#define FM1_LCD_PIN_SCK           IO_PORTC_09
#define FM1_LCD_PIN_MOSI          IO_PORTC_10
#define FM1_LCD_PIN_BL            IO_PORTA_02 /* Active LOW */
#define FM1_LCD_BL_ON             0
#define FM1_LCD_BL_OFF            1

/* External CS4344 Stereo 24-bit I2S Audio DAC */
#define FM1_I2S_PIN_MCLK          IO_PORTC_00
#define FM1_I2S_PIN_BCLK          IO_PORTC_01
#define FM1_I2S_PIN_LRCK          IO_PORTC_02
#define FM1_I2S_PIN_SDOUT         IO_PORTC_06

/* Dual 74HC595 Shift Register Chain (11 cols x 6 rows matrix + LEDs) */
#define FM1_SR_PIN_SER            IO_PORTA_04
#define FM1_SR_PIN_SRCLK          IO_PORTA_03
#define FM1_SR_PIN_RCLK           IO_PORTA_01
/* Note: PA2 drives both LCD BL (active LOW) and 74HC595 /OE (active LOW) */

#define FM1_MATRIX_NUM_COLS       11u
#define FM1_MATRIX_NUM_ROWS       6u
#define FM1_MATRIX_ROW0           IO_PORTA_00
#define FM1_MATRIX_ROW1           IO_PORTA_05
#define FM1_MATRIX_ROW2           IO_PORTA_06
#define FM1_MATRIX_ROW3           IO_PORTA_07
#define FM1_MATRIX_ROW4           IO_PORTA_08
#define FM1_MATRIX_ROW5           IO_PORTB_07

/* Analog Inputs */
#define FM1_ADC_PIN_MASTER        IO_PORTB_06 /* AD_CH_PB06 */

/* USB Device Identity (MIDI class) */
#define FM1_USB_VID               0x1209u
#define FM1_USB_PID               0x0001u

#endif /* FULLA_FM1_PINS_H */
