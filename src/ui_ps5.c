#include <unistd.h>
#include "ui_ps5.h"
#include "yermuki.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static uint8_t g_stbi_pool[24 * 1024 * 1024];
static size_t g_stbi_off = 0;
static void *stbi_ps5_malloc(size_t sz) {
    sz = (sz + 15) & ~15ULL;
    if (g_stbi_off + sz > sizeof(g_stbi_pool)) g_stbi_off = 0;
    void *p = g_stbi_pool + g_stbi_off;
    g_stbi_off += sz;
    return p;
}
static void *stbi_ps5_realloc(void *p, size_t newsz) {
    void *np = stbi_ps5_malloc(newsz);
    if (p && np) memcpy(np, p, newsz);
    return np;
}
static void stbi_ps5_free(void *p) { (void)p; }
#define STBI_MALLOC(sz) stbi_ps5_malloc(sz)
#define STBI_REALLOC(p, newsz) stbi_ps5_realloc(p, newsz)
#define STBI_FREE(p) stbi_ps5_free(p)
#define STB_IMAGE_IMPLEMENTATION

#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#include "stb_image.h"

extern size_t sceKernelGetDirectMemorySize(void);
extern int sceKernelAllocateDirectMemory(int64_t s, int64_t e, size_t len, size_t align, int type, int64_t *phys);
extern int sceKernelMapDirectMemory(void **addr, size_t len, int prot, int flags, int64_t phys, size_t align);

extern int sceSystemServiceHideSplashScreen(void);
extern int sceSystemServiceLoadExec(const char *path, const char *const *argv);
extern int sceVideoOutOpen(int32_t u, int32_t b, int32_t i, const void *p);
extern int sceVideoOutSetFlipRate(int32_t h, int32_t r);
extern int sceVideoOutSubmitFlip(int32_t h, int32_t idx, uint32_t mode, int64_t arg);
extern int sceVideoOutWaitVblank(int32_t h);
extern int sceVideoOutIsFlipPending(int32_t h);
extern int sceVideoOutIsFlipPending(int32_t h);
struct ps5_vbuf { void *d; void *m; void *r0; void *r1; };
struct ps5_vattr { uint8_t r[80]; };
extern void sceVideoOutSetBufferAttribute2(struct ps5_vattr *a, uint64_t fmt, uint32_t t, uint32_t w, uint32_t h, uint64_t o, uint32_t d, uint64_t c);
extern int sceVideoOutRegisterBuffers2(int32_t h, int32_t s, int32_t st, struct ps5_vbuf *b, int32_t cnt, struct ps5_vattr *a, int32_t cat, void *o);

#define FRAME_BYTES 0x1000000ULL
#define MEM_BYTES (FRAME_BYTES * 2)
#define MEM_ALIGN 0x200000ULL

static int g_vh = -1, g_cur = 0;
static uint8_t *g_fb[2] = {NULL, NULL};
static uint32_t g_canvas_buf[UI_W * UI_H];
static uint32_t g_bg_buf[UI_W * UI_H];
static uint32_t *g_canvas = g_canvas_buf;
static uint32_t *g_bg_cache = g_bg_buf;

static inline size_t tiled_off(unsigned x, unsigned y) {
    uint32_t off = ((y << 4) & 0x70U) ^ ((y << 5) & 0xf00U) ^ ((y << 9) & 0x1000U) ^
                   ((y << 8) & 0x4000U) ^ ((x << 2) & 0xcU) ^ ((x << 5) & 0x380U) ^
                   ((x << 4) & 0x400U) ^ ((x << 6) & 0x800U) ^ ((x << 9) & 0xa000U);
    uint32_t bpr = (UI_W + 127U) >> 7;
    uint32_t bi = (y >> 7) * bpr + (x >> 7);
    return ((size_t)bi << 16) + off;
}

static void flush_mem(void *addr, size_t len) {
    uint8_t *p = (uint8_t *)addr, *e = p + len;
    (void)p; (void)e;
    __asm__ volatile("sfence" ::: "memory");
}

