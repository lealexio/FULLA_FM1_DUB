#include "app_config.h"
#include "system/includes.h"
#include "server/server_core.h"
#include "server/audio_server.h"
#include "btstack/avctp_user.h"
#include "btstack/btstack_task.h"
#include "btstack/a2dp_media_codec.h"
#include "btctrler/btctrler_task.h"
#include "btcontroller_modules.h"
#include "bt_common.h"
#include "btstack/bluetooth.h"
#include "btstack/btstack_error.h"
#include "classic/hci_lmp.h"
#include "event/bt_event.h"
#include "syscfg/syscfg_id.h"
#include "system/timer.h"

#include "bt_wl82.h"
#include "fulla_types.h"
#include "dsp/dsp_common.h"

/*
 * FULLA FM1 DUB — WL82 Classic Bluetooth A2DP Sink (SBC) + AVRCP adapter.
 *
 * - Runs BT stack + SBC virtual decoder on Core 0.
 * - Resamples incoming A2DP audio via audio_server ("virtual", force_sr=24000)
 *   into a lock-free 24 kHz stereo ring buffer consumed by Core 1 DSP.
 * - Implements PAIR 60s stage lock (discoverable for 60s or while unpaired,
 *   closed once connected).
 */

#define BT_PCM_RING_FRAMES  8192u  /* ~341 ms @ 24 kHz stereo (32 KiB) */
#define BT_PCM_PRIME_FRAMES 1920u  /* ~80 ms initial jitter buffer */

#define A2DP_CODEC_SBC      0x00
#define BT_DEC_RATE_MAX     60
#define BT_DEC_RATE_STEP    1

#define RB16(b) ((u16)(((const u8 *)(b))[0] << 8 | ((const u8 *)(b))[1]))

static int16_t g_bt_pcm_ring[BT_PCM_RING_FRAMES * 2u];
static volatile uint32_t g_ring_wr = 0;
static volatile uint32_t g_ring_rd = 0;
static volatile uint8_t  g_bt_primed = 0;

static volatile int   g_bt_connected = 0;
static volatile int   g_bt_streaming = 0;
static volatile float g_bt_avrcp_vol = 1.0f;

static volatile u8  g_bt_enabled = 0;
static volatile u8  g_a2dp_open = 0;
static volatile u8  g_rx_run = 0;
static u8           g_ready = 0;
static u16          g_seqn = 0;
static s16          g_adjust_step = 0;
static void        *g_p_addr = NULL;
static int          g_p_len = 0;
static int          g_p_pos = 0;
static void        *g_dec_server = NULL;
static void        *g_virtual_hdl = NULL;
static int          g_rx_pid = 0;
static u32          g_begin_size = 0;
static u32          g_top_size = 0;
static u32          g_bottom_size = 0;
static u16          g_pair_timer_id = 0;

extern void bredr_set_dut_enble(u8 en, u8 phone);
extern void get_remote_device_info_from_vm(void);
extern void bredr_close_all_scan(void);
extern void __set_a2dp_auto_play_flag(u8 auto_en);
extern void __set_simple_pair_flag(bool flag);
extern int  a2dp_media_get_total_buffer_size(void);
extern void fulla_wl82_notify_popup(const char *text);

static void a2dp_codec_close(void);

static void ring_reset(void) {
    g_ring_rd = g_ring_wr;
    g_bt_primed = 0;
    __asm__ volatile("csync" ::: "memory");
}

static void ring_push_stereo(const int16_t *pcm, uint32_t frames) {
    uint32_t wr = g_ring_wr;
    uint32_t rd = g_ring_rd;
    uint32_t used = wr - rd;
    if (used >= BT_PCM_RING_FRAMES) {
        return;
    }
    uint32_t space = BT_PCM_RING_FRAMES - used - 1u;
    if (frames > space) {
        frames = space;
    }
    for (uint32_t i = 0; i < frames; ++i) {
        uint32_t idx = (wr + i) & (BT_PCM_RING_FRAMES - 1u);
        g_bt_pcm_ring[idx * 2u]      = pcm[i * 2u];
        g_bt_pcm_ring[idx * 2u + 1u] = pcm[i * 2u + 1u];
    }
    __asm__ volatile("csync" ::: "memory");
    g_ring_wr = wr + frames;
}

static float g_last_bt_l = 0.0f;
static float g_last_bt_r = 0.0f;

