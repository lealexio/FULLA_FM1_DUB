#ifndef FULLA_TYPES_H
#define FULLA_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FULLA_APP_NAME      "FULLA FM1 DUB"
#define FULLA_FW_VERSION    "0.1.0"

/* Core DSP audio format (locked decision: 24 kHz stereo) */
#define FULLA_SAMPLE_RATE   24000u
#define FULLA_BLOCK_SIZE    64u
#define FULLA_CHANNELS      2u

/* Screen dimensions (M-VAVE FM-1 SPI TFT) */
#define FULLA_LCD_WIDTH     240u
#define FULLA_LCD_HEIGHT    240u
#define FULLA_TOP_BAR_H     28u
#define FULLA_BOT_BAR_H     44u

/* v1 machines */
typedef enum {
    MACHINE_NJD = 0,   /* NJD Siren */
    MACHINE_SYN,       /* Synare percussion synth */
    MACHINE_LICK,      /* Lickshot hits / lasers */
    MACHINE_PRE,       /* Bluetooth Preamp + 4-band isolator */
    MACHINE_COUNT
} fulla_machine_id_t;

/* FX echo modes */
typedef enum {
    ECHO_TAPE = 0,
    ECHO_SYNC,
    ECHO_PING_PONG,
    ECHO_MODE_COUNT
} fulla_echo_mode_t;

/* FX reverb modes */
typedef enum {
    REV_SPRING = 0,
    REV_HALL,
    REV_MODE_COUNT
} fulla_rev_mode_t;

/* System boot modes */
typedef enum {
    BOOT_MODE_SYNTH = 0,
    BOOT_MODE_BT_PREAMP,
    BOOT_MODE_SAFE,
    BOOT_MODE_UPDATE
} fulla_boot_mode_t;

#endif /* FULLA_TYPES_H */
