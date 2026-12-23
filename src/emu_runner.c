#include <pthread.h>
#include <stdatomic.h>
#include "libretro.h"
#include "ui_ps5.h"
#include "yermuki.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdarg.h>

extern void retro_init(void);
extern void retro_deinit(void);
extern void retro_set_environment(retro_environment_t);
extern void retro_set_video_refresh(retro_video_refresh_t);
extern void retro_set_audio_sample(retro_audio_sample_t);
extern void retro_set_audio_sample_batch(retro_audio_sample_batch_t);
extern void retro_set_input_poll(retro_input_poll_t);
extern void retro_set_input_state(retro_input_state_t);
extern void retro_get_system_av_info(struct retro_system_av_info *info);
extern bool retro_load_game(const struct retro_game_info *game);
extern void retro_unload_game(void);
extern void retro_run(void);
extern void retro_reset(void);

extern int sceKernelLoadStartModule(const char *path, size_t args, const void *argp, uint32_t flags, void *opt, int *res);
extern int sceUserServiceInitialize(void *initParams);
extern int sceUserServiceGetInitialUser(int32_t *userId);
extern int sceAudioOutInit(void);
extern int sceAudioOutOpen(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format);
extern int sceAudioOutOutput(int32_t port, const void *samples);
extern int sceAudioOutClose(int32_t port);

extern unsigned int yermuki_btn_cross(void);
extern unsigned int yermuki_btn_circle(void);
extern unsigned int yermuki_btn_square(void);
extern unsigned int yermuki_btn_triangle(void);
extern unsigned int yermuki_btn_options(void);
extern unsigned int yermuki_btn_up(void);
extern unsigned int yermuki_btn_down(void);
extern unsigned int yermuki_btn_left(void);
extern unsigned int yermuki_btn_right(void);

#define BTN_L1 0x00000400u
#define BTN_R1 0x00000800u
#define BTN_L2 0x00000100u
#define BTN_R2 0x00000200u
#define EMU_AUDIO_GRAIN 1024
#define AUDIO_ALREADY_INITIALISED ((int)0x8026000e)
#define RING_FRAMES 16384
#define RING_MASK (RING_FRAMES - 1)

static int g_pixel_fmt = RETRO_PIXEL_FORMAT_RGB565;
static unsigned int g_emu_btn = 0;
static int g_emu_map = 0;
static int g_wide_16_9 = 0;
static int g_smooth = 0;
static char g_last_err[256] = {0};

static int32_t g_emu_audio_port = -1;
static uint32_t g_core_rate = 44100;
static int16_t g_ring[RING_FRAMES * 2];
static atomic_uint g_r_head;
static atomic_uint g_r_tail;
static pthread_t g_emu_athr;
static atomic_bool g_emu_arun;
static uint32_t g_resample_acc = 0;
static int16_t g_prev_l = 0, g_prev_r = 0;

static void *emu_audio_thread(void *arg) {
    (void)arg;
    static int16_t out_grain[EMU_AUDIO_GRAIN * 2] __attribute__((aligned(64)));

    while (atomic_load(&g_emu_arun)) {
        unsigned int tail = atomic_load_explicit(&g_r_tail, memory_order_relaxed);
        unsigned int head = atomic_load_explicit(&g_r_head, memory_order_acquire);
        unsigned int avail = (head - tail) & RING_MASK;

        if (avail >= EMU_AUDIO_GRAIN) {
            for (int i = 0; i < EMU_AUDIO_GRAIN; i++) {
                unsigned int pos = (tail + (unsigned int)i) & RING_MASK;
                out_grain[i * 2 + 0] = g_ring[pos * 2 + 0];
                out_grain[i * 2 + 1] = g_ring[pos * 2 + 1];
            }
            atomic_store_explicit(&g_r_tail, (tail + EMU_AUDIO_GRAIN) & RING_MASK, memory_order_release);
            sceAudioOutOutput(g_emu_audio_port, out_grain);
        } else {
            /* Ждем накопления буфера без щелчков */
            usleep(2000);
        }
    }
    (void)sceAudioOutOutput(g_emu_audio_port, NULL);
    return NULL;
}

static void emu_audio_init(uint32_t sample_rate) {
    g_core_rate = (sample_rate >= 8000 && sample_rate <= 96000) ? sample_rate : 44100;
    g_resample_acc = 0;
    g_prev_l = 0;
    g_prev_r = 0;
    atomic_store(&g_r_head, 0);
    atomic_store(&g_r_tail, 0);

    sceKernelLoadStartModule("/system/common/lib/libSceAudioOut.sprx", 0, NULL, 0, NULL, NULL);
    int32_t user_id = 0xff;
    sceUserServiceInitialize(NULL);
    sceUserServiceGetInitialUser(&user_id);

    int init = sceAudioOutInit();
    if (init < 0 && init != AUDIO_ALREADY_INITIALISED) return;

    g_emu_audio_port = sceAudioOutOpen(user_id, 0, 0, EMU_AUDIO_GRAIN, 48000, 1);
    if (g_emu_audio_port < 0) g_emu_audio_port = sceAudioOutOpen(0xff, 0, 0, EMU_AUDIO_GRAIN, 48000, 1);
    if (g_emu_audio_port < 0) {
        g_emu_audio_port = -1;
        return;
    }

    atomic_store(&g_emu_arun, true);
    if (pthread_create(&g_emu_athr, NULL, emu_audio_thread, NULL) != 0) {
        atomic_store(&g_emu_arun, false);
        sceAudioOutClose(g_emu_audio_port);
        g_emu_audio_port = -1;
    }
}