uint32_t fulla_bt_read_pcm(float *out_l, float *out_r, uint32_t num_frames) {
    uint32_t wr = g_ring_wr;
    uint32_t rd = g_ring_rd;
    uint32_t avail = wr - rd;

    if (!g_bt_primed) {
        if (avail < BT_PCM_PRIME_FRAMES) {
            for (uint32_t i = 0; i < num_frames; ++i) {
                g_last_bt_l *= 0.94f;
                g_last_bt_r *= 0.94f;
                out_l[i] = g_last_bt_l;
                out_r[i] = g_last_bt_r;
            }
            return 0u;
        }
        g_bt_primed = 1;
    }

    if (avail == 0u) {
        g_bt_primed = 0;
        for (uint32_t i = 0; i < num_frames; ++i) {
            g_last_bt_l *= 0.94f;
            g_last_bt_r *= 0.94f;
            out_l[i] = g_last_bt_l;
            out_r[i] = g_last_bt_r;
        }
        return 0u;
    }

    uint32_t take = (avail < num_frames) ? avail : num_frames;
    const float gain = g_bt_avrcp_vol;
    for (uint32_t i = 0; i < take; ++i) {
        uint32_t idx = (rd + i) & (BT_PCM_RING_FRAMES - 1u);
        out_l[i] = fulla_i16_to_f32(g_bt_pcm_ring[idx * 2u]) * gain;
        out_r[i] = fulla_i16_to_f32(g_bt_pcm_ring[idx * 2u + 1u]) * gain;
    }
    if (take > 0u) {
        g_last_bt_l = out_l[take - 1u];
        g_last_bt_r = out_r[take - 1u];
    }
    for (uint32_t i = take; i < num_frames; ++i) {
        g_last_bt_l *= 0.94f;
        g_last_bt_r *= 0.94f;
        out_l[i] = g_last_bt_l;
        out_r[i] = g_last_bt_r;
    }
    __asm__ volatile("csync" ::: "memory");
    g_ring_rd = rd + take;
    return take;
}

int fulla_bt_is_connected(void) {
    return g_bt_connected;
}

int fulla_bt_is_streaming(void) {
    return g_bt_streaming;
}

float fulla_bt_get_avrcp_vol(void) {
    return g_bt_avrcp_vol;
}

static void pair_timeout_cb(void *priv) {
    (void)priv;
    g_pair_timer_id = 0;
    if (get_total_connect_dev() > 0) {
        user_send_cmd_prepare(USER_CTRL_WRITE_SCAN_DISABLE, 0, NULL);
        user_send_cmd_prepare(USER_CTRL_WRITE_CONN_DISABLE, 0, NULL);
    }
}

void fulla_bt_pair_60s(void) {
    if (!g_bt_enabled) {
        return;
    }
    if (g_pair_timer_id) {
        sys_timeout_del(g_pair_timer_id);
        g_pair_timer_id = 0;
    }
    user_send_cmd_prepare(USER_CTRL_WRITE_SCAN_ENABLE, 0, NULL);
    user_send_cmd_prepare(USER_CTRL_WRITE_CONN_ENABLE, 0, NULL);
    g_pair_timer_id = sys_timeout_add(NULL, pair_timeout_cb, 60000);
    fulla_wl82_notify_popup("PAIR 60S");
}

static void bt_wait_phone_connect_control(u8 enable) {
    if (!g_bt_enabled && enable) {
        return;
    }
    if (enable) {
        if (get_total_connect_dev() > 0) {
            user_send_cmd_prepare(USER_CTRL_WRITE_SCAN_DISABLE, 0, NULL);
            user_send_cmd_prepare(USER_CTRL_WRITE_CONN_DISABLE, 0, NULL);
        } else {
            user_send_cmd_prepare(USER_CTRL_WRITE_SCAN_ENABLE, 0, NULL);
            user_send_cmd_prepare(USER_CTRL_WRITE_CONN_ENABLE, 0, NULL);
        }
    } else {
        user_send_cmd_prepare(USER_CTRL_WRITE_SCAN_DISABLE, 0, NULL);
        user_send_cmd_prepare(USER_CTRL_WRITE_CONN_DISABLE, 0, NULL);
    }
}

