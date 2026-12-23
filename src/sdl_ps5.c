#include "SDL.h"
#include "yermuki.h"
#include <stdio.h>
#include <time.h>
#include <pthread.h>

extern size_t sceKernelGetDirectMemorySize(void);
extern int sceKernelAllocateDirectMemory(int64_t search_start, int64_t search_end,
                                         size_t length, size_t alignment, int memory_type,
                                         int64_t *physical_address);
extern int sceKernelMapDirectMemory(void **address, size_t length, int protection, int flags,
                                    int64_t physical_address, size_t alignment);
extern int sceKernelUsleep(uint32_t microseconds);
extern int sceSystemServiceHideSplashScreen(void);
extern int sceSystemServiceLoadExec(const char *path, const char *const *argv);

extern int sceVideoOutOpen(int32_t user, int32_t bus, int32_t index, const void *param);
extern int sceVideoOutSetFlipRate(int32_t handle, int32_t rate);
extern int sceVideoOutSubmitFlip(int32_t handle, int32_t buffer_index, uint32_t flip_mode, int64_t arg);
extern int sceVideoOutWaitVblank(int32_t handle);

struct ps5_video_buf { void *data; void *meta; void *r0; void *r1; };
struct ps5_video_attr { uint8_t res[80]; };
extern void sceVideoOutSetBufferAttribute2(struct ps5_video_attr *attr, uint64_t fmt, uint32_t tiling,
                                           uint32_t w, uint32_t h, uint64_t opt, uint32_t dcc, uint64_t clr);
extern int sceVideoOutRegisterBuffers2(int32_t handle, int32_t set, int32_t start,
                                       struct ps5_video_buf *bufs, int32_t count,
                                       struct ps5_video_attr *attr, int32_t cat, void *opt);

extern int sceAudioOutInit(void);
extern int sceAudioOutOpen(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format);
extern int sceAudioOutOutput(int32_t port, const void *samples);
extern int sceAudioOutClose(int32_t port);

extern unsigned int yermuki_btn_cross(void);
extern unsigned int yermuki_btn_circle(void);
extern unsigned int yermuki_btn_options(void);
extern unsigned int yermuki_btn_up(void);
extern unsigned int yermuki_btn_down(void);
extern unsigned int yermuki_btn_left(void);
extern unsigned int yermuki_btn_right(void);
extern unsigned int yermuki_btn_triangle(void);
extern unsigned int yermuki_btn_square(void);

#define DISP_W 1920
#define DISP_H 1080
#define FRAME_BYTES 0x1000000ULL
#define MEM_BYTES (FRAME_BYTES * 2)
#define MEM_ALIGN 0x200000ULL

static int g_vhandle = -1;
static uint8_t *g_fb[2] = {NULL, NULL};
static int g_cur_fb = 0;
static uint32_t *g_canvas = NULL;
static SDL_Window g_win_inst = {DISP_W, DISP_H};
static SDL_Renderer g_ren_inst = {DISP_W, DISP_H, 0, 0, 0, 255, 0};
static SDL_GameController g_gc_inst = {1};
static Uint8 g_keys[SDL_NUM_SCANCODES];
static unsigned int g_prev_btn = 0, g_cur_btn = 0;
static Uint32 g_repeat_timer = 0;

static SDL_AudioSpec g_audio_spec;
static volatile int g_audio_paused = 1, g_audio_running = 0;
static pthread_t g_audio_thread;

static inline size_t tiled_byte_offset(unsigned x, unsigned y) {
    uint32_t offset = ((y << 4) & 0x70U) ^ ((y << 5) & 0xf00U) ^ ((y << 9) & 0x1000U) ^
                      ((y << 8) & 0x4000U) ^ ((x << 2) & 0xcU) ^ ((x << 5) & 0x380U) ^
                      ((x << 4) & 0x400U) ^ ((x << 6) & 0x800U) ^ ((x << 9) & 0xa000U);
    uint32_t blocks_per_row = (DISP_W + 127U) >> 7;
    uint32_t block_index = (y >> 7) * blocks_per_row + (x >> 7);
    return ((size_t)block_index << 16) + offset;
}

static void flush_range(void *addr, size_t len) {
    uint8_t *p = (uint8_t *)addr, *end = p + len;
    for (; p < end; p += 64)
        __asm__ volatile("clflush (%0)" : : "r"(p) : "memory");
    __asm__ volatile("mfence" ::: "memory");
}

