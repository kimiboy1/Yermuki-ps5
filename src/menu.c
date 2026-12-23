#include "yermuki.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>

#ifndef O_DIRECTORY
#define O_DIRECTORY 0x00020000
#endif

int getdents(int fd, char *buf, int nbytes);

struct ps5_dirent {
    uint32_t d_fileno;
    uint16_t d_reclen;
    uint8_t  d_type;
    uint8_t  d_namlen;
    char     d_name[256];
};

int yermuki_scan_games(yermuki_game_t *out, int max_count)
{
    int fd;
    char buf[4096];
    int nread;
    int n = 0;

    if (!out || max_count <= 0) return 0;

    fd = open(YERMUKI_GAMES_DIR, O_RDONLY | O_DIRECTORY, 0);
    if (fd < 0) {
        /* demo entries so menu is never empty on first boot */
        snprintf(out[0].name, YERMUKI_NAME_LEN, "(demo) Panzer Dragoon");
        if (max_count > 1)
            snprintf(out[1].name, YERMUKI_NAME_LEN, "(demo) NiGHTS");
        return max_count > 1 ? 2 : 1;
    }

    while (n < max_count && (nread = getdents(fd, buf, sizeof(buf))) > 0) {
        int pos = 0;
        while (pos < nread && n < max_count) {
            struct ps5_dirent *e = (struct ps5_dirent *)(buf + pos);
            if (e->d_reclen == 0)
                break;

            if (e->d_fileno != 0 && e->d_name[0] != '.') {
                snprintf(out[n].name, YERMUKI_NAME_LEN, "%s", e->d_name);
                n++;
            }
            pos += e->d_reclen;
        }
    }

    close(fd);
    return n;
}

void yermuki_menu_log(const yermuki_game_t *games, int count)
{
    int i;
    printf("[Yermuki] === menu (%d) ===\n", count);
    for (i = 0; i < count; i++)
        printf("[Yermuki]  %2d. %s\n", i + 1, games[i].name);
    printf("[Yermuki] === end menu ===\n");
    fflush(stdout);
}