static void a2dp_drop_frame(void) {
    int num = a2dp_media_get_packet_num();
    if (num > 1) {
        for (int i = 0; i < (num - 1); ++i) {
            u8 *frame = NULL;
            int len = a2dp_media_get_packet(&frame);
            if (len <= 0) {
                break;
            }
            a2dp_media_free_packet(frame);
        }
    }
}

static int get_rtp_header_len(u8 *buf, int len) {
    int csrc = buf[0] & 0x0f;
    int ext  = buf[0] & 0x10;
    int byte_len = 12 + 4 * csrc;
    u8 *p = buf + byte_len;
    g_seqn = RB16(buf + 2);
    if (ext) {
        ext = (RB16(p + 2) + 1) << 2;
    }
    int header_len = byte_len + ext + 1;
    while (header_len < len && buf[header_len] != 0x9c) {
        header_len++;
    }
    return header_len;
}

static void media_stream_free(void) {
    if (g_p_addr) {
        a2dp_media_free_packet(g_p_addr);
        g_p_addr = NULL;
        g_p_pos = 0;
        g_p_len = 0;
    }
}

static int bt_sbc_file_read(void *priv, void *buf, u32 len) {
    (void)priv;
    u32 offset = 0;

    do {
        if (!g_p_addr) {
            g_p_len = a2dp_media_get_packet((u8 **)&g_p_addr);
            if (!g_p_addr) {
                if (!g_a2dp_open) {
                    return 0;
                }
                if (g_p_len == -EINVAL) {
                    return -1;
                }
                continue;
            }
            g_p_pos = get_rtp_header_len((u8 *)g_p_addr, g_p_len);
        }

        if (len == (u32)-1) {
            u32 cp = (0x800 > g_p_len) ? (u32)g_p_len : 0x20u;
            memcpy(buf, (u8 *)g_p_addr, cp);
            offset = cp;
            media_stream_free();
            break;
        }

        if (!g_ready) {
            while (a2dp_media_get_remain_play_time(0) < 80) {
                if (!g_a2dp_open) {
                    return 0;
                }
                os_time_dly(1);
            }
            g_ready = 1;
        }

        u32 r_len = (u32)(g_p_len - g_p_pos);
        if (r_len > (len - offset)) {
            r_len = len - offset;
        }
        memcpy((u8 *)buf + offset, (u8 *)g_p_addr + g_p_pos, r_len);
        g_p_pos += (int)r_len;
        offset += r_len;

        if (g_p_pos >= g_p_len) {
            media_stream_free();
            break;
        }
    } while (offset < len);

    return (int)offset;
}

static int bt_sbc_file_seek(void *priv, u32 offset, int orig) {
    (void)priv;
    (void)offset;
    (void)orig;
    return 0;
}

static const struct audio_vfs_ops bt_sbc_vfs_ops = {
    .fread = bt_sbc_file_read,
    .fseek = bt_sbc_file_seek,
};

static int bt_sync(void *priv, u32 data_size, u16 *in_rate, u16 *out_rate) {
    (void)priv;
    (void)in_rate;
    data_size = (u32)a2dp_media_get_total_data_len();

    if (data_size < g_bottom_size) {
        g_adjust_step += BT_DEC_RATE_STEP;
        if (g_adjust_step < 0) {
            g_adjust_step += BT_DEC_RATE_STEP * 2;
        }
    } else if (data_size > g_top_size) {
        g_adjust_step -= BT_DEC_RATE_STEP;
        if (g_adjust_step > 0) {
            g_adjust_step -= BT_DEC_RATE_STEP * 2;
        }
    } else if (g_adjust_step > 0) {
        g_adjust_step--;
    } else if (g_adjust_step < 0) {
        g_adjust_step++;
    }

    if (g_adjust_step < -BT_DEC_RATE_MAX) g_adjust_step = -BT_DEC_RATE_MAX;
    if (g_adjust_step >  BT_DEC_RATE_MAX) g_adjust_step =  BT_DEC_RATE_MAX;

    *out_rate = (u16)((int)*out_rate + (int)g_adjust_step);
    return 0;
}

static void bt_virtual_rx_task(void *priv) {
    struct audio_cbuf_t *v = (struct audio_cbuf_t *)priv;
    int16_t buf[256 * 2u];
    while (g_rx_run && v) {
        os_sem_post(v->wr_sem);
        int rlen = cbuf_read(v->cbuf, buf, sizeof(buf));
        if (rlen >= 4) {
            ring_push_stereo(buf, (uint32_t)rlen / 4u);
            continue;
        }
        if (v->end) {
            v->end = 2;
            os_sem_post(v->wr_sem);
            break;
        }
        os_sem_pend(v->rd_sem, 2);
    }
}

