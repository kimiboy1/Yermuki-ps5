#include "yermuki.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>

#ifndef O_DIRECTORY
#define O_DIRECTORY 0x00020000
#endif

extern int getdents(int fd, char *buf, int nbytes);
struct snd_dirent {
    uint32_t d_fileno;
    uint16_t d_reclen;
    uint8_t  d_type;
    uint8_t  d_namlen;
    char     d_name[256];
};

extern int sceKernelLoadStartModule(const char *path, size_t args, const void *argp, uint32_t flags, void *opt, int *res);
extern int sceUserServiceInitialize(void *initParams);
extern int sceUserServiceGetInitialUser(int32_t *userId);
extern int sceAudioOutInit(void);
extern int sceAudioOutOpen(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format);
extern int sceAudioOutOutput(int32_t port, const void *samples);
extern int sceAudioOutClose(int32_t port);

#define AUDIO_GRAIN 512
#define AUDIO_ALREADY_INITIALISED ((int)0x8026000e)
#define MAX_PCM_BYTES (48 * 1024 * 1024)

static uint8_t *g_pcm_buf = NULL;
static size_t g_pcm_len = 0;
static uint32_t g_wav_rate = 48000;
static uint16_t g_wav_ch = 2;

static int32_t g_port = -1;
static pthread_t g_thr;
static atomic_bool g_run;

#define MAX_TRACKS 32
static char g_track_paths[MAX_TRACKS][512];
static char g_track_names[MAX_TRACKS][128];
static int  g_num_tracks = 0;
static int  g_cur_track = 0;

static void add_wav_if_exists(const char *path, const char *label) {
    if (g_num_tracks >= MAX_TRACKS) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fclose(f);
    snprintf(g_track_paths[g_num_tracks], 512, "%s", path);
    snprintf(g_track_names[g_num_tracks], 128, "%s", label);
    g_num_tracks++;
}

static void scan_wav_folder(const char *dir) {
    int fd = open(dir, O_RDONLY | O_DIRECTORY, 0);
    if (fd < 0) return;
    char dbuf[4096];
    int nread;
    while (g_num_tracks < MAX_TRACKS && (nread = getdents(fd, dbuf, sizeof(dbuf))) > 0) {
        int pos = 0;
        while (pos < nread && g_num_tracks < MAX_TRACKS) {
            struct snd_dirent *e = (struct snd_dirent *)(dbuf + pos);
            if (e->d_reclen == 0) break;
            if (e->d_fileno != 0 && e->d_name[0] != '.' && e->d_type != 4) {
                const char *dot = strrchr(e->d_name, '.');
                if (dot && strcasecmp(dot, ".wav") == 0) {
                    /* Пропускаем уже добавленные стандартные треки */
                    if (strcmp(e->d_name, "snd0_src.wav") != 0 &&
                        strcmp(e->d_name, "saturn_space.wav") != 0 &&
                        strcmp(e->d_name, "cyber_chill.wav") != 0 &&
                        strcmp(e->d_name, "retro_crystal.wav") != 0) {
                        snprintf(g_track_paths[g_num_tracks], 512, "%s/%s", dir, e->d_name);
                        snprintf(g_track_names[g_num_tracks], 128, "%s", e->d_name);
                        g_num_tracks++;
                    }
                }
            }
            pos += e->d_reclen;
        }
    }
    close(fd);
}

static void init_playlist(void) {
    if (g_num_tracks > 0) return;
    snprintf(g_track_names[0], 128, "Off (Muted)");
    g_track_paths[0][0] = '\0';
    g_num_tracks = 1;

    add_wav_if_exists("/app0/sount/snd0_src.wav", "Default Theme (snd0_src)");
    add_wav_if_exists("/app0/sount/saturn_space.wav", "Saturn Space Ambient");
    add_wav_if_exists("/app0/sount/cyber_chill.wav", "Cyber Chill Synth");
    add_wav_if_exists("/app0/sount/retro_crystal.wav", "Retro Crystal Arp");
    scan_wav_folder("/app0/sount");
    scan_wav_folder("/data/yermuki/music");

    if (g_num_tracks > 1) g_cur_track = 1;
}

