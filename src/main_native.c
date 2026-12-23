#include "yermuki.h"
#include <stdio.h>

extern int sceKernelUsleep(unsigned int microseconds);
extern int sceSystemServiceHideSplashScreen(void);
extern int sceSystemServiceLoadExec(const char *path, const char *const *argv);

extern unsigned int yermuki_btn_cross(void);
extern unsigned int yermuki_btn_options(void);
extern unsigned int yermuki_btn_up(void);
extern unsigned int yermuki_btn_down(void);

static void ps5_clean_exit(void)
{
    yermuki_pad_shutdown();
    yermuki_notify("Yermuki: closing cleanly...");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;)
        sceKernelUsleep(100000);
}

int main(void)
{
    yermuki_game_t games[YERMUKI_MAX_GAMES];
    int n, was_cross = 0, cursor = 0;
    unsigned int btn = 0;

    /* Скрываем стартовую заставку PS5 */
    sceSystemServiceHideSplashScreen();

    yermuki_notify(YERMUKI_TITLE_NAME " " YERMUKI_VERSION " Saturn shell");
    n = yermuki_scan_games(games, YERMUKI_MAX_GAMES);
    yermuki_menu_log(games, n);

    yermuki_assets_probe();
    yermuki_sound_probe();

    if (yermuki_pad_init() != 0) {
        yermuki_notify("pad failed");
        sceKernelUsleep(3000000);
        ps5_clean_exit();
    }

    yermuki_notify("CROSS=select  STICK/DPAD=move  OPTIONS=exit");

    for (;;) {
        if (yermuki_pad_poll(&btn) == 0) {
            if ((btn & yermuki_btn_options()) != 0)
                ps5_clean_exit();

            if ((btn & yermuki_btn_up()) != 0 && n > 0) {
                cursor = (cursor > 0) ? (cursor - 1) : (n - 1);
                yermuki_notify(games[cursor].name);
                sceKernelUsleep(180000);
            } else if ((btn & yermuki_btn_down()) != 0 && n > 0) {
                cursor = (cursor + 1) % n;
                yermuki_notify(games[cursor].name);
                sceKernelUsleep(180000);
            }

            if ((btn & yermuki_btn_cross()) != 0) {
                if (!was_cross && n > 0) {
                    char msg[80];
                    snprintf(msg, sizeof(msg), "select: %s", games[cursor].name);
                    yermuki_notify(msg);
                }
                was_cross = 1;
            } else {
                was_cross = 0;
            }
        }
        sceKernelUsleep(16000);
    }
    return 0;
}