static void sbc_dec_event_handler(void *priv, int argc, int *argv) {
    (void)priv;
    (void)argc;
    if (argv[0] == AUDIO_SERVER_EVENT_END) {
        a2dp_codec_close();
    }
}

static void a2dp_codec_open(int media_type) {
    if (g_dec_server || media_type != A2DP_CODEC_SBC) {
        return;
    }
    void *srv = server_open("audio_server", "dec");
    if (!srv) {
        return;
    }
    server_register_event_handler(srv, NULL, sbc_dec_event_handler);

    union audio_req req = {0};
    req.dec.cmd            = AUDIO_DEC_OPEN;
    req.dec.dec_type       = "sbc";
    req.dec.volume         = 100;
    req.dec.output_buf     = NULL;
    req.dec.output_buf_len = 4 * 1024;
    req.dec.channel        = 2;
    req.dec.sample_rate    = 0;
    req.dec.force_sr       = FULLA_SAMPLE_RATE;
    req.dec.vfs_ops        = &bt_sbc_vfs_ops;
    req.dec.sample_source  = "virtual";
    req.dec.attr           = AUDIO_ATTR_REAL_TIME;
    req.dec.dec_sync       = bt_sync;

    g_a2dp_open = 1;
    g_ready = 0;
    if (server_request(srv, AUDIO_REQ_DEC, &req) != 0) {
        g_a2dp_open = 0;
        server_close(srv);
        return;
    }

    g_dec_server = srv;
    g_virtual_hdl = req.dec.virtual_audio;
    g_seqn = 0;
    g_adjust_step = 0;

    int total = a2dp_media_get_total_buffer_size();
    g_begin_size  = (u32)(total * 6 / 10);
    g_top_size    = (u32)(total / 2);
    g_bottom_size = (u32)(total * 3 / 10);

    ring_reset();
    g_rx_run = 1;
    if (g_virtual_hdl) {
        thread_fork("bt_pcm_rx", 18, 1024, 0, &g_rx_pid, bt_virtual_rx_task, g_virtual_hdl);
    }

    req.dec.cmd = AUDIO_DEC_START;
    server_request(g_dec_server, AUDIO_REQ_DEC, &req);
    g_bt_streaming = 1;
    fulla_wl82_notify_popup("BT AUDIO");
}

static void a2dp_codec_close(void) {
    g_a2dp_open = 0;
    g_bt_streaming = 0;
    g_rx_run = 0;

    if (g_virtual_hdl) {
        struct audio_cbuf_t *v = (struct audio_cbuf_t *)g_virtual_hdl;
        if (v->rd_sem) {
            os_sem_post(v->rd_sem);
        }
    }
    if (g_rx_pid) {
        thread_kill(&g_rx_pid, KILL_WAIT);
        g_rx_pid = 0;
    }
    if (g_dec_server) {
        union audio_req req = {0};
        req.dec.cmd = AUDIO_DEC_STOP;
        server_request(g_dec_server, AUDIO_REQ_DEC, &req);
        server_close(g_dec_server);
        g_dec_server = NULL;
    }
    g_virtual_hdl = NULL;
    media_stream_free();
    g_ready = 0;
    ring_reset();
}

#if BT_SUPPORT_MUSIC_VOL_SYNC
static void bt_set_music_device_volume(int volume) {
    if (volume == 0xff) {
        return;
    }
    if (volume < 0) volume = 0;
    if (volume > 127) volume = 127;
    g_bt_avrcp_vol = (float)volume / 127.0f;
}

static int phone_get_device_vol(void) {
    return (int)(g_bt_avrcp_vol * 127.0f + 0.5f);
}
#endif

static int bt_get_battery_value(void) {
    return 9;
}

static void bt_dut_api(u8 value) {
    (void)value;
    bredr_close_all_scan();
}

static void bt_read_remote_name(u8 status, u8 *addr, u8 *name) {
    (void)status;
    (void)addr;
    (void)name;
}

static void bt_music_info_cb(u8 type, u32 time, u8 *info, u16 len) {
    (void)type;
    (void)time;
    (void)info;
    (void)len;
}

