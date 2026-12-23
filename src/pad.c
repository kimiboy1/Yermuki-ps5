#include "yermuki.h"
#include <stdint.h>
#include <string.h>

extern int sceUserServiceInitialize(void *initParams);
extern int sceUserServiceGetInitialUser(int32_t *userId);
extern int scePadInit(void);
extern int scePadOpen(int32_t userId, int32_t type, int32_t index, void *param);
extern int scePadRead(int32_t handle, void *samples, int32_t capacity);
extern int scePadClose(int32_t handle);

#define BTN_OPTIONS     0x00000008u
#define BTN_L3          0x00000002u
#define BTN_R3          0x00000004u
#define BTN_UP          0x00000010u
#define BTN_RIGHT       0x00000020u
#define BTN_DOWN        0x00000040u
#define BTN_LEFT        0x00000080u
#define BTN_L2          0x00000100u
#define BTN_R2          0x00000200u
#define BTN_L1          0x00000400u
#define BTN_R1          0x00000800u
#define BTN_TRIANGLE    0x00001000u
#define BTN_CIRCLE      0x00002000u
#define BTN_CROSS       0x00004000u
#define BTN_SQUARE      0x00008000u
#define BTN_INTERCEPTED 0x80000000u

struct pad_sample {
    uint32_t buttons;
    uint8_t left_x, left_y, right_x, right_y, l2, r2;
    uint8_t reserved[246];
};

static int32_t g_pad = -1;
static int32_t g_user = 0;

int yermuki_pad_init(void)
{
    if (sceUserServiceInitialize(0) < 0) {
        yermuki_notify("pad: UserServiceInit failed");
        return -1;
    }
    if (sceUserServiceGetInitialUser(&g_user) < 0) {
        yermuki_notify("pad: GetInitialUser failed");
        return -1;
    }
    if (scePadInit() < 0) {
        yermuki_notify("pad: scePadInit failed");
        return -1;
    }
    g_pad = scePadOpen(g_user, 0, 0, 0);
    if (g_pad < 0) {
        yermuki_notify("pad: scePadOpen failed");
        return -1;
    }
    return 0;
}

void yermuki_pad_shutdown(void)
{
    if (g_pad >= 0) {
        scePadClose(g_pad);
        g_pad = -1;
    }
}

int yermuki_pad_poll(unsigned int *buttons_out)
{
    struct pad_sample s;
    unsigned int buttons;

    if (g_pad < 0) return -1;
    memset(&s, 0, sizeof(s));
    if (scePadRead(g_pad, &s, 1) <= 0) {
        if (buttons_out) *buttons_out = 0;
        return 0;
    }

    buttons = s.buttons;
    if (buttons & BTN_INTERCEPTED) {
        if (buttons_out) *buttons_out = 0;
        return 0;
    }

    if (s.left_x < 64)  buttons |= BTN_LEFT;
    if (s.left_x > 192) buttons |= BTN_RIGHT;
    if (s.left_y < 64)  buttons |= BTN_UP;
    if (s.left_y > 192) buttons |= BTN_DOWN;

    if (buttons_out) *buttons_out = buttons;
    return 0;
}

unsigned int yermuki_btn_cross(void)     { return BTN_CROSS; }
unsigned int yermuki_btn_circle(void)    { return BTN_CIRCLE; }
unsigned int yermuki_btn_options(void)   { return BTN_OPTIONS; }
unsigned int yermuki_btn_up(void)        { return BTN_UP; }
unsigned int yermuki_btn_down(void)      { return BTN_DOWN; }
unsigned int yermuki_btn_left(void)      { return BTN_LEFT; }
unsigned int yermuki_btn_right(void)     { return BTN_RIGHT; }
unsigned int yermuki_btn_triangle(void)  { return BTN_TRIANGLE; }
unsigned int yermuki_btn_square(void)    { return BTN_SQUARE; }
unsigned int yermuki_btn_r3(void)      { return BTN_R3; }
