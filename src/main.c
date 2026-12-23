/*
 * Yermuki PS5 — Title ID PPSA12134
 * Payload entry for elfldr :9021 (Phase A).
 * Later: native title folder /data/homebrew/PPSA12134/
 */
#include "yermuki.h"
#include <stdio.h>
#include <unistd.h>

int main(void)
{
    yermuki_game_t games[YERMUKI_MAX_GAMES];
    int n;

    printf("\n========== %s (%s) %s ==========\n",
           YERMUKI_TITLE_NAME, YERMUKI_TITLE_ID, YERMUKI_VERSION);
    yermuki_notify(YERMUKI_TITLE_NAME " " YERMUKI_VERSION " [" YERMUKI_TITLE_ID "]");

    n = yermuki_scan_games(games, YERMUKI_MAX_GAMES);
    yermuki_menu_log(games, n);

    yermuki_notify("Menu scan done — check klog");
    printf("[Yermuki] titleId=%s data=%s\n", YERMUKI_TITLE_ID, YERMUKI_DATA_DIR);
    printf("[Yermuki] idle 3s then exit\n");
    fflush(stdout);
    sleep(3);

    printf("[Yermuki] exit\n");
    fflush(stdout);
    return 0;
}
