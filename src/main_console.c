#include <errno.h>
#include <strings.h>
#include "ui_ps5.h"
#include "yermuki.h"
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>

extern void yermuki_sound_start(void);
extern void yermuki_sound_stop(void);
extern const char *yermuki_sound_current_name(void);
extern void yermuki_sound_next_track(int dir);
extern unsigned int yermuki_btn_cross(void);
extern unsigned int yermuki_btn_circle(void);
extern unsigned int yermuki_btn_triangle(void);
extern unsigned int yermuki_btn_r3(void);
extern unsigned int yermuki_btn_up(void);
extern unsigned int yermuki_btn_down(void);
extern unsigned int yermuki_btn_left(void);
extern unsigned int yermuki_btn_right(void);

#define COL_WHITE   0xFFFFFFFFu
#define COL_CYAN    0xFFFFD878u
#define COL_BLUE_HI 0xFFFFB050u
#define COL_MUTED   0xFFC8A890u
#define COL_GOLD    0xFF60D8FFu

typedef struct {
    char name[256];
    int is_dir;
    long size_mb;
} entry_t;

static entry_t g_entries[128];
static int g_nentries = 0;
static char g_cur_dir[512] = "/data/yermuki/games";

static void load_dir(const char *path) {
    g_nentries = 0;
    snprintf(g_cur_dir, sizeof(g_cur_dir), "%s", path);

    snprintf(g_entries[0].name, 256, "..");
    g_entries[0].is_dir = 1;
    g_entries[0].size_mb = 0;
    g_nentries = 1;

    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *e;
    while (g_nentries < 128 && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        char full[768];
        snprintf(full, sizeof(full), "%s/%s", path, e->d_name);
        struct stat st;
        int is_d = (e->d_type == DT_DIR) ? 1 : 0;
        long mb = 0;
        if (stat(full, &st) == 0) {
            is_d = S_ISDIR(st.st_mode) ? 1 : is_d;
            mb = (long)(st.st_size / (1024 * 1024));
        }
        snprintf(g_entries[g_nentries].name, 256, "%s", e->d_name);
        g_entries[g_nentries].is_dir = is_d;
        g_entries[g_nentries].size_mb = mb;
        g_nentries++;
    }
    closedir(d);
}

static void go_parent_dir(void) {
    char *slash = strrchr(g_cur_dir, '/');
    if (slash && slash != g_cur_dir) {
        *slash = '\0';
                load_dir(g_cur_dir);
    }
}

static int g_swap_xo = 0;      /* 0: X=OK / O=Back, 1: O=OK / X=Back */
static int g_saturn_map = 0;   /* 0: Standard, 1: Arcade, 2: Alt */

static unsigned int btn_ok(void)   { return g_swap_xo ? yermuki_btn_circle() : yermuki_btn_cross(); }
static unsigned int btn_back(void) { return g_swap_xo ? yermuki_btn_cross() : yermuki_btn_circle(); }

static int is_game_ext(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    return (strcasecmp(dot, ".cue") == 0 || strcasecmp(dot, ".iso") == 0 ||
            strcasecmp(dot, ".chd") == 0 || strcasecmp(dot, ".bin") == 0 ||
            strcasecmp(dot, ".img") == 0 || strcasecmp(dot, ".mds") == 0 ||
            strcasecmp(dot, ".ccd") == 0 || strcasecmp(dot, ".zip") == 0);
}

static int count_games_dir(const char *path) {
    int cnt = 0;
    DIR *d = opendir(path);
    if (!d) return 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || e->d_type == DT_DIR) continue;
        if (is_game_ext(e->d_name)) cnt++;
    }
    closedir(d);
    return cnt;
}

static int get_total_games(void) {
    return count_games_dir("/data/yermuki/games") + count_games_dir("/mnt/usb0");
}

extern int yermuki_run_game(const char *path, int saturn_map, int bios_mode, const char *bios_file);


static char g_bios_files[16][128];
static int  g_nbios = 0;
static int  g_bios_cur = 0;