static void emu_audio_shutdown(void) {
    if (g_emu_audio_port < 0) return;
    atomic_store(&g_emu_arun, false);
    pthread_join(g_emu_athr, NULL);
    sceAudioOutClose(g_emu_audio_port);
    g_emu_audio_port = -1;
}

static void emu_audio_push(const int16_t *data, size_t frames) {
    if (g_emu_audio_port < 0 || !data || frames == 0) return;

    uint32_t step = (g_core_rate << 16) / 48000u;
    unsigned int head = atomic_load_explicit(&g_r_head, memory_order_relaxed);
    unsigned int tail = atomic_load_explicit(&g_r_tail, memory_order_acquire);

    size_t idx = 0;
    while (idx < frames) {
        unsigned int next_head = (head + 1) & RING_MASK;
        if (next_head == tail) break; /* буфер полон */

        int16_t cur_l = data[idx * 2 + 0];
        int16_t cur_r = data[idx * 2 + 1];
        uint32_t frac = g_resample_acc & 0xFFFFu;

        /* Линейная интерполяция сэмплов убирает высокочастотный треск при 44.1 -> 48 кГц */
        int32_t out_l = g_prev_l + (((int32_t)(cur_l - g_prev_l) * (int32_t)frac) >> 16);
        int32_t out_r = g_prev_r + (((int32_t)(cur_r - g_prev_r) * (int32_t)frac) >> 16);

        g_ring[head * 2 + 0] = (int16_t)out_l;
        g_ring[head * 2 + 1] = (int16_t)out_r;
        head = next_head;

        g_resample_acc += step;
        uint32_t adv = g_resample_acc >> 16;
        g_resample_acc &= 0xFFFFu;
        if (adv > 0) {
            g_prev_l = cur_l;
            g_prev_r = cur_r;
            idx += adv;
        }
    }
    atomic_store_explicit(&g_r_head, head, memory_order_release);
}

static void core_log(enum retro_log_level level, const char *fmt, ...) {
    if (level >= RETRO_LOG_ERROR && fmt) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(g_last_err, sizeof(g_last_err), fmt, ap);
        va_end(ap);
    }
}

