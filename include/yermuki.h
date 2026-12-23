#ifndef YERMUKI_H
#define YERMUKI_H

#include <stddef.h>

#define YERMUKI_VERSION   "v1.0.0-alpha"
#define YERMUKI_TITLE_ID  "PPSA12134"
#define YERMUKI_TITLE_NAME "Yermuki"
#define YERMUKI_GAMES_DIR "/data/yermuki/games"
#define YERMUKI_DATA_DIR  "/data/yermuki"
#define YERMUKI_APP0      "/app0"
#define YERMUKI_ASSETS    "/app0/assets"
#define YERMUKI_SOUND     "/app0/sount/snd0_src.wav"
#define YERMUKI_MAX_GAMES 64
#define YERMUKI_NAME_LEN  256

typedef struct {
    char name[YERMUKI_NAME_LEN];
} yermuki_game_t;

void yermuki_notify(const char *msg);
int  yermuki_scan_games(yermuki_game_t *out, int max_count);
void yermuki_menu_log(const yermuki_game_t *games, int count);

/* Phase B */
int  yermuki_pad_init(void);
void yermuki_pad_shutdown(void);
int  yermuki_pad_poll(unsigned int *buttons_out); /* 0=ok */
int  yermuki_assets_probe(void);   /* fopen icons, report via notify */
int  yermuki_sound_probe(void);    /* fopen wav, report size */

#endif
