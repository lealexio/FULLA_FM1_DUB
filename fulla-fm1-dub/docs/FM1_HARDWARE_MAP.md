# M-VAVE FM-1 Verified Hardware Map

> Cross-verified against physical hardware (**AC7911B / WL82**, chip key `0x980F`, `m-bootloader 3.1-f71b87f`) and M-VAVE's official open-source reference (`m-vave/fm1_open/app/board/fm1_input.h`, GPL-3.0-only WITH linking exception).

## 1. Flash Layout (1 MiB Puya P25Q80H)

| Range | Purpose |
|---|---|
| `0x00000 – 0x03FFF` | **`m-bootloader 3.1-f71b87f`** *(protected — never overwrite)* |
| `0x04000 – 0x0411F` | JieLi `sdfile` table (`app_area_head`, `app.bin`, `cfg_tool.bin`) |
| `0x04120 – ...` | Application binary (`app.bin`, linked at `0x02000120`) |
| `0x93000 – 0xFFFFF` | Preserved settings / BTIF pairings / sounds / MAC |

## 2. Peripheral Pinout

| Subsystem | Signal | WL82 Pin | Notes |
|---|---|---|---|
| **ST7789 240×240 TFT** (SPI1) | `CS` / `DC` / `SCK` / `MOSI` / `BL` | `PC7` / `PC8` / `PC9` / `PC10` / `PA2` | 12 MHz safe, RGB565 big-endian, `BL` active LOW (shared with 74HC595 `/OE`) |
| **CS4344 I²S DAC** (`ALNK0`) | `MCLK` / `BCLK` / `LRCK` / `SDOUT` | `PC0` / `PC1` / `PC2` / `PC6` | **`ALNK0` `DAT3` = `BIT(3)`** (critical!) |
| **Dual 74HC595 Matrix** | `SER` / `SRCLK` / `RCLK` / `/OE` | `PA4` / `PA3` / `PA1` / `PA2` | 11 cols (`0..10`), `if (col < 2) word ^= 1 << (11 + col)` |
| **Matrix Rows** (pull-up, active LOW) | `R0..R5` | `PA0, PA5, PA6, PA7, PA8, PB7` | Pull-ups enabled |
| **MASTER Potentiometer** | `ADC` | `PB6` | `AD_CH_PB06`, 0..1023 |
| **Battery Divider** | `ADC` | `PB1` | `AD_CH_PB01`, 0..1023 |

## 3. Official Control Matrix (`0xCR` = `(col << 4) | row`)

### 14 Tactile Buttons (`fm1_key_pin[0..13]`)
| Index | Button | Code | `(col, row)` | FULLA FM1 DUB Function |
|---|---|---|---|---|
| 0 | `OCT-` | `0x04` | `(0, 4)` | Active machine level `-5%` (`LVL:xx%`) |
| 1 | `OCT+` | `0x14` | `(1, 4)` | Active machine level `+5%` (`LVL:xx%`) |
| 2 | `FX` | `0x61` | `(6, 1)` | Toggle `KNOB 1..4` page (`SYNTH` ↔ `FX` Echo/Reverb) |
| 3 | `SEL` | `0x41` | `(4, 1)` | Next machine (`NJD → SYN → LICK → PRE`) |
| 4 | `ENV` | `0x21` | `(2, 1)` | Momentary Bluetooth -> Echo send (hold to send, release to stop) |
| 5 | `LFO` | `0x01` | `(0, 1)` | Cycle rapid-fire trigger (`1-SHOT / 4 / 8 / 12 / 18 Hz`) |
| 6 | `EDIT` | `0x92` | `(9, 2)` | Synth knob page `P1` ↔ `P2` (`PITCH..` / `DRIVE..`) |
| 7 | `GLO` | `0x82` | `(8, 2)` | Toggle `MONO` / `STEREO` |
| 8 | `HOME` | `0x71` | `(7, 1)` | Jump to `NJD` |
| 9 | `SAVE` | `0x51` | `(5, 1)` | Open Bluetooth `PAIR 60s` pairing window |
| 10 | `ARP` | `0x31` | `(3, 1)` | Cycle Arpeggiator (`OFF / UP / DOWN / RND`) |
| 11 | `SEQ` | `0x11` | `(1, 1)` | Toggle 16-step `SEQ` play |
| 12 | `PLAY` | `0xA2` | `(10, 2)` | Next machine (`NJD → SYN → LICK → PRE`) |
| 13 | `REC` | `0x72` | `(7, 2)` | Toggle `HOLD` |

### 27 Note Keys (`F3` MIDI 53 .. `G5` MIDI 79, `fm1_key_pin[14..40]`)
```text
0x34, 0x24, 0x54, 0x44, 0x74, 0x64, 0x84, 0x94, 0xA4,  (F3..C#4)
0x03, 0x13, 0x23, 0x33, 0x43, 0x53, 0x63, 0x73, 0x83,  (D4..A#4)
0x93, 0xA3, 0x02, 0x12, 0x22, 0x32, 0x42, 0x62, 0x52   (B4..G5)
```

### 7 Rotary Encoders (`fm1_encoder_pin[0..6]`)
| Index | Encoder | Pin A | Pin B | FULLA FM1 DUB Function |
|---|---|---|---|---|
| 0 | `SELECT` | `0x00` | `0x10` | Switch Machine (`NJD ↔ SYN ↔ LICK ↔ PRE`) |
| 1 | `ALGORITHM` | `0x20` | `0x30` | Cycle Machine Mode (`MODE 1..4`, top-bar popup) |
| 2 | `KNOB 1` | `0x81` | `0x91` | Synth Param 1/5 (or Echo Time in `FX` page) |
| 3 | `KNOB 2` | `0x80` | `0x90` | Synth Param 2/6 (or Echo Feedback in `FX` page) |
| 4 | `KNOB 3` | `0x60` | `0x70` | Synth Param 3/7 (or Echo Send in `FX` page) |
| 5 | `KNOB 4` | `0x40` | `0x50` | Synth Param 4/8 (or Reverb Send in `FX` page) |
| 6 | `PRESETS` | `0x05` | `0x15` | Reserved (preset bank/slot) |