static bool core_env(unsigned cmd, void *data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
            *(const char **)data = "/data/yermuki/bios";
            return true;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            *(const char **)data = "/data/yermuki/saves";
            return true;
        case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY:
            *(const char **)data = "/data/yermuki/bios";
            return true;
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            int fmt = *(const int *)data;
            if (fmt == RETRO_PIXEL_FORMAT_XRGB8888 || fmt == RETRO_PIXEL_FORMAT_RGB565) {
                g_pixel_fmt = fmt;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: {
            struct retro_log_callback *cb = (struct retro_log_callback *)data;
            cb->log = core_log;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            *(bool *)data = true;
            return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
            *(bool *)data = false;
            return true;
        default:
            return false;
    }
}

static void core_video(const void *data, unsigned width, unsigned height, size_t pitch) {
    if (!data) return;
    ui_blit_fb(data, width, height, (unsigned long)pitch, g_pixel_fmt == RETRO_PIXEL_FORMAT_XRGB8888, g_wide_16_9, g_smooth);
    ui_present();
}

static void core_audio_sample(int16_t left, int16_t right) {
    int16_t pair[2] = {left, right};
    emu_audio_push(pair, 1);
}

static size_t core_audio_batch(const int16_t *data, size_t frames) {
    emu_audio_push(data, frames);
    return frames;
}

static void core_input_poll(void) {
    yermuki_pad_poll(&g_emu_btn);
}

static int16_t core_input_state(unsigned port, unsigned device, unsigned index, unsigned id) {
    (void)index;
    if (port != 0 || device != RETRO_DEVICE_JOYPAD) return 0;

    unsigned int b = g_emu_btn;
    unsigned int btn_a, btn_b, btn_c, btn_x, btn_y, btn_z;

    if (g_emu_map == 1) {
        btn_a = yermuki_btn_cross();  btn_b = yermuki_btn_circle();   btn_c = BTN_R1;
        btn_x = yermuki_btn_square(); btn_y = yermuki_btn_triangle(); btn_z = BTN_L1;
    } else if (g_emu_map == 2) {
        btn_a = yermuki_btn_cross();  btn_b = yermuki_btn_square();   btn_c = yermuki_btn_circle();
        btn_x = yermuki_btn_triangle(); btn_y = BTN_L1;               btn_z = BTN_R1;
    } else {
        btn_a = yermuki_btn_square(); btn_b = yermuki_btn_cross();    btn_c = yermuki_btn_circle();
        btn_x = yermuki_btn_triangle(); btn_y = BTN_L1;               btn_z = BTN_R1;
    }

    switch (id) {
        case RETRO_DEVICE_ID_JOYPAD_UP:     return (b & yermuki_btn_up()) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_DOWN:   return (b & yermuki_btn_down()) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_LEFT:   return (b & yermuki_btn_left()) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_RIGHT:  return (b & yermuki_btn_right()) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_START:  return (b & yermuki_btn_options()) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_B:      return (b & btn_a) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_A:      return (b & btn_b) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_R:      return (b & btn_c) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_Y:      return (b & btn_x) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_X:      return (b & btn_y) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_L:      return (b & btn_z) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_L2:     return (b & BTN_L2) ? 1 : 0;
        case RETRO_DEVICE_ID_JOYPAD_R2:     return (b & BTN_R2) ? 1 : 0;
        default: return 0;
    }
}

static int show_pause_menu(void) {
    int p_cur = 0;
    unsigned int prev = g_emu_btn;
    usleep(150000);

    for (;;) {
        unsigned int cur = 0;
        yermuki_pad_poll(&cur);
        unsigned int pressed = cur & ~prev;
        prev = cur;

        if (pressed & yermuki_btn_up())   p_cur = (p_cur + 4) % 5;
        if (pressed & yermuki_btn_down()) p_cur = (p_cur + 1) % 5;
        if (pressed & yermuki_btn_circle()) { g_emu_btn = cur; return 0; }
        if (pressed & (yermuki_btn_cross() | yermuki_btn_right() | yermuki_btn_left())) {
            if (p_cur == 0 && (pressed & yermuki_btn_cross())) { g_emu_btn = cur; return 0; }
            else if (p_cur == 1) g_wide_16_9 = !g_wide_16_9;
            else if (p_cur == 2) g_smooth = !g_smooth;
            else if (p_cur == 3 && (pressed & yermuki_btn_cross())) { retro_reset(); g_emu_btn = cur; return 0; }
            else if (p_cur == 4 && (pressed & yermuki_btn_cross())) return 1;
        }

        int px = 560, py = 230, pw = 800, ph = 600;
        ui_draw_panel(px, py, pw, ph, 1);
        ui_draw_text(px + 250, py + 34, 4, "PAUSE MENU", 0xFFFFFFFFu);

        char o1[64], o2[64];
        snprintf(o1, sizeof(o1), "Aspect Ratio: %s", g_wide_16_9 ? "16:9 (Full)" : "4:3 (Original)");
        snprintf(o2, sizeof(o2), "Graphics Filter: %s", g_smooth ? "Smooth (Bilinear)" : "Sharp (Nearest)");
        const char *items[5] = {"Resume Game", o1, o2, "Reset Console", "Exit to Main Menu"};

        for (int i = 0; i < 5; i++) {
            int iy = py + 115 + i * 86;
            ui_draw_panel(px + 45, iy, pw - 90, 70, i == p_cur);
            ui_draw_text(px + 80, iy + 22, 3, items[i], (i == p_cur) ? 0xFFFFFFFFu : 0xFFFFD878u);
        }
        ui_present();
        usleep(16000);
    }
}

int yermuki_run_game(const char *path, int saturn_map) {
    g_emu_map = saturn_map;
    g_pixel_fmt = RETRO_PIXEL_FORMAT_RGB565;
    g_last_err[0] = 0;

    retro_set_environment(core_env);
    retro_set_video_refresh(core_video);
    retro_set_audio_sample(core_audio_sample);
    retro_set_audio_sample_batch(core_audio_batch);
    retro_set_input_poll(core_input_poll);
    retro_set_input_state(core_input_state);
    retro_init();

    struct retro_game_info info;
    memset(&info, 0, sizeof(info));
    info.path = path;

    if (!retro_load_game(&info)) {
        retro_deinit();
        if (g_last_err[0]) yermuki_notify(g_last_err);
        else yermuki_notify("Ошибка загрузки / проверьте BIOS в /data/yermuki/bios");
        return -1;
    }

    struct retro_system_av_info av;
    memset(&av, 0, sizeof(av));
    retro_get_system_av_info(&av);
    emu_audio_init((uint32_t)av.timing.sample_rate);

    for (;;) {
        retro_run();
        if ((g_emu_btn & yermuki_btn_options()) && (g_emu_btn & (BTN_L1 | BTN_R1))) {
            if (show_pause_menu() != 0) break;
        }
    }

    emu_audio_shutdown();
    retro_unload_game();
    retro_deinit();
    return 0;
}