static inline uint32_t pack_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
}

static void build_bg_cache(void) {
    g_bg_cache = g_bg_buf;
    for (int y = 0; y < UI_H; y++) {
        uint8_t r = (uint8_t)(4 + (y * 10) / UI_H);
        uint8_t g = (uint8_t)(10 + (y * 28) / UI_H);
        uint8_t b = (uint8_t)(28 + (y * 65) / UI_H);
        uint32_t c = pack_rgba(r, g, b, 255);
        for (int x = 0; x < UI_W; x++) g_bg_cache[y * UI_W + x] = c;
    }
    /* Звезды и планетарное свечение */
    uint32_t seed = 0x5A7021u;
    for (int i = 0; i < 260; i++) {
        seed = seed * 1664525u + 1013904223u;
        int sx = (seed >> 16) % UI_W;
        seed = seed * 1664525u + 1013904223u;
        int sy = (seed >> 16) % (UI_H - 120);
        uint8_t br = (uint8_t)(130 + (i % 125));
        g_bg_cache[sy * UI_W + sx] = pack_rgba(br, br, 255, 255);
        if (i % 5 == 0 && sx + 1 < UI_W && sy + 1 < UI_H) {
            g_bg_cache[sy * UI_W + sx + 1] = pack_rgba(120, 160, 255, 255);
            g_bg_cache[(sy + 1) * UI_W + sx] = pack_rgba(120, 160, 255, 255);
        }
    }
}

int ui_init(void) {
    sceSystemServiceHideSplashScreen();
    g_vh = sceVideoOutOpen(0xff, 0, 0, NULL);
    if (g_vh < 0) return -1;
    size_t pool = sceKernelGetDirectMemorySize();
    int64_t phys = 0;
    if (sceKernelAllocateDirectMemory(0, (int64_t)pool, MEM_BYTES, MEM_ALIGN, 3, &phys) < 0) return -1;
    void *mapped = NULL;
    if (sceKernelMapDirectMemory(&mapped, MEM_BYTES, 0x33, 0, phys, MEM_ALIGN) < 0) return -1;
    g_fb[0] = (uint8_t *)mapped;
    g_fb[1] = (uint8_t *)mapped + FRAME_BYTES;
    memset(mapped, 0, MEM_BYTES);
    flush_mem(mapped, MEM_BYTES);

    struct ps5_vbuf bufs[2] = {{g_fb[0], NULL, NULL, NULL}, {g_fb[1], NULL, NULL, NULL}};
    struct ps5_vattr attr;
    memset(&attr, 0, sizeof(attr));
    sceVideoOutSetFlipRate(g_vh, 0);
    sceVideoOutSetBufferAttribute2(&attr, UINT64_C(0x8000000022000000), 0, UI_W, UI_H, 0, 0, 0);
    if (sceVideoOutRegisterBuffers2(g_vh, 0, 0, bufs, 2, &attr, 0, NULL) < 0) return -1;

    g_canvas = g_canvas_buf;
    build_bg_cache();
    return 0;
}

void ui_present(void) {
    if (g_vh < 0 || !g_canvas) return;
    int idx = g_cur;
    uint8_t *dst = g_fb[idx];
    for (unsigned y = 0; y < UI_H; y++) {
        uint32_t *row = g_canvas + y * UI_W;
        for (unsigned x = 0; x < UI_W; x++)
            *(uint32_t *)(dst + tiled_off(x, y)) = row[x];
    }
    flush_mem(dst, FRAME_BYTES);
    sceVideoOutSubmitFlip(g_vh, idx, 1, 1);
    g_cur = 1 - idx;
}

void ui_quit(void) {
    yermuki_pad_shutdown();
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) usleep(100000);
}