static void *audio_worker(void *arg) {
    (void)arg;
    sceAudioOutInit();
    int port = sceAudioOutOpen(0xff, 0, 0, 1024, 48000, 1);
    int16_t buf[1024 * 2];
    while (g_audio_running) {
        if (!g_audio_paused && g_audio_spec.callback) {
            memset(buf, 0, sizeof(buf));
            g_audio_spec.callback(g_audio_spec.userdata, (Uint8 *)buf, sizeof(buf));
            if (port >= 0) sceAudioOutOutput(port, buf);
            else sceKernelUsleep(20000);
        } else sceKernelUsleep(16000);
    }
    if (port >= 0) sceAudioOutClose(port);
    return NULL;
}

int SDL_Init(Uint32 flags) {
    (void)flags;
    sceSystemServiceHideSplashScreen();
    g_vhandle = sceVideoOutOpen(0xff, 0, 0, NULL);
    if (g_vhandle < 0) return -1;
    size_t pool = sceKernelGetDirectMemorySize();
    int64_t phys = 0;
    if (sceKernelAllocateDirectMemory(0, (int64_t)pool, MEM_BYTES, MEM_ALIGN, 3, &phys) < 0) return -1;
    void *mapped = NULL;
    if (sceKernelMapDirectMemory(&mapped, MEM_BYTES, 0x33, 0, phys, MEM_ALIGN) < 0) return -1;
    g_fb[0] = (uint8_t *)mapped;
    g_fb[1] = (uint8_t *)mapped + FRAME_BYTES;
    memset(mapped, 0, MEM_BYTES);
    flush_range(mapped, MEM_BYTES);

    struct ps5_video_buf bufs[2] = { {g_fb[0], NULL, NULL, NULL}, {g_fb[1], NULL, NULL, NULL} };
    struct ps5_video_attr attr;
    memset(&attr, 0, sizeof(attr));
    sceVideoOutSetFlipRate(g_vhandle, 0);
    sceVideoOutSetBufferAttribute2(&attr, UINT64_C(0x8000000022000000), 0, DISP_W, DISP_H, 0, 0, 0);
    if (sceVideoOutRegisterBuffers2(g_vhandle, 0, 0, bufs, 2, &attr, 0, NULL) < 0) return -1;
    g_canvas = (uint32_t *)calloc(DISP_W * DISP_H, 4);
    yermuki_pad_init();
    return 0;
}

void SDL_Quit(void) {
    g_audio_running = 0;
    yermuki_pad_shutdown();
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sceKernelUsleep(100000);
}