static void scan_bios_dir(void) {
    snprintf(g_bios_files[0], 128, "Auto (Detect Region)");
    snprintf(g_bios_files[1], 128, "Japan (sega_101.bin)");
    snprintf(g_bios_files[2], 128, "USA / EU (mpr-17933.bin)");
    g_nbios = 3;
    DIR *d = opendir("/data/yermuki/bios");
    if (d) {
        struct dirent *e;
        while (g_nbios < 16 && (e = readdir(d)) != NULL) {
            if (e->d_name[0] == '.' || e->d_type == DT_DIR) continue;
            snprintf(g_bios_files[g_nbios], 128, "%s", e->d_name);
            g_nbios++;
        }
        closedir(d);
    }
    if (g_bios_cur >= g_nbios) g_bios_cur = 0;
}

static int get_selected_bios_mode(void) {
    if (g_bios_cur <= 0 || g_bios_cur >= g_nbios) return 0;
    if (strstr(g_bios_files[g_bios_cur], "101") || strstr(g_bios_files[g_bios_cur], "jp") || strstr(g_bios_files[g_bios_cur], "JP")) return 1;
    return 2;
}

int main(void) {
    mkdir("/data/yermuki", 0777);
    mkdir("/data/yermuki/games", 0777);
    mkdir("/data/yermuki/bios", 0777);
    mkdir("/data/yermuki/saves", 0777);
    mkdir("/data/yermuki/cheats", 0777);
    mkdir("/data/yermuki/music", 0777);

    if (ui_init() != 0) {
        yermuki_notify("ui_init failed");
        for (;;) usleep(1000000);
    }
    yermuki_pad_init();
    yermuki_sound_start();

    ui_img_t *ic_fold  = ui_load_png("/app0/assets/icon_folder.png");
    ui_img_t *ic_games = ui_load_png("/app0/assets/icon_games.png");
    ui_img_t *ic_play  = ui_load_png("/app0/assets/icon_play.png");
    ui_img_t *ic_sett  = ui_load_png("/app0/assets/icon_settings.png");
    ui_img_t *btn_dpad = ui_load_png("/app0/assets/btn_dpad.png");
    ui_img_t *btn_x    = ui_load_png("/app0/assets/btn_cross.png");
    ui_img_t *btn_o    = ui_load_png("/app0/assets/btn_circle.png");
    ui_img_t *btn_tri  = ui_load_png("/app0/assets/btn_triangle.png");
    ui_img_t *btn_r3   = ui_load_png("/app0/assets/btn_r3.png");
    ui_img_t *bg_img   = ui_load_png("/app0/assets/menu_bg.bmp");
    ui_img_t *logo_img = ui_load_png("/app0/assets/logo.bmp");

    int left_cur = 1;  /* 0=USB1, 1=HDD0, 2=RAM, 3=Settings, 4=Controls, 5=About, 6=Exit */
    int focus_right = 0; /* 0 = левая панель, 1 = правая панель файлов */
    int right_cur = 0, right_scroll = 0;
    int lang_en = 1, fps_cap = 60, vsync = 1, set_cur = 0;
    unsigned int prev = 0;
    int dirty = 1;

    scan_bios_dir();
    load_dir("/data/yermuki/games");

    const char *left_en[7] = {"USB1:", "HDD0:", "SSD:", "Settings", "Controls", "About Yermuki", "Exit"};
    const char *left_ru[7] = {"USB1:", "HDD0:", "SSD:", "Настройки", "Управление", "О программе", "Выход"};
    ui_img_t *left_ic[7] = {ic_fold, ic_fold, ic_fold, ic_sett, ic_games, ic_play, ic_fold};

    for (;;) {
        unsigned int btn = 0;
        yermuki_pad_poll(&btn);
        unsigned int pressed = btn & ~prev;
        prev = btn;
        if (pressed) dirty = 1;

        if (pressed & yermuki_btn_r3()) {
            scan_bios_dir();
            errno = 0;
            int test_fd = open(g_cur_dir, O_RDONLY, 0);
            int err = errno;
            if (test_fd >= 0) close(test_fd);
            load_dir(g_cur_dir);
            right_cur = 0;
            right_scroll = 0;
            dirty = 1;
            char r3_msg[160];
            snprintf(r3_msg, sizeof(r3_msg), "R3 [%s]: %d items (fd=%d err=%d)", g_cur_dir, g_nentries - 1, test_fd, err);
            yermuki_notify(r3_msg);
        }

        if (!focus_right) {
            if (pressed & yermuki_btn_up())   left_cur = (left_cur + 6) % 7;
            if (pressed & yermuki_btn_down()) left_cur = (left_cur + 1) % 7;
            if (pressed & (btn_ok() | yermuki_btn_right())) {
                if (left_cur == 0) { load_dir("/mnt/usb0"); if (g_nentries <= 1) load_dir("/mnt/usb1"); right_cur = 0; right_scroll = 0; focus_right = 1; }
                else if (left_cur == 1) { load_dir("/data/yermuki/games"); right_cur = 0; right_scroll = 0; focus_right = 1; }
                else if (left_cur == 2) { load_dir("/data/yermuki/games"); right_cur = 0; right_scroll = 0; focus_right = 1; }
                else if (left_cur == 3) { scan_bios_dir(); set_cur = 0; focus_right = 1; }
                else if (left_cur == 4 || left_cur == 5) { focus_right = 1; }
                else if (left_cur == 6) { ui_quit(); }
            }
        } else {
            if (pressed & btn_back()) {
                if (left_cur <= 2 && strcmp(g_cur_dir, "/data/yermuki/games") != 0 &&
                    strcmp(g_cur_dir, "/mnt/usb0") != 0 && strcmp(g_cur_dir, "/data/yermuki/bios") != 0) {
                    go_parent_dir(); right_cur = 0; right_scroll = 0;
                } else {
                    focus_right = 0;
                }
            }
            if ((pressed & yermuki_btn_left()) && (left_cur <= 2 || left_cur >= 5)) focus_right = 0;

            if (left_cur <= 2 && g_nentries > 0) {
                if (pressed & yermuki_btn_up()) {
                    right_cur = (right_cur + g_nentries - 1) % g_nentries;
                }
                if (pressed & yermuki_btn_down()) {
                    right_cur = (right_cur + 1) % g_nentries;
                }
                if (right_cur < right_scroll) right_scroll = right_cur;
                if (right_cur >= right_scroll + 8) right_scroll = right_cur - 7;

                if (pressed & btn_ok()) {
                    if (right_cur == 0) {
                        go_parent_dir(); right_cur = 0; right_scroll = 0;
                    } else if (g_entries[right_cur].is_dir) {
                        char nextp[768];
                        snprintf(nextp, sizeof(nextp), "%s/%s", g_cur_dir, g_entries[right_cur].name);
                        load_dir(nextp); right_cur = 0; right_scroll = 0;
                    } else {
                        char full_game[768];
                        snprintf(full_game, sizeof(full_game), "%s/%s", g_cur_dir, g_entries[right_cur].name);
                        yermuki_notify(full_game);
                        yermuki_sound_stop();
                        yermuki_run_game(full_game, g_saturn_map, get_selected_bios_mode(), g_bios_files[g_bios_cur]);
                        yermuki_sound_start();
                        dirty = 1;
                    }
                }
            } else if (left_cur == 3) {
                if (pressed & yermuki_btn_up())   set_cur = (set_cur + 6) % 7;
                if (pressed & yermuki_btn_down()) set_cur = (set_cur + 1) % 7;
                if (pressed & (btn_ok() | yermuki_btn_right())) {
                    if (set_cur == 0) lang_en = !lang_en;
                    else if (set_cur == 1) fps_cap = (fps_cap == 60) ? 120 : 60;
                    else if (set_cur == 2) vsync = !vsync;
                    else if (set_cur == 3) g_swap_xo = !g_swap_xo;
                    else if (set_cur == 4) g_saturn_map = (g_saturn_map + 1) % 3;
                    else if (set_cur == 5) yermuki_sound_next_track(1);
                    else if (set_cur == 6) { scan_bios_dir(); g_bios_cur = (g_bios_cur + 1) % g_nbios; }
                }
                if (pressed & yermuki_btn_left()) {
                    if (set_cur == 3) g_swap_xo = !g_swap_xo;
                    else if (set_cur == 4) g_saturn_map = (g_saturn_map + 2) % 3;
                    else if (set_cur == 5) yermuki_sound_next_track(-1);
                    else if (set_cur == 6) { scan_bios_dir(); g_bios_cur = (g_bios_cur + g_nbios - 1) % g_nbios; }
                    else focus_right = 0;
                }
            } else if (left_cur == 4) {
                if (pressed & (btn_ok() | yermuki_btn_right())) g_saturn_map = (g_saturn_map + 1) % 3;
                if (pressed & yermuki_btn_left()) focus_right = 0;
            }
        }

        if (!dirty) { usleep(16000); continue; }
        dirty = 0;
        if (bg_img) ui_draw_img(bg_img, 0, 0, UI_W, UI_H); else ui_draw_bg();
        if (logo_img) ui_draw_img(logo_img, 48, 36, 110, 110);

        ui_draw_text(180, 48, 6, "Yermuki", COL_WHITE);
        ui_draw_text(182, 108, 3, "Sega Saturn Emulator", COL_CYAN);
        ui_draw_text(1420, 96, 3, "Play Saturn. Anywhere.", COL_CYAN);
        ui_draw_panel(40, 152, 1840, 3, 1);

        ui_draw_panel(40, 185, 450, 740, 0);
        for (int i = 0; i < 7; i++) {
            int bx = 56, by = 205 + i * 96, bw = 418, bh = 78;
            if (i >= 3) by += 24;
            int act = (i == left_cur);
            ui_draw_panel(bx, by, bw, bh, act && !focus_right);
            if (left_ic[i]) ui_draw_img(left_ic[i], bx + 20, by + 18, 42, 42);
            ui_draw_text(bx + 82, by + 26, 3, lang_en ? left_en[i] : left_ru[i], act ? COL_WHITE : COL_CYAN);
            if (act) ui_draw_text(bx + bw - 42, by + 26, 3, ">", COL_WHITE);
        }

        ui_draw_panel(520, 185, 1360, 740, 0);
        if (left_cur <= 2) {
            char header[600];
            const char *dev = (left_cur == 0) ? "USB1:" : (left_cur == 1 ? "HDD0:" : "SSD:");
            snprintf(header, sizeof(header), "%s%s/", dev, g_cur_dir);
            ui_draw_text(550, 212, 3, header, COL_WHITE);
            ui_draw_panel(540, 256, 1320, 2, 0);

            int vis = g_nentries - right_scroll;
            if (vis > 8) vis = 8;
            for (int i = 0; i < vis; i++) {
                int idx = right_scroll + i;
                int rx = 548, ry = 276 + i * 76, rw = 1304, rh = 66;
                int sel = (focus_right && idx == right_cur);
                ui_draw_panel(rx, ry, rw, rh, sel);
                if (ic_fold && g_entries[idx].is_dir) ui_draw_img(ic_fold, rx + 18, ry + 14, 38, 38);
                else if (ic_play) ui_draw_img(ic_play, rx + 18, ry + 14, 38, 38);
                ui_draw_text(rx + 74, ry + 20, 3, g_entries[idx].name, sel ? COL_WHITE : COL_CYAN);
                char tag[48];
                if (g_entries[idx].is_dir) snprintf(tag, sizeof(tag), "<DIR>");
                else snprintf(tag, sizeof(tag), "%ld MB", g_entries[idx].size_mb);
                ui_draw_text(rx + rw - 210, ry + 20, 3, tag, sel ? COL_WHITE : COL_MUTED);
            }
        } else if (left_cur == 3) {
            ui_draw_text(550, 212, 3, lang_en ? "Settings" : "Настройки", COL_WHITE);
            char o0[80], o1[80], o2[80], o3[80], o4[96], o5[160], o6[160];
            const char *map_names_en[3] = {"Standard (A=[] B=X C=O)", "Arcade (A=X B=O C=R1)", "Alt (A=X B=[] C=O)"};
            const char *map_names_ru[3] = {"Стандарт (A=[] B=X C=O)", "Аркада (A=X B=O C=R1)", "Альт (A=X B=[] C=O)"};
            snprintf(o0, sizeof(o0), "Language / Язык: %s", lang_en ? "English" : "Русский");
            snprintf(o1, sizeof(o1), "FPS Limit: %d", fps_cap);
            snprintf(o2, sizeof(o2), "VSync: %s", vsync ? "Enabled" : "Disabled");
            snprintf(o3, sizeof(o3), lang_en ? "Menu Confirm / Back: %s" : "Кнопки меню: %s",
                     g_swap_xo ? "O = OK / X = Back" : "X = OK / O = Back");
            snprintf(o4, sizeof(o4), lang_en ? "Saturn Controls: %s" : "Кнопки Saturn: %s",
                     lang_en ? map_names_en[g_saturn_map] : map_names_ru[g_saturn_map]);
            snprintf(o5, sizeof(o5), lang_en ? "Menu Music: < %s >" : "Мелодия меню: < %s >",
                     yermuki_sound_current_name());
            snprintf(o6, sizeof(o6), lang_en ? "Saturn BIOS: < %s >" : "BIOS Saturn: < %s >",
                     g_bios_files[g_bios_cur]);
            const char *opts[7] = {o0, o1, o2, o3, o4, o5, o6};
            for (int i = 0; i < 7; i++) {
                int ry = 264 + i * 68;
                ui_draw_panel(548, ry, 1304, 58, focus_right && i == set_cur);
                ui_draw_text(580, ry + 16, 3, opts[i], COL_WHITE);
            }
        } else if (left_cur == 4) {
            ui_draw_text(550, 212, 3, lang_en ? "Controls (Press X to Switch Preset)" : "Управление (X - сменить раскладку)", COL_WHITE);
            const char *p_title = (g_saturn_map == 1) ? "Preset: Arcade (A=X, B=O, C=R1)" :
                                  (g_saturn_map == 2) ? "Preset: Alt (A=X, B=[], C=O)" :
                                                        "Preset: Standard (A=[], B=X, C=O)";
            ui_draw_text(580, 285, 3, p_title, COL_GOLD);
            ui_draw_text(580, 355, 3, "D-Pad / Left Stick  -  Saturn D-Pad", COL_CYAN);
            ui_draw_text(580, 415, 3, "Options             -  Saturn Start", COL_CYAN);
            ui_draw_text(580, 475, 3, "Options + L1 / R1   -  In-Game Pause Menu", COL_WHITE);
            ui_draw_text(580, 535, 3, g_swap_xo ? "Menu: Circle = OK, Cross = Back" : "Menu: Cross = OK, Circle = Back", COL_MUTED);
        } else if (left_cur == 5) {
            char games_line[96];
            snprintf(games_line, sizeof(games_line), lang_en ? "Games Found: %d" : "Найдено игр: %d", get_total_games());
            ui_draw_text(550, 212, 3, lang_en ? "About Yermuki" : "О программе Yermuki", COL_WHITE);
            ui_draw_text(580, 285, 3, "Yermuki - Sega Saturn Emulator for PS5", COL_CYAN);
            ui_draw_text(580, 345, 3, lang_en ? "Author: kimiboy1 | Core: saturn_engine" : "Автор: kimiboy1 | Ядро: saturn_engine", COL_GOLD);
            ui_draw_text(580, 405, 3, lang_en ? "Version: " YERMUKI_VERSION : "Версия: " YERMUKI_VERSION, COL_WHITE);
            ui_draw_text(580, 465, 3, games_line, COL_CYAN);
            ui_draw_text(580, 535, 3, "Games: /data/yermuki/games  or  /mnt/usb0", COL_MUTED);
            ui_draw_text(580, 595, 3, "BIOS:  /data/yermuki/bios", COL_MUTED);
        }

        /* Нижняя панель подсказок как на фото */
        ui_draw_panel(40, 950, 1840, 2, 1);
        if (btn_dpad) ui_draw_img(btn_dpad, 50, 975, 44, 44);
        ui_draw_text(106, 986, 3, lang_en ? "Select" : "Выбор", COL_WHITE);

        if (btn_x) ui_draw_img(btn_x, 340, 975, 44, 44);
        ui_draw_text(396, 986, 3, lang_en ? "Open" : "Открыть", COL_WHITE);

        if (btn_o) ui_draw_img(btn_o, 610, 975, 44, 44);
        ui_draw_text(666, 986, 3, lang_en ? "Back" : "Назад", COL_WHITE);

        if (btn_tri) ui_draw_img(btn_tri, 880, 975, 44, 44);
        ui_draw_text(936, 986, 3, lang_en ? "Options" : "Опции", COL_WHITE);

        if (btn_r3) ui_draw_img(btn_r3, 1150, 975, 44, 44);
        ui_draw_text(1206, 986, 3, lang_en ? "Refresh" : "Обновить", COL_WHITE);

        ui_present();
        usleep(16000);
    }
    return 0;
}
