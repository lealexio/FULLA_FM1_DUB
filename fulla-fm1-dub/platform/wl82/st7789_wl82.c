#include "st7789_wl82.h"
#include "fm1_pins.h"
#include "system/includes.h"

/*
 * Fast direct-register ST7789 240x240 SPI1 DMA driver for M-VAVE FM-1.
 * Uses the exact verified AC791N/WL82 register map (SPI1 @ 0x11d00, GPIO @ 0x50000).
 * Keeps PA2 (BL active LOW / 74HC595 /OE) off until GRAM is cleared to dark #0a0e12.
 */

#define FM1_PA        0u
#define FM1_PC        2u
#define FM1_OUT       0u
#define FM1_DIR       8u
#define FM1_DIE      12u
#define FM1_PU       16u
#define FM1_PD       20u
#define FM1_PR(p, o) (((volatile uint32_t *)(uintptr_t)0x50000u)[16u * (p) + (o) / 4u])

#define LCD_REG(off) (*(volatile uint32_t *)(uintptr_t)(0x11d00u + (off)))
#define LCD_IO_MAP   (*(volatile uint32_t *)(uintptr_t)0x51020u)

#define LCD_EN       (1u << 0)
#define LCD_MASTER   (1u << 5)
#define LCD_ACK      (1u << 14)
#define LCD_DONE     (1u << 15)
#define LCD_CS_BIT   (1u << 7)   /* PC7 */
#define LCD_DC_BIT   (1u << 8)   /* PC8 */
#define LCD_PINS     (0x0Fu << 7) /* PC7..PC10 */

static uint8_t g_row_bg[240u * 2u] __attribute__((aligned(4)));

static inline void lcd_wait(void) {
    for (uint32_t limit = 2000000u; limit; --limit) {
        if (LCD_REG(0) & LCD_DONE) {
            LCD_REG(0) |= LCD_ACK;
            return;
        }
    }
    LCD_REG(0) = 0;
    __asm__ volatile("csync" ::: "memory");
    LCD_REG(16) = 0;
    FM1_PR(FM1_PC, FM1_OUT) |= LCD_CS_BIT;
    LCD_REG(0) = LCD_EN | LCD_MASTER | LCD_ACK;
}

static inline void lcd_cmd(uint8_t cmd) {
    FM1_PR(FM1_PC, FM1_OUT) &= ~(LCD_DC_BIT | LCD_CS_BIT);
    LCD_REG(0) |= LCD_ACK;
    LCD_REG(8) = cmd;
    lcd_wait();
    FM1_PR(FM1_PC, FM1_OUT) |= LCD_CS_BIT;
}

static inline void lcd_data(const void *data, uint32_t bytes) {
    FM1_PR(FM1_PC, FM1_OUT) = (FM1_PR(FM1_PC, FM1_OUT) | LCD_DC_BIT) & ~LCD_CS_BIT;
    LCD_REG(0) |= LCD_ACK;
    __asm__ volatile("csync" ::: "memory");
    LCD_REG(12) = (uint32_t)(uintptr_t)data;
    LCD_REG(16) = bytes;
    lcd_wait();
    FM1_PR(FM1_PC, FM1_OUT) |= LCD_CS_BIT;
}

static inline void lcd_u8(uint8_t v) {
    lcd_data(&v, 1u);
}

void fulla_st7789_set_backlight(int on) {
    FM1_PR(FM1_PA, FM1_DIR) &= ~(1u << 2);
    if (on) {
        FM1_PR(FM1_PA, FM1_OUT) &= ~(1u << 2); /* active LOW */
    } else {
        FM1_PR(FM1_PA, FM1_OUT) |= (1u << 2);
    }
}

int fulla_st7789_init(void) {
    /* Configure PC7..PC10 outputs (CS, DC, SCK, MOSI) and route SPI1 port 'B' */
    fulla_st7789_set_backlight(0);
    FM1_PR(FM1_PC, FM1_OUT) = (FM1_PR(FM1_PC, FM1_OUT) & ~LCD_PINS) | LCD_CS_BIT;
    FM1_PR(FM1_PC, FM1_DIR) &= ~LCD_PINS;
    FM1_PR(FM1_PC, FM1_DIE) |= LCD_PINS;
    FM1_PR(FM1_PC, FM1_PU)  &= ~LCD_PINS;
    FM1_PR(FM1_PC, FM1_PD)  &= ~LCD_PINS;
    LCD_IO_MAP |= (1u << 4);

    /* Safe ~12 MHz SPI1 clock (works cleanly on both old and new FM-1 panels) */
    LCD_REG(4) = 9u;
    LCD_REG(0) = LCD_EN | LCD_MASTER | LCD_ACK;

    /* ST7789 240x240 init sequence */
    lcd_cmd(0x01); /* SWRESET */
    os_time_dly(15);

    lcd_cmd(0x11); /* SLPOUT */
    os_time_dly(12);

    lcd_cmd(0x3A); /* COLMOD: 16-bit RGB565 */
    lcd_u8(0x55);

    lcd_cmd(0x36); /* MADCTL: origin (0,0), RGB order */
    lcd_u8(0x00);

    lcd_cmd(0x21); /* INVON */
    lcd_cmd(0x13); /* NORON */

    /* Clear GRAM to dark dub background (#0a0e12 -> big-endian RGB565 0x08 0x42) before BL ON */
    for (uint32_t i = 0; i < 240u; ++i) {
        g_row_bg[i * 2u]      = 0x08u;
        g_row_bg[i * 2u + 1u] = 0x42u;
    }
    uint8_t caset[4] = { 0x00, 0x00, 0x00, 239 };
    uint8_t raset[4] = { 0x00, 0x00, 0x00, 239 };
    lcd_cmd(0x2A); lcd_data(caset, 4u);
    lcd_cmd(0x2B); lcd_data(raset, 4u);
    lcd_cmd(0x2C);
    FM1_PR(FM1_PC, FM1_OUT) = (FM1_PR(FM1_PC, FM1_OUT) | LCD_DC_BIT) & ~LCD_CS_BIT;
    for (uint32_t y = 0; y < 240u; ++y) {
        LCD_REG(0) |= LCD_ACK;
        __asm__ volatile("csync" ::: "memory");
        LCD_REG(12) = (uint32_t)(uintptr_t)g_row_bg;
        LCD_REG(16) = sizeof(g_row_bg);
        lcd_wait();
    }
    FM1_PR(FM1_PC, FM1_OUT) |= LCD_CS_BIT;

    lcd_cmd(0x29); /* DISPON */
    os_time_dly(2);
    fulla_st7789_set_backlight(1); /* Turns on LCD backlight AND 74HC595 /OE */
    return 0;
}

void fulla_st7789_blit_strip(uint16_t y0, uint16_t h, const uint16_t *rgb565_be) {
    if (h == 0) return;
    uint16_t y1 = (uint16_t)(y0 + h - 1u);
    uint8_t caset[4] = { 0x00, 0x00, 0x00, 239 };
    uint8_t raset[4] = {
        (uint8_t)(y0 >> 8), (uint8_t)(y0 & 0xFFu),
        (uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFFu)
    };
    lcd_cmd(0x2A); lcd_data(caset, 4u);
    lcd_cmd(0x2B); lcd_data(raset, 4u);
    lcd_cmd(0x2C);
    lcd_data(rgb565_be, (uint32_t)240u * (uint32_t)h * 2u);
}

void fulla_hal_lcd_blit_strip(uint16_t y0, uint16_t h, const uint16_t *rgb565) {
    fulla_st7789_blit_strip(y0, h, rgb565);
}
