# FULLA FM1 DUB — Agent Instructions

## Project Overview

**FULLA FM1 DUB** is an open-source custom firmware for the **M-VAVE FM-1** (JieLi **AC7911B / WL82**, dual-core `pi32v2` @ 240 MHz, 1 MiB internal Puya P25Q80H NOR Flash, no external SDRAM, CS4344 I2S DAC, 240x240 ST7789 SPI1 TFT).

## Locked Engineering Decisions

- **Open source & local-only:** no code encryption, no DRM, no network telemetry.
- **English only:** all UI text, source code, comments, commit messages, protocols, docs, and skills must be written in English.
- **Hybrid architecture:**
  - `fulla-fm1-dub/core/`: pure portable C11 (zero JieLi/SDK dependencies, zero `malloc` in DSP).
  - `fulla-fm1-dub/platform/sim/`: PC simulator and self-tests (`gcc`/CMake).
  - `fulla-fm1-dub/platform/wl82/`: AC7911B/WL82 adapter wired into `~/jieli/fw-AC79_AIoT_SDK` inside WSL2 Ubuntu.
  - `fulla-fm1-dub/web/` *(planned)*: browser WebMIDI studio & updater (`fullanet v1` SysEx + CRC32).
  - `fulla-fm1-dub/tools/`: Python firmware image builders and verification tools.
- **Audio:** 24 kHz stereo DSP with native 24 kHz `int16_t` delay buffers, pure synthesis only.
- **v1 machines:** `NJD` (NJD Siren), `SYN` (Synare), `LICK` (Lickshot), `PRE` (Bluetooth Preamp + 4-band full-kill isolator).
- **Connectivity v1:** Classic Bluetooth A2DP Sink (SBC, `PAIR 60s` stage lock on `SAVE`) is active; USB WebMIDI (`fullanet v1`) is next. No Wi-Fi in v1.
- **Bootloader & updates:** `m-bootloader 3.1` (protected at `0x00000-0x03FFF`) + browser WebMIDI / `M-Flasher`.

## Build Environment (Windows + WSL2 Ubuntu)