ui_img_t *ui_load_png(const char *path) {
    int w = 0, h = 0, comp = 0;
    unsigned char *data = stbi_load(path, &w, &h, &comp, 4);
    if (!data) return NULL;
    ui_img_t *img = (ui_img_t *)stbi_ps5_malloc(sizeof(ui_img_t));
    img->w = w; img->h = h;
    img->px = (uint32_t *)stbi_ps5_malloc(w * h * 4);
    for (int i = 0; i < w * h; i++) {
        img->px[i] = pack_rgba(data[i * 4 + 0], data[i * 4 + 1], data[i * 4 + 2], data[i * 4 + 3]);
    }
    stbi_image_free(data);
    return img;
}

void ui_draw_img(const ui_img_t *img, int x0, int y0, int w, int h) {
    if (!img || !img->px || !g_canvas || w <= 0 || h <= 0) return;
    for (int dy = 0; dy < h; dy++) {
        int ty = y0 + dy;
        if (ty < 0 || ty >= UI_H) continue;
        int sy = (dy * img->h) / h;
        uint32_t *drow = g_canvas + ty * UI_W;
        const uint32_t *srow = img->px + sy * img->w;
        for (int dx = 0; dx < w; dx++) {
            int tx = x0 + dx;
            if (tx < 0 || tx >= UI_W) continue;
            int sx = (dx * img->w) / w;
            uint32_t sp = srow[sx];
            uint32_t a = (sp >> 24) & 0xFF;
            if (a == 0) continue;
            if (a == 255) { drow[tx] = sp; continue; }
            uint32_t dp = drow[tx], ia = 255 - a;
            uint8_t r = (uint8_t)(((sp & 0xFF) * a + (dp & 0xFF) * ia) >> 8);
            uint8_t g = (uint8_t)((((sp >> 8) & 0xFF) * a + ((dp >> 8) & 0xFF) * ia) >> 8);
            uint8_t b = (uint8_t)((((sp >> 16) & 0xFF) * a + ((dp >> 16) & 0xFF) * ia) >> 8);
            drow[tx] = pack_rgba(r, g, b, 255);
        }
    }
}

void ui_draw_bg(void) {
    if (g_bg_cache && g_canvas) memcpy(g_canvas, g_bg_cache, UI_W * UI_H * 4);
}
static void fill_blend(int x0, int y0, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!g_canvas) return;
    if (x0 < 0) { w += x0; x0 = 0; }
    if (y0 < 0) { h += y0; y0 = 0; }
    if (x0 + w > UI_W) w = UI_W - x0;
    if (y0 + h > UI_H) h = UI_H - y0;
    if (w <= 0 || h <= 0) return;
    uint32_t ia = 255 - a;
    for (int y = y0; y < y0 + h; y++) {
        uint32_t *row = g_canvas + y * UI_W;
        for (int x = x0; x < x0 + w; x++) {
            uint32_t dp = row[x];
            uint8_t nr = (uint8_t)((r * a + (dp & 0xFF) * ia) >> 8);
            uint8_t ng = (uint8_t)((g * a + ((dp >> 8) & 0xFF) * ia) >> 8);
            uint8_t nb = (uint8_t)((b * a + ((dp >> 16) & 0xFF) * ia) >> 8);
            row[x] = pack_rgba(nr, ng, nb, 255);
        }
    }
}

void ui_draw_panel(int x, int y, int w, int h, int active) {
    if (active) {
        /* Внешнее неоновое свечение как на макете */
        fill_blend(x - 6, y - 6, w + 12, h + 12, 30, 130, 255, 75);
        fill_blend(x - 2, y - 2, w + 4, h + 4, 90, 190, 255, 220);
        fill_blend(x, y, w, h, 18, 72, 165, 235);
    } else {
        fill_blend(x - 2, y - 2, w + 4, h + 4, 45, 95, 160, 150);
        fill_blend(x, y, w, h, 10, 24, 52, 200);
    }
}

