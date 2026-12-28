---
name: fm1-hardware-debug
description: >-
  Diagnose and fix M-VAVE FM-1 (AC7911B/WL82) hardware bring-up issues including
  silent CS4344 I2S audio, ST7789 SPI1 display artifacts or brownouts, unresponsive
  or ghosting 74HC595 keys/encoders, ADC volume pot lag, and JieLi SDK/printf quirks.
  Use when debugging physical FM-1 behavior or modifying drivers in platform/wl82/.
---

# FM-1 Hardware Debug Playbook

Always cross-check [FM1_HARDWARE_MAP.md](../../../fulla-fm1-dub/docs/FM1_HARDWARE_MAP.md) before changing pins or peripheral registers.

## Quick Diagnostic Checklist

### 1. No Audio (Both Speaker and Headphones Silent)
- **Check `ALNK0` channel bit:** On `IIS_PORTC`, `DAT0=PC3`, `DAT1=PC4`, `DAT2=PC5`, **`DAT3=PC6`**. FM-1 CS4344 `SDOUT` is on `PC6`, so `.channel_out` and `iis_channel_on()` MUST use `BIT(3)`.
- **Verify `iis_irq_handler` is linked:** `iis_open()` does NOT register the interrupt. Confirm `request_irq(IRQ_ALNK_IDX, 3, alnk0_isr, 1)` is called and both `alnk0_isr` and `iis_irq_handler` appear in `nm fulla_fm1_dub.elf`.
- **Inspect SDK tables directly:** If unsure of a pin table in prebuilt `liba/`, locate the symbol with `/opt/jieli/pi32v2/bin/nm` and dump bytes from `fulla_fm1_dub_app.bin` at `addr - 0x02000120`.
- **Startup pop/noise:** Keep `dump_points_num = 256`, apply a 1024-frame fade-in ramp, and never call `note_on()` during boot init.

### 2. ST7789 Display (Grey Flash, Black Screen, Slow Updates, Washed Colors)
- **Grey flash on boot:** Clear full 240x240 GRAM to `#0a0e12` (`0x08 0x42` big-endian) **before** pulling `PA2` (`BL`, active LOW) low.
- **Black screen when raising volume:** The `SL5316D` boost speaker amp can brown out USB power. Keep `master_gain <= 0.45f` (audio-taper curve).
- **Washed-out colors:** Keep `SPI1` divider at `9` (~12 MHz) rather than overclocking newer panels.
- **Laggy UI / slow `V:%` readout:** Use direct-register `SPI1` (`0x11d00`) with 4-byte-aligned strip buffers (`__attribute__((aligned(4)))`), and call `fulla_wl82_ui_top_if_dirty()` between full refreshes.
- **Remember `PA2` dual role:** Driving `PA2` high disables both LCD backlight **and** 74HC595 `/OE`.

### 3. Encoders Dead / Keys Playing Ghosts / Wrong Mapping
- **Never trust slow polling:** Mechanical quadrature encoders need ~1 kHz+ effective scan rate. Run the matrix scanner inside **`TIMER5` (`0x10900`, IRQ 63, Core 0, priority 5)** at `10 kHz` (1 column / 100 us = 909 Hz full frame) using direct GPIO (`0x50000`).
- **Verify shift word quirk:** Columns `0` and `1` must also toggle bits `11` and `12`:
  `word = 65535u ^ (1u << col); if (col < 2) word ^= 1u << (11 + col);`
- **Reference ground truth:** Compare against `m-vave/fm1_open/app/board/fm1_input.h` and `charlesvestal/fm1-x0x/firmware/hal/fm1_input.h` (note: 27 piano keys span rows `R4`, `R3`, and `R2`).
- **Only notes trigger audio:** Keep button presses and encoder pins strictly decoupled from `note_on()`.

### 4. Text Showing `NULL` or Corrupted Formatting
- Avoid `%+d` and non-trivial printf flags in JieLi's minimal `snprintf` (causes argument misalignment and literal `NULL`). Stick to `%d`, `%u`, `%s`, `%02u`.

### 5. Recovery
- If a test build fails to boot or hangs, power off, hold **`REC`**, power on, and restore your golden M-Flasher backup (`<your-m-flasher-backup.bin>`) with `Keep this unit's bootloader` checked.