- **WSL2 SDK:** `~/jieli/fw-AC79_AIoT_SDK` (app symlinked at `apps/demo/fulla_fm1_dub` — keep 5-level depth for SDK `Makefile` paths).
- **JieLi toolchain:** `/opt/jieli/pi32v2/bin/` (`clang` 4.0.1, `ar`, `objcopy`, `objdump`, `nm`). Always run `ulimit -n 8192` before linking.
- **Post-build tools:** `/opt/jieli/postbuild/` (`isd_download`, `fw_add`, `ufw_maker`).
- **Golden backups:** NEVER overwrite or delete files in `backups/` or `%USERPROFILE%\Documents\M-Flasher\backups\`.

## Critical Hardware & SDK Invariants

Always consult [FM1_HARDWARE_MAP.md](fulla-fm1-dub/docs/FM1_HARDWARE_MAP.md) before touching `platform/wl82/`. Never violate these verified facts:

1. **Flash safety:** `0x00000-0x03FFF` holds `m-bootloader` — never overwrite it. Never flash `isd_download`'s raw `jl_isd.bin` (it uses the default SDK key, not the unit's `chip_key`, e.g. `0x980F`). Always package via `tools/make_fm1_image.py` and `tools/make_fm1_restore_1m.py`.
2. **Memory profile:** `__FLASH_SIZE__ = (1 * 1024 * 1024)`, `__SDRAM_SIZE__ = 0`. `.text` links at `0x02000120` (flash `0x04120`). App area must stay below `0x93000` (`571 KiB` max; currently `~450 KiB` with BT A2DP SBC). Internal SRAM `ram0` is `511.5 KiB` (`~218 KiB` static used).
3. **CS4344 I2S (`ALNK0`) & anti-pop:** `PC0=MCLK`, `PC1=BCLK`, `PC2=LRCK`, `PC6=SDOUT`. On WL82 `IIS_PORTC`, **`PC6` is `DAT3 = BIT(3)`** (NOT `BIT(0)`!). Explicitly register `request_irq(IRQ_ALNK_IDX, 3, alnk0_isr, 1)` calling `iis_irq_handler(0)` or LTO drops the ISR and audio stays silent. Drive `PC6` LOW before `iis_open()`, call `fulla_cs4344_init()` *before* `fulla_st7789_init()`, and keep `400 ms` (`9600` frames) strict zero-fill + `100 ms` (`2400` frames) quadratic fade-in for CS4344 Popguard settling.
4. **ST7789 SPI1 (`0x11d00`):** `PC7=CS`, `PC8=DC`, `PC9=SCK`, `PC10=MOSI`, `PA2=BL` (active LOW, **also** drives 74HC595 `/OE`). Send RGB565 **big-endian** (byte-swapped). Keep SPI divider safe (`9`, ~12 MHz for newer panels). Clear GRAM to dark `#0a0e12` **before** enabling `PA2=0` to avoid a grey boot flash. Align DMA strip buffers with `__attribute__((aligned(4)))`.
5. **Control matrix & encoders:** Use the exact `m-vave/fm1_open` table (`11` cols x `6` rows, `41` keys/buttons, `7` encoders; `if (col < 2) word ^= 1 << (11 + col)`). Run scanning from **`TIMER5` @ `10 kHz` (IRQ 63, Core 0, priority 5)** with direct GPIO (`0x50000`), explicit `SRCLK` high-then-low pulses per bit, adaptive half/full-cycle detent learning + flick recovery (`+ 2 * dir`, never wipe edges on `(ph ^ prev) == 3`), and `local_irq_disable/enable` when consuming `g_isr_enc_steps`.
6. **Bluetooth A2DP Sink (`bt_wl82.c`):** `build_firmware.sh` is based on `demo_edr/board/wl82/Makefile` (SBC only, no BLE/AAC/emitter/CXX). Do **not** call `dac_early_init()` in `board_fm1.c` (CS4344 owns `ALNK0`). Use `audio_server` `"virtual"` output (`force_sr=24000`) into the `32 KiB` (`8192`-frame, `~341 ms`) lock-free ring (`80 ms` prime + soft underrun fade). Keep `BT_SUPPORT_MUSIC_VOL_SYNC = 0` to avoid phone + sink double attenuation. Keep `PRE` (BT) **100% dry by default** (`0%` echo/reverb); `ENV` is a momentary hold-to-send throw (`bt_echo_throw`) into Echo/Delay. Verify `fulla_bt_event_handler` alongside `alnk0_isr`, `fulla_panel_isr`, and `iis_irq_handler` in `nm`.
7. **MASTER pot, scope & brownout:** `PB6` = `AD_CH_PB06`, battery = `PB1` (`AD_CH_PB01`). Cap speaker `master_gain <= 0.45f` so the `SL5316D` boost speaker amp does not brown out the ST7789 over USB power. Capture the CRT scope and VU meter **pre-master** (before `* master_gain`) via the `384`-frame ring (`96` pts @ stride `2`, rising zero-crossing trigger, auto-gain capped at `4.5x`) so visuals stay alive at low speaker volume. Keep `repeat_mode` per-machine (`repeat_mode[MACHINE_COUNT]`; default `8 Hz` on `SYN`/`LICK`, `1-SHOT` on `NJD`/`PRE`).
8. **JieLi header/libc quirks:**
   - Include SDK headers (`asm/iis.h`, `system/includes.h`, `btstack/*`) **before** `<stdbool.h>` / `fulla_types.h` (JieLi defines `typedef unsigned char bool;`).
   - Do **not** use `%+d` or non-trivial width/precision flags in JieLi's minimal `snprintf` (it corrupts arguments and prints `NULL`).
   - Route BT events via `event->from == BT_EVENT_FROM_CON` / `BT_EVENT_FROM_HCI` (not `event->arg`).
   - In `core/`, avoid any platform-specific headers so both PC GCC and `pi32v2` Clang compile with zero warnings.
9. **Shell on Windows:** PowerShell 5.1 does not support `&&`, `||`, or `<<` heredocs; avoid complex nested `$()` / quotes in `wsl -- bash -c` — prefer running checked-in `.sh` or `.py` scripts.

## Workspace Skills

Use the relevant skill automatically when performing matching tasks:
- `fm1-build-and-package`: build `fulla_fm1_dub.elf`, verify ISRs, and emit a safe 1 MiB `M-Flasher` image.
- `fm1-hardware-debug`: debug WL82/FM-1 hardware issues (audio, LCD, matrix/encoders, ADC, recovery).
- `fulla-dsp-sim-test`: add/test portable C11 DSP, UI, seq, storage, or `fullanet v1` code on PC and `pi32v2`.