/* 8x8 глифы: ASCII 32..126 + Кириллица А-Я / а-я (индексы 95..127) */
static const uint8_t FONT8[128][8] = {
    {0,0,0,0,0,0,0,0},{0x18,0x18,0x18,0x18,0x18,0,0x18,0},{0x6C,0x6C,0,0,0,0,0,0},{0x36,0x7F,0x36,0x36,0x7F,0x36,0,0},
    {0x0C,0x3E,0x60,0x3C,0x06,0x7C,0x18,0},{0x62,0x66,0x0C,0x18,0x30,0x66,0x46,0},{0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0},{0x18,0x18,0x30,0,0,0,0,0},
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0},{0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0},{0,0x66,0x3C,0xFF,0x3C,0x66,0,0},{0,0x18,0x18,0x7E,0x18,0x18,0,0},
    {0,0,0,0,0,0x18,0x18,0x30},{0,0,0,0x7E,0,0,0,0},{0,0,0,0,0,0x18,0x18,0},{0x06,0x0C,0x18,0x30,0x60,0x40,0,0},
    {0x3C,0x66,0x6E,0x7E,0x76,0x66,0x3C,0},{0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0},{0x3C,0x66,0x06,0x1C,0x30,0x66,0x7E,0},{0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0},
    {0x0E,0x1E,0x36,0x66,0x7F,0x06,0x0F,0},{0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0},{0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0},{0x7E,0x66,0x0C,0x18,0x18,0x18,0x18,0},
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0},{0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0},{0,0x18,0x18,0,0,0x18,0x18,0},{0,0x18,0x18,0,0,0x18,0x18,0x30},
    {0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0},{0,0,0x7E,0,0,0x7E,0,0},{0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0},{0x3C,0x66,0x0C,0x18,0x18,0,0x18,0},
    {0x3C,0x66,0x6E,0x6A,0x6E,0x60,0x3C,0},{0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0},{0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0},{0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0},
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0},{0x7E,0x62,0x68,0x78,0x68,0x62,0x7E,0},{0x7E,0x62,0x68,0x78,0x68,0x60,0x60,0},{0x3C,0x66,0x60,0x60,0x6E,0x66,0x3E,0},
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0},{0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0},{0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0},{0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0},
    {0x60,0x60,0x60,0x60,0x60,0x62,0x7E,0},{0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0},{0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0},{0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0},
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0},{0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0},{0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0},{0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0},
    {0x7E,0x5A,0x18,0x18,0x18,0x18,0x3C,0},{0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0},{0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0},{0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0},
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0},{0x66,0x66,0x66,0x3C,0x18,0x18,0x3C,0},{0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0},{0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0},
    {0x40,0x60,0x30,0x18,0x0C,0x06,0,0},{0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0},{0x10,0x38,0x6C,0,0,0,0,0},{0,0,0,0,0,0,0,0xFF},
    {0x30,0x18,0x0C,0,0,0,0,0},{0,0,0x3C,0x06,0x3E,0x66,0x3E,0},{0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0},{0,0,0x3C,0x66,0x60,0x66,0x3C,0},
    {0x06,0x06,0x3E,0x66,0x66,0x66,0x3E,0},{0,0,0x3C,0x66,0x7E,0x60,0x3C,0},{0x1C,0x36,0x30,0x78,0x30,0x30,0x78,0},{0,0,0x3E,0x66,0x66,0x3E,0x06,0x3C},
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0},{0x18,0,0x38,0x18,0x18,0x18,0x3C,0},{0x06,0,0x0E,0x06,0x06,0x66,0x66,0x3C},{0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0},
    {0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0},{0,0,0x66,0x7F,0x7F,0x6B,0x63,0},{0,0,0x7C,0x66,0x66,0x66,0x66,0},{0,0,0x3C,0x66,0x66,0x66,0x3C,0},
    {0,0,0x7C,0x66,0x66,0x7C,0x60,0x60},{0,0,0x3E,0x66,0x66,0x3E,0x06,0x0F},{0,0,0x7C,0x66,0x60,0x60,0x60,0},{0,0,0x3E,0x60,0x3C,0x06,0x7C,0},
    {0,0x18,0x7E,0x18,0x18,0x1A,0x0C,0},{0,0,0x66,0x66,0x66,0x66,0x3E,0},{0,0,0x66,0x66,0x66,0x3C,0x18,0},{0,0,0x63,0x6B,0x7F,0x7F,0x36,0},
    {0,0,0x66,0x3C,0x18,0x3C,0x66,0},{0,0,0x66,0x66,0x66,0x3E,0x06,0x3C},{0,0,0x7E,0x0C,0x18,0x30,0x7E,0},{0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0},
    {0x18,0x18,0x18,0,0x18,0x18,0x18,0},{0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0},{0x3B,0x6E,0,0,0,0,0,0},
    /* 95..127: Кириллица А..Я */
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0},{0x7E,0x60,0x7C,0x66,0x66,0x66,0x7C,0},{0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0},{0x7E,0x62,0x60,0x60,0x60,0x60,0x60,0},
    {0x1E,0x36,0x36,0x36,0x36,0x7F,0x63,0},{0x7E,0x62,0x68,0x78,0x68,0x62,0x7E,0},{0x6B,0x6B,0x3E,0x1C,0x3E,0x6B,0x6B,0},{0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0},
    {0x66,0x66,0x6E,0x7E,0x76,0x66,0x66,0},{0x66,0x7E,0x6E,0x7E,0x76,0x66,0x66,0},{0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0},{0x1E,0x36,0x36,0x36,0x36,0x66,0x66,0},
    {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0},{0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0},{0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0},{0x7E,0x66,0x66,0x66,0x66,0x66,0x66,0},
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0},{0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0},{0x7E,0x5A,0x18,0x18,0x18,0x18,0x3C,0},{0x66,0x66,0x66,0x3E,0x06,0x0C,0x38,0},
    {0x18,0x7E,0x5A,0x5A,0x5A,0x7E,0x18,0},{0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0},{0x66,0x66,0x66,0x66,0x66,0x7F,0x03,0},{0x66,0x66,0x66,0x3E,0x06,0x06,0x06,0},
    {0x6B,0x6B,0x6B,0x6B,0x6B,0x6B,0x7F,0},{0x6B,0x6B,0x6B,0x6B,0x6B,0x7F,0x03,0},{0x70,0x30,0x3C,0x36,0x36,0x36,0x3C,0},{0x63,0x63,0x7B,0x6F,0x6F,0x7B,0x63,0},
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0},{0x3C,0x66,0x06,0x1E,0x06,0x66,0x3C,0},{0x6E,0x7B,0x7B,0x7B,0x7B,0x7B,0x6E,0},{0x3E,0x66,0x66,0x3E,0x1E,0x36,0x66,0},
    {0x7E,0x62,0x68,0x78,0x68,0x62,0x7E,0}
};