static void bt_function_select_init(void) {
    __set_a2dp_auto_play_flag(1);
    __set_support_msbc_flag(0);
    __bt_set_update_battery_time(60);
    __set_page_timeout_value(8000);
    __set_super_timeout_value(8000);
    __set_simple_pair_flag(1);
    __set_simple_pair_param(3, 0, 2); /* NoInputNoOutput */
    void lmp_set_sniff_disable(void);
    lmp_set_sniff_disable();
}

static void bredr_handle_register(void) {
#if BT_SUPPORT_MUSIC_VOL_SYNC
    music_vol_change_handle_register(bt_set_music_device_volume, phone_get_device_vol);
#endif
    get_battery_value_register(bt_get_battery_value);
    bt_dut_test_handle_register(bt_dut_api);
    read_remote_name_handle_register(bt_read_remote_name);
    bt_music_info_handle_register(bt_music_info_cb);
}

static void bt_connection_enable(void) {
    if (g_bt_enabled) {
        return;
    }
    g_bt_enabled = 1;
    lmp_hci_write_local_name(FULLA_APP_NAME);
    get_remote_device_info_from_vm();
    bt_wait_phone_connect_control(1);
}

static int bt_status_handler(struct bt_event *bt) {
    switch (bt->event) {
        case BT_STATUS_INIT_OK:
            bt_connection_enable();
            break;
        case BT_STATUS_FIRST_CONNECTED:
        case BT_STATUS_SECOND_CONNECTED:
            g_bt_connected = 1;
            if (g_pair_timer_id) {
                sys_timeout_del(g_pair_timer_id);
                g_pair_timer_id = 0;
            }
            bt_wait_phone_connect_control(1);
            fulla_wl82_notify_popup("BT CONN");
            break;
        case BT_STATUS_FIRST_DISCONNECT:
        case BT_STATUS_SECOND_DISCONNECT:
            g_bt_connected = (get_total_connect_dev() > 0) ? 1 : 0;
            if (!g_bt_connected) {
                a2dp_codec_close();
                bt_wait_phone_connect_control(1);
                fulla_wl82_notify_popup("BT DISC");
            }
            break;
        case BT_STATUS_A2DP_MEDIA_START:
            if (!g_dec_server) {
                a2dp_codec_open((int)bt->value);
                if (g_dec_server) {
                    a2dp_drop_frame();
                }
            }
            break;
        case BT_STATUS_A2DP_MEDIA_STOP:
            a2dp_codec_close();
            break;
        default:
            break;
    }
    return 0;
}

static void bt_send_pair(u8 en) {
    user_send_cmd_prepare(USER_CTRL_PAIR, 1, &en);
}

static int bt_hci_handler(struct bt_event *bt) {
    switch (bt->event) {
        case HCI_EVENT_USER_CONFIRMATION_REQUEST:
        case HCI_EVENT_PIN_CODE_REQUEST:
            bt_send_pair(1);
            break;
        case HCI_EVENT_DISCONNECTION_COMPLETE:
            g_bt_connected = (get_total_connect_dev() > 0) ? 1 : 0;
            if (!g_bt_connected) {
                a2dp_codec_close();
            }
            bt_wait_phone_connect_control(1);
            break;
        case HCI_EVENT_CONNECTION_COMPLETE:
        case BTSTACK_EVENT_HCI_CONNECTIONS_DELETE:
            if (bt->value == ERROR_CODE_SUCCESS) {
                bt_wait_phone_connect_control(0);
                user_send_cmd_prepare(USER_CTRL_ALL_SNIFF_EXIT, 0, NULL);
            } else {
                bt_wait_phone_connect_control(1);
            }
            break;
        default:
            break;
    }
    return 0;
}

int fulla_bt_event_handler(struct sys_event *event) {
    if (!event || event->type != SYS_BT_EVENT) {
        return 0;
    }
    struct bt_event *bt = (struct bt_event *)event->payload;
    if (event->from == BT_EVENT_FROM_CON) {
        return bt_status_handler(bt);
    }
    if (event->from == BT_EVENT_FROM_HCI) {
        return bt_hci_handler(bt);
    }
    return 0;
}

void fulla_bt_init(void) {
    bt_function_select_init();
    bredr_handle_register();
    btstack_init();
}
