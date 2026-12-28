#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* M-VAVE FM-1 hardware profile: 1 MiB internal SiP NOR Flash, no external SDRAM */
#define __FLASH_SIZE__              (1 * 1024 * 1024)
#define __SDRAM_SIZE__              0

/* Audio & Classic Bluetooth A2DP Sink (SBC only for 1 MiB flash fit) */
#define CONFIG_AUDIO_ENABLE
#define CONFIG_AUDIO_MIX_ENABLE
#define CONFIG_SBC_DEC_ENABLE

#define BT_EMITTER_EN               1
#define BT_RECEIVER_EN              2
#define CONFIG_BT_MODE              BT_NORMAL
#define CONFIG_BT_ENABLE            1
#define CONFIG_POWER_ON_ENABLE_BT   1
#define TCFG_USER_BT_CLASSIC_ENABLE 1
#define TCFG_USER_BLE_ENABLE        0
#define TCFG_USER_EMITTER_ENABLE    0
#define TCFG_BT_SNIFF_ENABLE        0
#define TCFG_BT_SUPPORT_AAC         0
#define BT_SUPPORT_MUSIC_VOL_SYNC   0 /* Avoid phone + sink double attenuation */
#define BT_SUPPORT_DISPLAY_BAT      1
#define SPP_TRANS_DATA_EN           0

#define CONFIG_BT_RX_BUFF_SIZE      (12 * 1024)
#define CONFIG_BT_TX_BUFF_SIZE      (6 * 1024)

/* Power configuration (safe defaults matching WL82 SDK) */
#define TCFG_LOWPOWER_BTOSC_DISABLE 0
#define TCFG_LOWPOWER_LOWPOWER_SEL  0
#define TCFG_LOWPOWER_VDDIOM_LEVEL  VDDIOM_VOL_32V
#define TCFG_LOWPOWER_VDDIOW_LEVEL  VDDIOW_VOL_21V
#define VDC14_VOL_SEL_LEVEL         VDC14_VOL_SEL_140V
#define SYSVDD_VOL_SEL_LEVEL        SYSVDD_VOL_SEL_126V

#define LIB_DEBUG                   0
#define CONFIG_DEBUG_LIB(x)         (x & LIB_DEBUG)

#endif /* APP_CONFIG_H */
