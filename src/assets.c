/*
 * Probe /app0/assets and sound file. Native title: package root is /app0.
 */
#include "yermuki.h"
#include <stdio.h>
#include <string.h>

static int file_size(const char *path, long *out_sz)
{
    FILE *f = fopen(path, "rb");
    long sz;
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    sz = ftell(f);
    fclose(f);
    if (out_sz) *out_sz = sz;
    return 0;
}

int yermuki_assets_probe(void)
{
    static const char *names[] = {
        "icon_games.png",
        "icon_settings.png",
        "icon_play.png",
        "icon_folder.png",
        "btn_cross.png",
        "btn_circle.png",
        "btn_triangle.png",
        "btn_square.png",
        NULL
    };
    char path[256];
    char msg[96];
    long sz;
    int ok = 0, fail = 0, i;

    for (i = 0; names[i]; i++) {
        snprintf(path, sizeof(path), "%s/%s", YERMUKI_ASSETS, names[i]);
        if (file_size(path, &sz) == 0) {
            ok++;
        } else {
            fail++;
        }
    }
    snprintf(msg, sizeof(msg), "assets: %d ok, %d miss (/app0/assets)", ok, fail);
    yermuki_notify(msg);
    return fail == 0 ? 0 : -1;
}

int yermuki_sound_probe(void)
{
    FILE *f;
    unsigned char hdr[44];
    char msg[96];
    long sz;
    unsigned int rate = 0, channels = 0, bits = 0;

    if (file_size(YERMUKI_SOUND, &sz) != 0) {
        /* also try typo-free path if user renames folder later */
        if (file_size("/app0/sound/snd0_src.wav", &sz) != 0) {
            yermuki_notify("sound: wav not found under /app0/sount");
            return -1;
        }
    }

    f = fopen(YERMUKI_SOUND, "rb");
    if (!f) f = fopen("/app0/sound/snd0_src.wav", "rb");
    if (!f) {
        yermuki_notify("sound: open failed");
        return -1;
    }
    if (fread(hdr, 1, 44, f) < 44) {
        fclose(f);
        yermuki_notify("sound: short header");
        return -1;
    }
    fclose(f);

    if (hdr[0]=='R' && hdr[1]=='I' && hdr[2]=='F' && hdr[3]=='F') {
        channels = hdr[22] | (hdr[23] << 8);
        rate = hdr[24] | (hdr[25]<<8) | (hdr[26]<<16) | (hdr[27]<<24);
        bits = hdr[34] | (hdr[35] << 8);
        snprintf(msg, sizeof(msg), "sound: WAV %ldB %uHz %uch %ubit",
                 sz, rate, channels, bits);
    } else {
        snprintf(msg, sizeof(msg), "sound: file %ldB (not RIFF?)", sz);
    }
    yermuki_notify(msg);
    return 0;
}
