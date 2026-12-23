#ifdef _WIN32
#include <windows.h>
#define LIB HMODULE
#define LOAD(p) LoadLibraryA(p)
#define SYM(h,n) (void*)GetProcAddress(h,n)
#define CLOSE(h) FreeLibrary(h)
#else
#include <dlfcn.h>
#define LIB void*
#define LOAD(p) dlopen(p, RTLD_NOW)
#define SYM(h,n) dlsym(h,n)
#define CLOSE(h) dlclose(h)
#endif
#include "libretro.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct {
  LIB mod;
  pfn_retro_init init;
  pfn_retro_deinit deinit;
  pfn_retro_api_version api_version;
  pfn_retro_get_system_info get_system_info;
  pfn_retro_get_system_av_info get_system_av_info;
  pfn_retro_set_environment set_environment;
  pfn_retro_set_video_refresh set_video_refresh;
  pfn_retro_set_audio_sample set_audio_sample;
  pfn_retro_set_audio_sample_batch set_audio_sample_batch;
  pfn_retro_set_input_poll set_input_poll;
  pfn_retro_set_input_state set_input_state;
  pfn_retro_load_game load_game;
  pfn_retro_unload_game unload_game;
  pfn_retro_run run;
  pfn_retro_reset reset;
} core_api_t;

static core_api_t G;

int saturn_engine_open(const char *path) {
  memset(&G, 0, sizeof(G));
  G.mod = LOAD(path);
  if (!G.mod) return -1;
#define L(x) G.x = (void*)SYM(G.mod, "retro_" #x); if (!G.x) return -2
  L(init); L(deinit); L(api_version); L(get_system_info); L(get_system_av_info);
  L(set_environment); L(set_video_refresh); L(set_audio_sample); L(set_audio_sample_batch);
  L(set_input_poll); L(set_input_state); L(load_game); L(unload_game); L(run); L(reset);
#undef L
  return 0;
}
void saturn_engine_close(void) {
  if (G.deinit) G.deinit();
  if (G.mod) CLOSE(G.mod);
  memset(&G, 0, sizeof(G));
}
core_api_t *saturn_engine(void) { return &G; }