static int next_glyph(const char **p) {
    const unsigned char *s = (const unsigned char *)(*p);
    if (!*s) return -1;
    if (*s < 128) {
        (*p)++;
        if (*s < 32) return 0;
        return *s - 32;
    }
    /* UTF-8 Кириллица */
    uint32_t cp = 0;
    if ((s[0] == 0xD0 || s[0] == 0xD1) && s[1]) {
        cp = ((s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        (*p) += 2;
    } else {
        (*p)++; return 0;
    }
    if (cp == 0x401 || cp == 0x451) return 95 + 32; /* Ё/ё */
    if (cp >= 0x430 && cp <= 0x44F) cp -= 0x20;      /* а-я -> А-Я */
    if (cp >= 0x410 && cp <= 0x42F) return 95 + (int)(cp - 0x410);
    return 0;
}

int ui_text_width(int scale, const char *utf8) {
    int n = 0;
    while (next_glyph(&utf8) >= 0) n++;
    return n * 8 * scale;
}

void ui_draw_text(int x, int y, int scale, const char *utf8, uint32_t color) {
    if (!g_canvas || !utf8) return;
    int cx = x, idx;
    while ((idx = next_glyph(&utf8)) >= 0) {
        if (idx > 0 && idx < 128) {
            for (int r = 0; r < 8; r++) {
                uint8_t row = FONT8[idx][r];
                if (!row) continue;
                for (int c = 0; c < 8; c++) {
                    if (row & (0x80 >> c)) {
                        for (int dy = 0; dy < scale; dy++) {
                            int py = y + r * scale + dy;
                            if (py < 0 || py >= UI_H) continue;
                            for (int dx = 0; dx < scale; dx++) {
                                int px = cx + c * scale + dx;
                                if (px >= 0 && px < UI_W) g_canvas[py * UI_W + px] = color;
                            }
                        }
                    }
                }
            }
        }
        cx += 8 * scale;
    }
}



void ui_blit_fb(const void *data, unsigned w, unsigned h, unsigned long pitch, int is_xrgb8888, int wide_16_9, int smooth) {
    if (!data || !g_canvas || w == 0 || h == 0) return;
    int dst_h = UI_H;
    int dst_w = wide_16_9 ? UI_W : ((UI_H * 4) / 3);
    int x0 = (UI_W - dst_w) / 2;
    if (!wide_16_9) memset(g_canvas, 0, sizeof(g_canvas_buf));
    const uint8_t *src_bytes = (const uint8_t *)data;
    for (int dy = 0; dy < dst_h; dy++) {
        unsigned sy = (unsigned)((dy * h) / dst_h);
        unsigned sy2 = (sy + 1 < h) ? (sy + 1) : sy;
        const uint8_t *row0 = src_bytes + sy * pitch;
        const uint8_t *row1 = src_bytes + sy2 * pitch;
        uint32_t *dst_row = g_canvas + dy * UI_W + x0;
        if (is_xrgb8888) {
            const uint32_t *s0 = (const uint32_t *)row0;
            const uint32_t *s1 = (const uint32_t *)row1;
            for (int dx = 0; dx < dst_w; dx++) {
                unsigned sx = (unsigned)((dx * w) / dst_w);
                uint32_t p = s0[sx];
                uint8_t r = (p >> 16) & 0xFF, g = (p >> 8) & 0xFF, b = p & 0xFF;
                if (smooth && sx + 1 < w) {
                    uint32_t p2 = s0[sx + 1], p3 = s1[sx];
                    r = (uint8_t)((r + ((p2 >> 16) & 0xFF) + ((p3 >> 16) & 0xFF)) / 3);
                    g = (uint8_t)((g + ((p2 >> 8) & 0xFF) + ((p3 >> 8) & 0xFF)) / 3);
                    b = (uint8_t)((b + (p2 & 0xFF) + (p3 & 0xFF)) / 3);
                }
                dst_row[dx] = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
            }
        } else {
            const uint16_t *s0 = (const uint16_t *)row0;
            const uint16_t *s1 = (const uint16_t *)row1;
            for (int dx = 0; dx < dst_w; dx++) {
                unsigned sx = (unsigned)((dx * w) / dst_w);
                uint16_t p = s0[sx];
                uint8_t r = ((p >> 11) & 0x1F) << 3, g = ((p >> 5) & 0x3F) << 2, b = (p & 0x1F) << 3;
                if (smooth && sx + 1 < w) {
                    uint16_t p2 = s0[sx + 1], p3 = s1[sx];
                    r = (uint8_t)((r + (((p2 >> 11) & 0x1F) << 3) + (((p3 >> 11) & 0x1F) << 3)) / 3);
                    g = (uint8_t)((g + (((p2 >> 5) & 0x3F) << 2) + (((p3 >> 5) & 0x3F) << 2)) / 3);
                    b = (uint8_t)((b + ((p2 & 0x1F) << 3) + ((p3 & 0x1F) << 3)) / 3);
                }
                dst_row[dx] = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
            }
        }
    }
}
