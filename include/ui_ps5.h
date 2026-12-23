#ifndef UI_PS5_H
#define UI_PS5_H

#include <stdint.h>

#define UI_W 1920
#define UI_H 1080

typedef struct {
    int w, h;
    uint32_t *px;
} ui_img_t;

int  ui_init(void);
void ui_present(void);
void ui_quit(void);

ui_img_t *ui_load_png(const char *path);
void ui_draw_img(const ui_img_t *img, int x, int y, int w, int h);
void ui_draw_bg(void);
void ui_draw_panel(int x, int y, int w, int h, int active);
void ui_draw_text(int x, int y, int scale, const char *utf8, uint32_t color);
int  ui_text_width(int scale, const char *utf8);

void ui_blit_fb(const void *data, unsigned w, unsigned h, unsigned long pitch, int is_xrgb8888, int wide_16_9, int smooth);

#endif
