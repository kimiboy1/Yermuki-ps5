#ifndef SDL_PS5_SHIM_H
#define SDL_PS5_SHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t  Uint8;
typedef int8_t   Sint8;
typedef uint16_t Uint16;
typedef int16_t  Sint16;
typedef uint32_t Uint32;
typedef int32_t  Sint32;
typedef uint64_t Uint64;
typedef int64_t  Sint64;

#define SDL_INIT_VIDEO          0x00000020u
#define SDL_INIT_AUDIO          0x00000010u
#define SDL_INIT_JOYSTICK       0x00000200u
#define SDL_INIT_HAPTIC         0x00001000u
#define SDL_INIT_GAMECONTROLLER 0x00002000u

#define SDL_WINDOWPOS_CENTERED  0x2FFF0000u
#define SDL_WINDOW_RESIZABLE    0x00000020u
#define SDL_RENDERER_ACCELERATED  0x00000002u
#define SDL_RENDERER_PRESENTVSYNC 0x00000004u
#define SDL_BLENDMODE_NONE  0
#define SDL_BLENDMODE_BLEND 1
#define SDL_PIXELFORMAT_ARGB8888 0x16362004u
#define SDL_TEXTUREACCESS_STREAMING 1
#define SDL_ScaleModeLinear 1
#define SDL_HINT_RENDER_SCALE_QUALITY "SDL_RENDER_SCALE_QUALITY"
#define AUDIO_S16SYS 0x8010

typedef int SDL_Keycode;
enum {
    SDLK_RETURN = 13, SDLK_ESCAPE = 27, SDLK_TAB = 9,
    SDLK_UP = 1073741906, SDLK_DOWN = 1073741905,
    SDLK_RIGHT = 1073741903, SDLK_LEFT = 1073741904
};

enum {
    SDL_SCANCODE_UNKNOWN = 0, SDL_SCANCODE_I = 12, SDL_SCANCODE_J = 13,
    SDL_SCANCODE_K = 14, SDL_SCANCODE_L = 15, SDL_SCANCODE_O = 18,
    SDL_SCANCODE_S = 22, SDL_SCANCODE_U = 24, SDL_SCANCODE_W = 26,
    SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT = 80,
    SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82, SDL_NUM_SCANCODES = 512
};

typedef enum {
    SDL_CONTROLLER_BUTTON_INVALID = -1,
    SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B,
    SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_GUIDE,
    SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_LEFTSTICK,
    SDL_CONTROLLER_BUTTON_RIGHTSTICK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
    SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_DPAD_UP,
    SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT,
    SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_MAX
} SDL_GameControllerButton;

#define SDL_BUTTON_LEFT 1
enum {
    SDL_QUIT = 0x100, SDL_KEYDOWN = 0x300, SDL_MOUSEBUTTONDOWN = 0x401,
    SDL_JOYDEVICEADDED = 0x605, SDL_CONTROLLERBUTTONDOWN = 0x651,
    SDL_CONTROLLERDEVICEADDED = 0x653
};

typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { int w, h; uint32_t *pixels; } SDL_Surface;
typedef struct { int w, h; uint32_t *pixels; } SDL_Texture;
typedef struct { int w, h; } SDL_Window;
typedef struct { int w, h; uint8_t r, g, b, a; int blend; } SDL_Renderer;
typedef struct { int dummy; } SDL_GameController;

typedef struct {
    Uint32 type;
    struct { struct { int scancode; SDL_Keycode sym; } keysym; } key;
    struct { Uint8 button; int x, y; } button;
    struct { Uint8 button; } cbutton;
} SDL_Event;

typedef void (*SDL_AudioCallback)(void *userdata, Uint8 *stream, int len);
typedef struct {
    int freq; Uint16 format; Uint8 channels; Uint8 silence;
    Uint16 samples; Uint32 size; SDL_AudioCallback callback; void *userdata;
} SDL_AudioSpec;
typedef Uint32 SDL_AudioDeviceID;

int SDL_Init(Uint32 flags);
void SDL_Quit(void);
int SDL_SetHint(const char *name, const char *value);
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags);
void SDL_DestroyWindow(SDL_Window *win);
void SDL_SetWindowSize(SDL_Window *win, int w, int h);
void SDL_SetWindowPosition(SDL_Window *win, int x, int y);
SDL_Renderer *SDL_CreateRenderer(SDL_Window *win, int index, Uint32 flags);
void SDL_DestroyRenderer(SDL_Renderer *ren);
int SDL_GetRendererOutputSize(SDL_Renderer *ren, int *w, int *h);
int SDL_SetRenderDrawBlendMode(SDL_Renderer *ren, int blendMode);
int SDL_SetRenderDrawColor(SDL_Renderer *ren, Uint8 r, Uint8 g, Uint8 b, Uint8 a);
int SDL_RenderClear(SDL_Renderer *ren);
int SDL_RenderFillRect(SDL_Renderer *ren, const SDL_Rect *rect);
int SDL_RenderDrawRect(SDL_Renderer *ren, const SDL_Rect *rect);
int SDL_RenderCopy(SDL_Renderer *ren, SDL_Texture *tex, const SDL_Rect *srcrect, const SDL_Rect *dstrect);
void SDL_RenderPresent(SDL_Renderer *ren);
SDL_Surface *SDL_LoadBMP(const char *file);
void SDL_FreeSurface(SDL_Surface *surface);
SDL_Texture *SDL_CreateTexture(SDL_Renderer *ren, Uint32 format, int access, int w, int h);
SDL_Texture *SDL_CreateTextureFromSurface(SDL_Renderer *ren, SDL_Surface *surface);
void SDL_DestroyTexture(SDL_Texture *tex);
int SDL_SetTextureScaleMode(SDL_Texture *tex, int scaleMode);
int SDL_LockTexture(SDL_Texture *tex, const SDL_Rect *rect, void **pixels, int *pitch);
void SDL_UnlockTexture(SDL_Texture *tex);
int SDL_PollEvent(SDL_Event *event);
const Uint8 *SDL_GetKeyboardState(int *numkeys);
int SDL_NumJoysticks(void);
int SDL_IsGameController(int index);
SDL_GameController *SDL_GameControllerOpen(int index);
void SDL_GameControllerClose(SDL_GameController *gc);
const char *SDL_GameControllerName(SDL_GameController *gc);
const char *SDL_JoystickNameForIndex(int index);
Uint8 SDL_GameControllerGetButton(SDL_GameController *gc, SDL_GameControllerButton button);
int SDL_GameControllerRumble(SDL_GameController *gc, Uint16 low, Uint16 high, Uint32 duration_ms);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *dev, int iscapture, const SDL_AudioSpec *want, SDL_AudioSpec *have, int allowed_changes);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on);
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev);
Uint32 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);
Uint64 SDL_GetPerformanceCounter(void);
Uint64 SDL_GetPerformanceFrequency(void);

#endif