static int load_wav_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    uint8_t riff[12];
    if (fread(riff, 1, 12, f) < 12 || memcmp(riff, "RIFF", 4) != 0 || memcmp(riff + 8, "WAVE", 4) != 0) {
        fclose(f); return -1;
    }
    int got_fmt = 0;
    while (!feof(f)) {
        uint8_t chdr[8];
        if (fread(chdr, 1, 8, f) < 8) break;
        uint32_t csize = chdr[4] | (chdr[5] << 8) | (chdr[6] << 16) | (chdr[7] << 24);
        if (memcmp(chdr, "fmt ", 4) == 0 && csize >= 16) {
            uint8_t fmt[16];
            if (fread(fmt, 1, 16, f) < 16) break;
            g_wav_ch   = fmt[2] | (fmt[3] << 8);
            g_wav_rate = fmt[4] | (fmt[5] << 8) | (fmt[6] << 16) | (fmt[7] << 24);
            if (csize > 16) fseek(f, (long)(csize - 16), SEEK_CUR);
            got_fmt = 1;
        } else if (memcmp(chdr, "data", 4) == 0 && got_fmt) {
            size_t to_read = (csize > MAX_PCM_BYTES) ? MAX_PCM_BYTES : csize;
            g_pcm_len = fread(g_pcm_buf, 1, to_read, f);
            fclose(f);
            if (g_wav_rate < 8000 || g_wav_rate > 96000) g_wav_rate = 48000;
            if (g_wav_ch != 1 && g_wav_ch != 2) g_wav_ch = 2;
            return (g_pcm_len > 0) ? 0 : -1;
        } else {
            fseek(f, (long)((csize + 1) & ~1u), SEEK_CUR);
        }
    }
    fclose(f);
    return -1;
}

static void *audio_main(void *unused) {
    (void)unused;
    static int16_t grain[AUDIO_GRAIN * 2] __attribute__((aligned(64)));
    size_t pos = 0;
    uint32_t step = (g_wav_rate << 16) / 48000u;
    uint32_t acc = 0;
    size_t total_frames = g_pcm_len / (g_wav_ch == 1 ? 2 : 4);

    while (atomic_load(&g_run)) {
        if (total_frames > 0) {
            const int16_t *src = (const int16_t *)g_pcm_buf;
            for (int i = 0; i < AUDIO_GRAIN; i++) {
                if (g_wav_ch == 1) {
                    int16_t s = src[pos];
                    grain[i * 2 + 0] = s;
                    grain[i * 2 + 1] = s;
                } else {
                    grain[i * 2 + 0] = src[pos * 2 + 0];
                    grain[i * 2 + 1] = src[pos * 2 + 1];
                }
                acc += step;
                pos += (acc >> 16);
                acc &= 0xFFFFu;
                if (pos >= total_frames) pos = 0;
            }
        } else {
            memset(grain, 0, sizeof(grain));
        }
        if (sceAudioOutOutput(g_port, grain) < 0) usleep(5000);
    }
    (void)sceAudioOutOutput(g_port, NULL);
    return NULL;
}

void yermuki_sound_start(void) {
    if (g_port >= 0) return;
    init_playlist();
    if (g_cur_track <= 0 || g_cur_track >= g_num_tracks) return;

    if (!g_pcm_buf) g_pcm_buf = (uint8_t *)malloc(MAX_PCM_BYTES);
    if (!g_pcm_buf) return;

    if (load_wav_file(g_track_paths[g_cur_track]) != 0) return;

    sceKernelLoadStartModule("/system/common/lib/libSceAudioOut.sprx", 0, NULL, 0, NULL, NULL);
    int32_t user_id = 0xff;
    sceUserServiceInitialize(NULL);
    sceUserServiceGetInitialUser(&user_id);

    int init = sceAudioOutInit();
    if (init < 0 && init != AUDIO_ALREADY_INITIALISED) return;

    g_port = sceAudioOutOpen(user_id, 0, 0, AUDIO_GRAIN, 48000, 1);
    if (g_port < 0) g_port = sceAudioOutOpen(0xff, 0, 0, AUDIO_GRAIN, 48000, 1);
    if (g_port < 0) { g_port = -1; return; }

    atomic_store(&g_run, true);
    if (pthread_create(&g_thr, NULL, audio_main, NULL) != 0) {
        atomic_store(&g_run, false);
        sceAudioOutClose(g_port);
        g_port = -1;
    }
}

void yermuki_sound_stop(void) {
    if (g_port < 0) return;
    atomic_store(&g_run, false);
    pthread_join(g_thr, NULL);
    sceAudioOutClose(g_port);
    g_port = -1;
}

const char *yermuki_sound_current_name(void) {
    init_playlist();
    return g_track_names[g_cur_track];
}

void yermuki_sound_next_track(int dir) {
    init_playlist();
    if (g_num_tracks <= 1) return;
    yermuki_sound_stop();
    g_cur_track = (g_cur_track + dir + g_num_tracks) % g_num_tracks;
    if (g_cur_track > 0) yermuki_sound_start();
}
