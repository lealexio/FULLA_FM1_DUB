#ifndef FULLA_BT_WL82_H
#define FULLA_BT_WL82_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct sys_event;

/* Initialize JieLi Classic Bluetooth stack (A2DP Sink SBC + AVRCP) on Core 0. */
void fulla_bt_init(void);

/* Route SYS_BT_EVENT from app_default_event_handler(). */
int fulla_bt_event_handler(struct sys_event *event);

/* Open discoverable/connectable pairing window for 60 seconds (stage lock). */
void fulla_bt_pair_60s(void);

/* Query current Bluetooth connection and A2DP audio streaming flags. */
int fulla_bt_is_connected(void);
int fulla_bt_is_streaming(void);

/* Return AVRCP target volume normalized 0.0 .. 1.0. */
float fulla_bt_get_avrcp_vol(void);

/* Non-blocking lock-free read of 24 kHz stereo PCM into float [-1, 1] buffers (Core 1 safe). */
uint32_t fulla_bt_read_pcm(float *out_l, float *out_r, uint32_t num_frames);

#ifdef __cplusplus
}
#endif

#endif /* FULLA_BT_WL82_H */