int SDL_SetHint(const char *n, const char *v) { (void)n; (void)v; return 1; }
SDL_Window *SDL_CreateWindow(const char *t, int x, int y, int w, int h, Uint32 f) {
    (void)t; (void)x; (void)y; (void)w; (void)h; (void)f; return &g_win_inst;
}
void SDL_DestroyWindow(SDL_Window *w) { (void)w; }
void SDL_SetWindowSize(SDL_Window *w, int width, int height) { (void)w; (void)width; (void)height; }
void SDL_SetWindowPosition(SDL_Window *w, int x, int y) { (void)w; (void)x; (void)y; }
SDL_Renderer *SDL_CreateRenderer(SDL_Window *w, int idx, Uint32 flags) {
    (void)w; (void)idx; (void)flags; return &g_ren_inst;
}
void SDL_DestroyRenderer(SDL_Renderer *r) { (void)r; }
int SDL_GetRendererOutputSize(SDL_Renderer *r, int *w, int *h) {
    (void)r; if (w) *w = DISP_W; if (h) *h = DISP_H; return 0;
}
int SDL_SetRenderDrawBlendMode(SDL_Renderer *r, int m) { if (r) r->blend = m; return 0; }
int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 R, Uint8 G, Uint8 B, Uint8 A) {
    if (r) { r->r = R; r->g = G; r->b = B; r->a = A; } return 0;
}
int SDL_RenderClear(SDL_Renderer *r) {
    if (!g_canvas || !r) return 0;
    uint32_t c = 0xFF000000u | ((uint32_t)r->b << 16) | ((uint32_t)r->g << 8) | r->r;
    for (int i = 0; i < DISP_W * DISP_H; i++) g_canvas[i] = c;
    return 0;
}
int SDL_RenderFillRect(SDL_Renderer *r, const SDL_Rect *rc) {
    if (!g_canvas || !r || !rc) return 0;
    int x0 = rc->x < 0 ? 0 : rc->x, y0 = rc->y < 0 ? 0 : rc->y;
    int x1 = rc->x + rc->w > DISP_W ? DISP_W : rc->x + rc->w;
    int y1 = rc->y + rc->h > DISP_H ? DISP_H : rc->y + rc->h;
    if (x0 >= x1 || y0 >= y1) return 0;
    if (r->blend == SDL_BLENDMODE_BLEND && r->a < 255) {
        uint32_t a = r->a, ia = 255 - a;
        for (int y = y0; y < y1; y++) {
            uint32_t *row = g_canvas + y * DISP_W;
            for (int x = x0; x < x1; x++) {
                uint32_t dst = row[x];
                uint32_t db = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, dr = dst & 0xFF;
                row[x] = 0xFF000000u | (((r->b * a + db * ia) >> 8) << 16) |
                         (((r->g * a + dg * ia) >> 8) << 8) | ((r->r * a + dr * ia) >> 8);
            }
        }
    } else {
        uint32_t c = 0xFF000000u | ((uint32_t)r->b << 16) | ((uint32_t)r->g << 8) | r->r;
        for (int y = y0; y < y1; y++) {
            uint32_t *row = g_canvas + y * DISP_W;
            for (int x = x0; x < x1; x++) row[x] = c;
        }
    }
    return 0;
}
int SDL_RenderDrawRect(SDL_Renderer *r, const SDL_Rect *rc) {
    if (!rc) return 0;
    SDL_Rect t = {rc->x, rc->y, rc->w, 2}, b = {rc->x, rc->y + rc->h - 2, rc->w, 2};
    SDL_Rect l = {rc->x, rc->y, 2, rc->h}, g = {rc->x + rc->w - 2, rc->y, 2, rc->h};
    SDL_RenderFillRect(r, &t); SDL_RenderFillRect(r, &b);
    SDL_RenderFillRect(r, &l); SDL_RenderFillRect(r, &g);
    return 0;
}
int SDL_RenderCopy(SDL_Renderer *r, SDL_Texture *tex, const SDL_Rect *src, const SDL_Rect *dst) {
    (void)r;
    if (!g_canvas || !tex || !tex->pixels) return 0;
    int sx0 = src ? src->x : 0, sy0 = src ? src->y : 0;
    int sw = src ? src->w : tex->w, sh = src ? src->h : tex->h;
    int dx0 = dst ? dst->x : 0, dy0 = dst ? dst->y : 0;
    int dw = dst ? dst->w : DISP_W, dh = dst ? dst->h : DISP_H;
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return 0;
    for (int dy = 0; dy < dh; dy++) {
        int ty = dy0 + dy; if (ty < 0 || ty >= DISP_H) continue;
        int sy = sy0 + (dy * sh) / dh; if (sy < 0) sy = 0; if (sy >= tex->h) sy = tex->h - 1;
        uint32_t *drow = g_canvas + ty * DISP_W, *srow = tex->pixels + sy * tex->w;
        for (int dx = 0; dx < dw; dx++) {
            int tx = dx0 + dx; if (tx < 0 || tx >= DISP_W) continue;
            int sx = sx0 + (dx * sw) / dw; if (sx < 0) sx = 0; if (sx >= tex->w) sx = tex->w - 1;
            uint32_t p = srow[sx];
            drow[tx] = 0xFF000000u | ((p & 0xFF) << 16) | (p & 0xFF00) | ((p >> 16) & 0xFF);
        }
    }
    return 0;
}
void SDL_RenderPresent(SDL_Renderer *r) {
    (void)r; if (g_vhandle < 0 || !g_canvas) return;
    int idx = g_cur_fb; uint8_t *dst = g_fb[idx];
    for (unsigned y = 0; y < DISP_H; y++) {
        uint32_t *row = g_canvas + y * DISP_W;
        for (unsigned x = 0; x < DISP_W; x++)
            *(uint32_t *)(dst + tiled_byte_offset(x, y)) = row[x];
    }
    flush_range(dst, FRAME_BYTES);
    sceVideoOutSubmitFlip(g_vhandle, idx, 1, 1);
    sceVideoOutWaitVblank(g_vhandle);
    g_cur_fb = 1 - idx;
}
SDL_Surface *SDL_LoadBMP(const char *file) {
    FILE *f = fopen(file, "rb"); if (!f) return NULL;
    uint8_t hdr[54];
    if (fread(hdr, 1, 54, f) != 54 || hdr[0] != 'B' || hdr[1] != 'M') { fclose(f); return NULL; }
    uint32_t off = *(uint32_t *)(hdr + 10);
    int w = *(int32_t *)(hdr + 18), h = *(int32_t *)(hdr + 22);
    uint16_t bpp = *(uint16_t *)(hdr + 28); int flip = 1;
    if (h < 0) { h = -h; flip = 0; }
    if (w <= 0 || h <= 0 || (bpp != 24 && bpp != 32)) { fclose(f); return NULL; }
    SDL_Surface *s = (SDL_Surface *)malloc(sizeof(SDL_Surface));
    s->w = w; s->h = h; s->pixels = (uint32_t *)malloc(w * h * 4);
    fseek(f, off, SEEK_SET);
    int stride = ((w * (bpp / 8) + 3) & ~3);
    uint8_t *row = (uint8_t *)malloc(stride);
    for (int y = 0; y < h; y++) {
        if (fread(row, 1, stride, f) != (size_t)stride) break;
        int dy = flip ? (h - 1 - y) : y;
        for (int x = 0; x < w; x++) {
            uint8_t b = row[x * (bpp / 8) + 0], g = row[x * (bpp / 8) + 1], r = row[x * (bpp / 8) + 2];
            s->pixels[dy * w + x] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
    free(row); fclose(f); return s;
}
void SDL_FreeSurface(SDL_Surface *s) { if (s) { free(s->pixels); free(s); } }
SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 fmt, int acc, int w, int h) {
    (void)r; (void)fmt; (void)acc;
    SDL_Texture *t = (SDL_Texture *)malloc(sizeof(SDL_Texture));
    t->w = w; t->h = h; t->pixels = (uint32_t *)calloc(w * h, 4); return t;
}
SDL_Texture *SDL_CreateTextureFromSurface(SDL_Renderer *r, SDL_Surface *s) {
    if (!s) return NULL;
    SDL_Texture *t = SDL_CreateTexture(r, 0, 0, s->w, s->h);
    memcpy(t->pixels, s->pixels, s->w * s->h * 4); return t;
}
void SDL_DestroyTexture(SDL_Texture *t) { if (t) { free(t->pixels); free(t); } }
int SDL_SetTextureScaleMode(SDL_Texture *t, int m) { (void)t; (void)m; return 0; }
int SDL_LockTexture(SDL_Texture *t, const SDL_Rect *rc, void **px, int *pitch) {
    (void)rc; if (!t) return -1; *px = t->pixels; *pitch = t->w * 4; return 0;
}
void SDL_UnlockTexture(SDL_Texture *t) { (void)t; }

int SDL_PollEvent(SDL_Event *e) {
    static int q_count = 0; static SDL_Keycode q[16];
    if (q_count > 0) {
        if (e) { memset(e, 0, sizeof(*e)); e->type = SDL_KEYDOWN; e->key.keysym.sym = q[0]; }
        for (int i = 1; i < q_count; i++) q[i - 1] = q[i];
        q_count--; return 1;
    }
    unsigned int btn = 0;
    if (yermuki_pad_poll(&btn) != 0) return 0;
    g_cur_btn = btn;
    memset(g_keys, 0, sizeof(g_keys));
    if (btn & yermuki_btn_up())       g_keys[SDL_SCANCODE_UP] = 1;
    if (btn & yermuki_btn_down())     g_keys[SDL_SCANCODE_DOWN] = 1;
    if (btn & yermuki_btn_left())     g_keys[SDL_SCANCODE_LEFT] = 1;
    if (btn & yermuki_btn_right())    g_keys[SDL_SCANCODE_RIGHT] = 1;
    if (btn & yermuki_btn_cross())    g_keys[SDL_SCANCODE_K] = 1;
    if (btn & yermuki_btn_circle())   g_keys[SDL_SCANCODE_L] = 1;
    if (btn & yermuki_btn_square())   g_keys[SDL_SCANCODE_J] = 1;
    if (btn & yermuki_btn_triangle()) g_keys[SDL_SCANCODE_U] = 1;
    if (btn & yermuki_btn_options())  g_keys[SDL_SCANCODE_RETURN] = 1;

    unsigned int pressed = btn & ~g_prev_btn;
    Uint32 now = SDL_GetTicks();
    if (btn & (yermuki_btn_up() | yermuki_btn_down() | yermuki_btn_left() | yermuki_btn_right())) {
        if (now - g_repeat_timer > 180) {
            pressed |= (btn & (yermuki_btn_up() | yermuki_btn_down() | yermuki_btn_left() | yermuki_btn_right()));
            g_repeat_timer = now;
        }
    }
    g_prev_btn = btn;
    if (pressed & yermuki_btn_up())       q[q_count++] = SDLK_UP;
    if (pressed & yermuki_btn_down())     q[q_count++] = SDLK_DOWN;
    if (pressed & yermuki_btn_left())     q[q_count++] = SDLK_LEFT;
    if (pressed & yermuki_btn_right())    q[q_count++] = SDLK_RIGHT;
    if (pressed & yermuki_btn_cross())    q[q_count++] = SDLK_RETURN;
    if (pressed & yermuki_btn_circle())   q[q_count++] = SDLK_ESCAPE;
    if (pressed & yermuki_btn_triangle()) q[q_count++] = SDLK_TAB;
    if (q_count > 0) return SDL_PollEvent(e);
    return 0;
}
const Uint8 *SDL_GetKeyboardState(int *n) { if (n) *n = SDL_NUM_SCANCODES; return g_keys; }
int SDL_NumJoysticks(void) { return 1; }
int SDL_IsGameController(int i) { return i == 0; }
SDL_GameController *SDL_GameControllerOpen(int i) { return i == 0 ? &g_gc_inst : NULL; }
void SDL_GameControllerClose(SDL_GameController *gc) { (void)gc; }
const char *SDL_GameControllerName(SDL_GameController *gc) { (void)gc; return "PS5 DualSense"; }
const char *SDL_JoystickNameForIndex(int i) { (void)i; return "PS5 DualSense"; }
Uint8 SDL_GameControllerGetButton(SDL_GameController *gc, SDL_GameControllerButton b) {
    (void)gc;
    if (b == SDL_CONTROLLER_BUTTON_DPAD_UP)    return (g_cur_btn & yermuki_btn_up()) ? 1 : 0;
    if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN)  return (g_cur_btn & yermuki_btn_down()) ? 1 : 0;
    if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT)  return (g_cur_btn & yermuki_btn_left()) ? 1 : 0;
    if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) return (g_cur_btn & yermuki_btn_right()) ? 1 : 0;
    if (b == SDL_CONTROLLER_BUTTON_B)          return (g_cur_btn & yermuki_btn_cross()) ? 1 : 0;
    if (b == SDL_CONTROLLER_BUTTON_A)          return (g_cur_btn & yermuki_btn_circle()) ? 1 : 0;
    if (b == SDL_CONTROLLER_BUTTON_Y)          return (g_cur_btn & yermuki_btn_square()) ? 1 : 0;
    if (b == SDL_CONTROLLER_BUTTON_X)          return (g_cur_btn & yermuki_btn_triangle()) ? 1 : 0;
    if (b == SDL_CONTROLLER_BUTTON_START)      return (g_cur_btn & yermuki_btn_options()) ? 1 : 0;
    return 0;
}
int SDL_GameControllerRumble(SDL_GameController *gc, Uint16 l, Uint16 h, Uint32 ms) {
    (void)gc; (void)l; (void)h; (void)ms; return 0;
}
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *d, int cap, const SDL_AudioSpec *want, SDL_AudioSpec *have, int ch) {
    (void)d; (void)cap; (void)ch;
    if (want) g_audio_spec = *want; if (have && want) *have = *want;
    if (!g_audio_running) { g_audio_running = 1; pthread_create(&g_audio_thread, NULL, audio_worker, NULL); }
    return 1;
}
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int p) { (void)dev; g_audio_paused = p; }
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev) { (void)dev; g_audio_paused = 1; }
Uint32 SDL_GetTicks(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (Uint32)(ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000ULL);
}
void SDL_Delay(Uint32 ms) { sceKernelUsleep(ms * 1000); }
Uint64 SDL_GetPerformanceCounter(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (Uint64)ts.tv_sec * 1000000000ULL + (Uint64)ts.tv_nsec;
}
Uint64 SDL_GetPerformanceFrequency(void) { return 1000000000ULL; }
